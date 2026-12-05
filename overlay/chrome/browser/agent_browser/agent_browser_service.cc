// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/agent_browser/agent_browser_service.h"

#include <stdint.h>

#include <array>
#include <string_view>
#include <utility>

#include "base/base64.h"
#include "base/base_paths.h"
#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/logging.h"
#include "base/message_loop/message_pump_type.h"
#include "base/path_service.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/synchronization/waitable_event.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "chrome/browser/agent_browser/agent_browser_constants.h"
#include "chrome/browser/agent_browser/agent_browser_focus_mac.h"
#include "chrome/browser/agent_browser/agent_browser_onboarding.h"
#include "chrome/browser/agent_browser/agent_browser_importer.h"
#include "chrome/browser/profiles/profile.h"
#include "content/public/browser/browser_task_traits.h"
#include "content/public/browser/browser_thread.h"
#include "crypto/random.h"
#include "net/base/ip_address.h"
#include "net/base/ip_endpoint.h"
#include "net/base/net_errors.h"
#include "net/log/net_log_source.h"
#include "net/server/http_server.h"
#include "net/server/http_server_request_info.h"
#include "net/server/http_server_response_info.h"
#include "net/socket/tcp_server_socket.h"
#include "net/traffic_annotation/network_traffic_annotation.h"

namespace agent_browser {
namespace {

net::NetworkTrafficAnnotationTag ControlAnnotation() {
  return net::DefineNetworkTrafficAnnotation("agent_browser_control", R"(
        semantics {
          sender: "Agent Browser"
          description:
            "Serves the localhost control API for the signed-in user and "
            "local coding agents. Requests stay on this computer."
          trigger: "A local process calls the Agent Browser control API."
          data: "Navigation URLs, in-page script, and compact page snapshots."
          destination: LOCAL
        }
        policy {
          cookies_allowed: NO
          setting: "This channel is on for every Agent Browser profile."
          policy_exception_justification: "Not implemented."
        })");
}

std::string JsonString(base::DictValue dict) {
  return base::WriteJson(base::Value(std::move(dict))).value_or("{}");
}

std::string ErrorJson(std::string_view message) {
  base::DictValue dict;
  dict.Set("ok", false);
  dict.Set("error", message);
  return JsonString(std::move(dict));
}

std::string MakeToken() {
  std::array<uint8_t, 32> bytes = crypto::RandBytesAsArray<32>();
  std::string encoded = base::Base64Encode(bytes);
  base::ReplaceChars(encoded, "+", "-", &encoded);
  base::ReplaceChars(encoded, "/", "_", &encoded);
  base::RemoveChars(encoded, "=", &encoded);
  return encoded;
}

bool ConstantTimeEqual(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) {
    return false;
  }
  unsigned char diff = 0;
  for (size_t i = 0; i < a.size(); ++i) {
    diff |= static_cast<unsigned char>(a[i]) ^ static_cast<unsigned char>(b[i]);
  }
  return diff == 0;
}

bool TokenMatches(std::string_view authorization, std::string_view token) {
  constexpr std::string_view kPrefix = "bearer ";
  if (authorization.size() < kPrefix.size() ||
      !base::StartsWith(authorization, kPrefix,
                        base::CompareCase::INSENSITIVE_ASCII)) {
    return false;
  }
  std::string_view presented = authorization.substr(kPrefix.size());
  while (!presented.empty() &&
         (presented.back() == ' ' || presented.back() == '\t')) {
    presented.remove_suffix(1);
  }
  return ConstantTimeEqual(presented, token);
}

bool HostAllowed(std::string_view host_header) {
  if (host_header.empty()) {
    return false;
  }
  std::string host(host_header);
  if (host.front() == '[') {
    const size_t end = host.find(']');
    if (end == std::string::npos) {
      return false;
    }
    host = host.substr(1, end - 1);
  } else {
    const size_t colon = host.rfind(':');
    if (colon != std::string::npos && host.find(':') == colon) {
      host.resize(colon);
    }
  }
  return host == "127.0.0.1" || host == "localhost" || host == "::1";
}

base::FilePath StateDir() {
  base::FilePath home;
  if (!base::PathService::Get(base::DIR_HOME, &home)) {
    return base::FilePath();
  }
  return home.AppendASCII(kStateDirName);
}

void WriteSecretFile(const base::FilePath& path, std::string_view contents) {
  base::WriteFile(path, contents);
  base::SetPosixFilePermissions(path, 0600);
}

bool ChromeImportAvailable() {
  const base::FilePath dir = StateDir();
  if (dir.empty() || base::PathExists(dir.AppendASCII("import-prompted"))) {
    return false;
  }
  base::FilePath home;
  if (!base::PathService::Get(base::DIR_HOME, &home)) {
    return false;
  }
  const base::FilePath local_state = home.Append("Library")
                                         .Append("Application Support")
                                         .Append("Google")
                                         .Append("Chrome")
                                         .Append("Local State");
  return base::PathExists(local_state);
}

void MarkImportPrompted() {
  const base::FilePath dir = StateDir();
  if (dir.empty()) {
    return;
  }
  base::CreateDirectory(dir);
  WriteSecretFile(dir.AppendASCII("import-prompted"), "1");
}

const base::DictValue* BodyDict(const std::string& body,
                                  std::optional<base::Value>* storage,
                                  std::string* error) {
  if (body.empty()) {
    return nullptr;
  }
  *storage = base::JSONReader::Read(body, base::JSON_PARSE_RFC);
  if (!storage->has_value() || !storage->value().is_dict()) {
    *error = "Request body must be a JSON object";
    return nullptr;
  }
  return &storage->value().GetDict();
}

bool AllowedUrl(const GURL& url) {
  return url.IsAboutBlank() || url.SchemeIsHTTPOrHTTPS();
}

}  // namespace

