// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/agent_browser/page_session.h"

#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/memory/scoped_refptr.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "chrome/browser/agent_browser/agent_browser_constants.h"
#include "content/public/browser/devtools_agent_host.h"
#include "content/public/browser/devtools_agent_host_client.h"
#include "content/public/browser/web_contents.h"

namespace agent_browser {
namespace {

constexpr int kMessageId = 1;

class EvalClient : public content::DevToolsAgentHostClient {
 public:
  explicit EvalClient(EvalCallback callback) : callback_(std::move(callback)) {}

  EvalClient(const EvalClient&) = delete;
  EvalClient& operator=(const EvalClient&) = delete;

  ~EvalClient() override {
    if (host_) {
      host_->DetachClient(this);
      host_.reset();
    }
  }

  void Start(content::WebContents* contents,
             std::string expression,
             std::unique_ptr<EvalClient> self) {
    self_ = std::move(self);
    expression_ = std::move(expression);
    timer_.Start(FROM_HERE, base::Seconds(kEvalTimeoutSeconds),
                 base::BindOnce(&EvalClient::OnTimeout,
                                weak_factory_.GetWeakPtr()));
    host_ = content::DevToolsAgentHost::GetOrCreateFor(contents);
    if (!host_ || !host_->AttachClient(this)) {
      // Attach failed, so DetachClient would be invalid.
      host_.reset();
      Finish(base::unexpected("Could not attach to the Agent Space page"));
      return;
    }
    base::Value::Dict params;
    params.Set("expression", expression_);
    params.Set("awaitPromise", true);
    params.Set("returnByValue", true);
    params.Set("userGesture", false);
    base::Value::Dict message;
    message.Set("id", kMessageId);
    message.Set("method", "Runtime.evaluate");
    message.Set("params", std::move(params));
    std::string json = base::WriteJson(base::Value(std::move(message)))
                           .value_or(std::string());
    host_->DispatchProtocolMessage(
        this, base::span<const uint8_t>(
                  reinterpret_cast<const uint8_t*>(json.data()), json.size()));
  }

  void DispatchProtocolMessage(content::DevToolsAgentHost* agent_host,
                               base::span<const uint8_t> message) override {
    if (done_ || agent_host != host_.get()) {
      return;
    }
    std::string json(reinterpret_cast<const char*>(message.data()),
                     message.size());
    std::optional<base::Value> parsed = base::JSONReader::Read(json);
    if (!parsed || !parsed->is_dict()) {
      return;
    }
    const base::Value::Dict& dict = parsed->GetDict();
    std::optional<int> id = dict.FindInt("id");
    if (!id || *id != kMessageId) {
      return;
    }
    const base::Value::Dict* result = dict.FindDict("result");
    if (!result) {
      Finish(base::unexpected("DevTools response had no result"));
      return;
    }
    if (const base::Value::Dict* exception =
            result->FindDict("exceptionDetails")) {
      std::string message_text = "JavaScript exception";
      if (const std::string* text = exception->FindString("text")) {
        message_text = *text;
      }
      if (const base::Value::Dict* details =
              exception->FindDict("exception")) {
        if (const std::string* description =
                details->FindString("description")) {
          message_text = *description;
        }
      }
      Finish(base::unexpected(std::move(message_text)));
      return;
    }
    const base::Value::Dict* remote = result->FindDict("result");
    if (!remote) {
      Finish(base::unexpected("DevTools response had no RemoteObject"));
      return;
    }
    if (const base::Value* value = remote->Find("value")) {
      Finish(base::Value(value->Clone()));
      return;
    }
    if (const std::string* type = remote->FindString("type");
        type && *type == "undefined") {
      Finish(base::Value());
      return;
    }
    Finish(base::unexpected("JavaScript result was not JSON-serializable"));
  }

  void AgentHostClosed(content::DevToolsAgentHost* agent_host) override {
    if (agent_host == host_.get()) {
      host_.reset();
    }
    if (!done_) {
      Finish(base::unexpected("Page target closed during evaluate"));
    }
  }

  bool MayAttachToURL(const GURL&, bool) override { return true; }
  bool MayAttachToRenderFrameHost(content::RenderFrameHost*) override {
    return true;
  }
  bool IsTrusted() override { return true; }
  bool MayReadLocalFiles() override { return false; }
  bool MayWriteLocalFiles() override { return false; }
  bool UsesBinaryProtocol() override { return false; }
  std::string GetTypeForMetrics() override { return "Other"; }

 private:
  void OnTimeout() {
    Finish(base::unexpected("Timed out waiting for JavaScript"));
  }

  void Finish(base::expected<base::Value, std::string> result) {
    if (done_) {
      return;
    }
    done_ = true;
    timer_.Stop();
    scoped_refptr<content::DevToolsAgentHost> host = std::move(host_);
    EvalCallback callback = std::move(callback_);
    std::unique_ptr<EvalClient> self = std::move(self_);
    if (host) {
      host->DetachClient(this);
    }
    std::move(callback).Run(std::move(result));
    if (self) {
      base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
          FROM_HERE, self.release());
    }
  }

  std::string expression_;
  EvalCallback callback_;
  scoped_refptr<content::DevToolsAgentHost> host_;
  std::unique_ptr<EvalClient> self_;
  bool done_ = false;
  base::OneShotTimer timer_;
  base::WeakPtrFactory<EvalClient> weak_factory_{this};
};

}  // namespace

void EvaluateInPage(content::WebContents* contents,
                    const std::string& expression,
                    EvalCallback callback) {
  if (!contents) {
    std::move(callback).Run(base::unexpected("Agent Space has no page"));
    return;
  }
  if (expression.empty()) {
    std::move(callback).Run(base::unexpected("Missing expression"));
    return;
  }
  auto client = std::make_unique<EvalClient>(std::move(callback));
  EvalClient* raw = client.get();
  raw->Start(contents, expression, std::move(client));
}

}  // namespace agent_browser