class AgentBrowserService::ControlServer
    : public net::HttpServer::Delegate,
      public base::RefCountedThreadSafe<ControlServer> {
 public:
  ControlServer(std::string token, base::WeakPtr<AgentBrowserService> service)
      : token_(std::move(token)),
        service_(std::move(service)),
        task_runner_(base::SequencedTaskRunner::GetCurrentDefault()) {}

  ControlServer(const ControlServer&) = delete;
  ControlServer& operator=(const ControlServer&) = delete;

  int Listen(int requested_port) {
    if (ListenOn(requested_port)) {
      return port_;
    }
    if (requested_port != 0 && ListenOn(0)) {
      return port_;
    }
    return 0;
  }

  void Shutdown(base::WaitableEvent* done) {
    http_server_.reset();
    if (done) {
      done->Signal();
    }
  }

  void ReplyFromUi(int connection_id, int status, std::string body) {
    if (!task_runner_->RunsTasksInCurrentSequence()) {
      task_runner_->PostTask(
          FROM_HERE,
          base::BindOnce(&ControlServer::ReplyFromUi,
                         scoped_refptr<ControlServer>(this), connection_id,
                         status, std::move(body)));
      return;
    }
    Send(connection_id, status, std::move(body));
  }

  void OnConnect(int) override {}

  void OnHttpRequest(int connection_id,
                     const net::HttpServerRequestInfo& info) override {
    if (!info.peer.address().IsLoopback() ||
        !HostAllowed(info.GetHeaderValue("host"))) {
      Send(connection_id, 403, ErrorJson("Control channel is localhost-only"));
      return;
    }
    if (!info.GetHeaderValue("origin").empty()) {
      Send(connection_id, 403,
           ErrorJson("Browser-originated requests are rejected"));
      return;
    }
    if (!TokenMatches(info.GetHeaderValue("authorization"), token_)) {
      Send(connection_id, 401, ErrorJson("Bearer token required"));
      return;
    }
    if (info.data.size() > static_cast<size_t>(kMaxRequestBytes)) {
      Send(connection_id, 413, ErrorJson("Request body is too large"));
      return;
    }
    std::string path = info.path;
    const size_t query = path.find('?');
    if (query != std::string::npos) {
      path.resize(query);
    }
    content::GetUIThreadTaskRunner({})->PostTask(
        FROM_HERE,
        base::BindOnce(&AgentBrowserService::HandleRequest, service_,
                       info.method, std::move(path), info.data,
                       base::BindOnce(&ControlServer::ReplyFromUi,
                                      scoped_refptr<ControlServer>(this),
                                      connection_id)));
  }

  void OnWebSocketRequest(int connection_id,
                          const net::HttpServerRequestInfo&) override {
    Send(connection_id, 400, ErrorJson("WebSocket is not the control API"));
  }

  void OnWebSocketMessage(int, std::string) override {}

  void OnClose(int) override {}

 private:
  friend class base::RefCountedThreadSafe<ControlServer>;
  ~ControlServer() override = default;

  bool ListenOn(int port) {
    auto socket =
        std::make_unique<net::TCPServerSocket>(nullptr, net::NetLogSource());
    if (socket->ListenWithAddressAndPort("127.0.0.1", port, 5) != net::OK) {
      return false;
    }
    net::IPEndPoint endpoint;
    if (socket->GetLocalAddress(&endpoint) != net::OK) {
      return false;
    }
    port_ = endpoint.port();
    http_server_ = std::make_unique<net::HttpServer>(std::move(socket), this);
    return true;
  }

  void Send(int connection_id, int status, std::string body) {
    if (!http_server_) {
      return;
    }
    net::HttpServerResponseInfo info(
        static_cast<net::HttpStatusCode>(status));
    info.AddHeader("Cache-Control", "no-store");
    info.AddHeader("X-Content-Type-Options", "nosniff");
    info.SetBody(body, "application/json; charset=utf-8");
    http_server_->SendResponse(connection_id, info, ControlAnnotation());
  }

  std::string token_;
  base::WeakPtr<AgentBrowserService> service_;
  scoped_refptr<base::SequencedTaskRunner> task_runner_;
  std::unique_ptr<net::HttpServer> http_server_;
  int port_ = 0;
};

AgentBrowserService::AgentBrowserService() = default;

AgentBrowserService::~AgentBrowserService() {
  Shutdown();
}

void AgentBrowserService::Start(Profile* profile) {
  DCHECK(content::BrowserThread::CurrentlyOn(content::BrowserThread::UI));
  profile_ = profile;
  token_ = MakeToken();
  const base::FilePath dir = StateDir();
  if (!dir.empty()) {
    base::CreateDirectory(dir);
    base::SetPosixFilePermissions(dir, 0700);
    WriteSecretFile(dir.AppendASCII(kTokenFileName), token_);
  }

  int requested = kDefaultControlPort;
  const base::CommandLine* command_line =
      base::CommandLine::ForCurrentProcess();
  if (command_line->HasSwitch(kControlPortSwitch)) {
    int parsed = 0;
    if (base::StringToInt(command_line->GetSwitchValueASCII(kControlPortSwitch),
                          &parsed) &&
        parsed >= 0 && parsed <= 65535) {
      requested = parsed;
    }
  }

  io_thread_ = std::make_unique<base::Thread>("AgentBrowserControl");
  base::Thread::Options options;
  options.message_pump_type = base::MessagePumpType::IO;
  if (!io_thread_->StartWithOptions(std::move(options))) {
    LOG(ERROR) << "Agent Browser control thread failed to start";
    return;
  }

  base::WaitableEvent started(
      base::WaitableEvent::ResetPolicy::MANUAL,
      base::WaitableEvent::InitialState::NOT_SIGNALED);
  io_thread_->task_runner()->PostTask(
      FROM_HERE,
      base::BindOnce(
          [](scoped_refptr<ControlServer>* slot, std::string token,
             base::WeakPtr<AgentBrowserService> service, int requested,
             int* port, base::WaitableEvent* done) {
            auto server =
                base::MakeRefCounted<ControlServer>(std::move(token), service);
            *port = server->Listen(requested);
            *slot = std::move(server);
            done->Signal();
          },
          &server_, token_, weak_factory_.GetWeakPtr(), requested, &port_,
          &started));
  started.Wait();

  if (port_ == 0) {
    LOG(ERROR) << "Agent Browser could not bind 127.0.0.1";
    return;
  }
  if (!dir.empty()) {
    WriteSecretFile(dir.AppendASCII(kPortFileName), base::NumberToString(port_));
  }
  LOG(INFO) << "Agent Browser control listening on 127.0.0.1:" << port_;
  InstallAgentSkillOnce();

  content::GetUIThreadTaskRunner({})->PostDelayedTask(
      FROM_HERE,
      base::BindOnce(&AgentBrowserService::MaybePromptImport,
                     weak_factory_.GetWeakPtr()),
      base::Seconds(2));
}

void AgentBrowserService::Shutdown() {
  if (shutdown_) {
    return;
  }
  shutdown_ = true;
  profile_ = nullptr;
  if (!io_thread_) {
    return;
  }
  if (server_) {
    base::WaitableEvent done(base::WaitableEvent::ResetPolicy::MANUAL,
                             base::WaitableEvent::InitialState::NOT_SIGNALED);
    io_thread_->task_runner()->PostTask(
        FROM_HERE, base::BindOnce(&ControlServer::Shutdown, server_, &done));
    done.Wait();
    server_.reset();
  }
  io_thread_->Stop();
  io_thread_.reset();
}

void AgentBrowserService::MaybePromptImport() {
  if (shutdown_ || !profile_) {
    return;
  }
  const base::CommandLine* command_line =
      base::CommandLine::ForCurrentProcess();
  if (command_line->HasSwitch(kNoImportPromptSwitch) ||
      command_line->HasSwitch("headless")) {
    return;
  }
  // PathExists is a blocking call. The UI thread rejects those once the
  // message loop is running, so the checks run on the thread pool.
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock(), base::TaskPriority::USER_VISIBLE},
      base::BindOnce(&ChromeImportAvailable),
      base::BindOnce(
          [](base::WeakPtr<AgentBrowserService> self, bool should_prompt) {
            if (!self || !should_prompt || self->shutdown_) {
              return;
            }
            const bool accepted = AskToImportChrome();
            base::ThreadPool::PostTask(
                FROM_HERE, {base::MayBlock(), base::TaskPriority::BEST_EFFORT},
                base::BindOnce(&MarkImportPrompted));
            self->OnPromptResult(accepted);
          },
          weak_factory_.GetWeakPtr()));
}

void AgentBrowserService::OnPromptResult(bool accepted) {
  if (!accepted || shutdown_ || !profile_) {
    return;
  }
  ImportChromeProfile(
      profile_, std::string(),
      base::BindOnce([](ImportResult result) {
        if (!result.ok) {
          LOG(WARNING) << "Chrome import failed: " << result.error;
          return;
        }
        LOG(INFO) << "Chrome import bookmarks=" << result.bookmarks
                  << " history=" << result.history
                  << " passwords=" << result.passwords
                  << " cookies=" << result.cookies;
      }));
}

void AgentBrowserService::HandleRequest(std::string method,
                                        std::string path,
                                        std::string body,
                                        ReplyCallback reply) {
  DCHECK(content::BrowserThread::CurrentlyOn(content::BrowserThread::UI));
  if (shutdown_) {
    std::move(reply).Run(503, ErrorJson("Agent Browser is shutting down"));
    return;
  }
  std::optional<base::Value> parsed;
  std::string parse_error;
  const bool wants_body = method != "GET" && method != "HEAD";
  const base::DictValue* dict = nullptr;
  if (wants_body) {
    dict = BodyDict(body, &parsed, &parse_error);
    if (!parse_error.empty()) {
      std::move(reply).Run(400, ErrorJson(parse_error));
      return;
    }
  }

  auto finish = [](ReplyCallback reply,
                   base::expected<base::DictValue, std::string> result) {
    if (!result.has_value()) {
      std::move(reply).Run(409, ErrorJson(result.error()));
      return;
    }
    std::move(reply).Run(200, JsonString(std::move(result.value())));
  };

  auto space_id = [](const base::DictValue* body) {
    if (!body) {
      return std::string();
    }
    if (const std::string* id = body->FindString("space")) {
      return *id;
    }
    if (const std::string* id = body->FindString("id")) {
      return *id;
    }
    return std::string();
  };

  if (path == "/v1/status" && method == "GET") {
    base::DictValue listed = spaces_.List();
    listed.Set("product", kProductName);
    listed.Set("forkVersion", kForkVersion);
    listed.Set("host", "127.0.0.1");
    listed.Set("port", port_);
    std::move(reply).Run(200, JsonString(std::move(listed)));
    return;
  }
  if ((path == "/v1/spaces" && method == "GET")) {
    std::move(reply).Run(200, JsonString(spaces_.List()));
    return;
  }
  if ((path == "/v1/spaces" || path == "/v1/space/open") && method == "POST") {
    GURL url("about:blank");
    if (dict) {
      if (const std::string* raw = dict->FindString("url")) {
        url = GURL(*raw);
      }
    }
    if (!AllowedUrl(url)) {
      std::move(reply).Run(
          400, ErrorJson("Only http, https, and about:blank are allowed"));
      return;
    }
    spaces_.Create(profile_, url, base::BindOnce(finish, std::move(reply)));
    return;
  }
  if ((path == "/v1/spaces/focus" || path == "/v1/space/focus") && method == "POST") {
    spaces_.Focus(space_id(dict), base::BindOnce(finish, std::move(reply)));
    return;
  }
  if (path == "/v1/spaces/close" && method == "POST") {
    if (!dict || !dict->FindString("id")) {
      std::move(reply).Run(400, ErrorJson("close requires id"));
      return;
    }
    spaces_.Close(*dict->FindString("id"), base::BindOnce(finish, std::move(reply)));
    return;
  }
  if (path == "/v1/snapshot" && method == "POST") {
    spaces_.Snapshot(space_id(dict), base::BindOnce(finish, std::move(reply)));
    return;
  }
  if (path == "/v1/batch" && method == "POST") {
    if (!dict || !dict->FindList("actions")) {
      std::move(reply).Run(400, ErrorJson("batch requires actions"));
      return;
    }
    spaces_.RunBatch(space_id(dict), dict->FindList("actions")->Clone(),
                     base::BindOnce(finish, std::move(reply)));
    return;
  }
  if (path == "/v1/navigate" && method == "POST") {
    if (!dict || !dict->FindString("url")) {
      std::move(reply).Run(400, ErrorJson("navigate requires url"));
      return;
    }
    GURL url(*dict->FindString("url"));
    if (!AllowedUrl(url)) {
      std::move(reply).Run(
          400, ErrorJson("Only http, https, and about:blank are allowed"));
      return;
    }
    AgentSpace* space = spaces_.Select(space_id(dict));
    if (!space) {
      std::move(reply).Run(409, ErrorJson("Agent Space is not open"));
      return;
    }
    space->Navigate(url, base::BindOnce(finish, std::move(reply)));
    return;
  }
  if (path == "/v1/eval" && method == "POST") {
    if (!dict || !dict->FindString("expression")) {
      std::move(reply).Run(400, ErrorJson("eval requires expression"));
      return;
    }
    AgentSpace* space = spaces_.Select(space_id(dict));
    if (!space) {
      std::move(reply).Run(409, ErrorJson("Agent Space is not open"));
      return;
    }
    space->Evaluate(*dict->FindString("expression"),
                    base::BindOnce(finish, std::move(reply)));
    return;
  }
  if (path == "/v1/import/chrome" && method == "POST") {
    std::string profile_name;
    if (dict) {
      if (const std::string* name = dict->FindString("profile")) {
        profile_name = *name;
      }
    }
    ImportChromeProfile(
        profile_, profile_name,
        base::BindOnce(
            [](ReplyCallback reply, ImportResult result) {
              const int status = result.ok ? 200 : 400;
              std::move(reply).Run(status, JsonString(result.ToDict()));
            },
            std::move(reply)));
    return;
  }
  if (path == "/v1/status" || path == "/v1/spaces" || path == "/v1/space/open" ||
      path == "/v1/spaces/focus" || path == "/v1/space/focus" ||
      path == "/v1/spaces/close" || path == "/v1/snapshot" || path == "/v1/batch" ||
      path == "/v1/navigate" || path == "/v1/eval" || path == "/v1/import/chrome") {
    std::move(reply).Run(405, ErrorJson("Method not allowed"));
    return;
  }
  std::move(reply).Run(404, ErrorJson("Unknown path"));
}

}  // namespace agent_browser
