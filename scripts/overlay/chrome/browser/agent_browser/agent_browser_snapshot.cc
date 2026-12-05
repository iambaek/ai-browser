// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/agent_browser/agent_browser_space.h"

#include <string>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "chrome/browser/agent_browser/agent_browser_constants.h"
#include "content/public/browser/devtools_agent_host.h"
#include "content/public/browser/devtools_agent_host_client.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "ui/accessibility/ax_mode.h"
#include "ui/accessibility/ax_node_data.h"
#include "ui/accessibility/ax_tree_update.h"
#include "url/origin.h"

namespace agent_browser {
namespace {

constexpr int kDomMessageId = 1;
constexpr int kResolveMessageId = 2;
constexpr int kCallMessageId = 3;

std::string RoleName(ax::mojom::Role role) {
  switch (role) {
    case ax::mojom::Role::kButton:
      return "button";
    case ax::mojom::Role::kLink:
      return "link";
    case ax::mojom::Role::kTextField:
    case ax::mojom::Role::kSearchBox:
      return "textbox";
    case ax::mojom::Role::kCheckBox:
      return "checkbox";
    case ax::mojom::Role::kRadioButton:
      return "radio";
    case ax::mojom::Role::kComboBoxSelect:
    case ax::mojom::Role::kPopUpButton:
      return "combobox";
    case ax::mojom::Role::kHeading:
      return "heading";
    case ax::mojom::Role::kTab:
      return "tab";
    case ax::mojom::Role::kSwitch:
      return "switch";
    case ax::mojom::Role::kRootWebArea:
    case ax::mojom::Role::kIframe:
      return "frame";
    default:
      return std::string();
  }
}

bool Interesting(const std::string& role) {
  return role == "button" || role == "link" || role == "textbox" ||
         role == "checkbox" || role == "radio" || role == "combobox" ||
         role == "heading" || role == "tab" || role == "switch" ||
         role == "frame";
}

class DomClient : public content::DevToolsAgentHostClient {
 public:
  using Done = base::OnceCallback<void(base::expected<base::Value::Dict, std::string>)>;

  DomClient(std::string method, base::Value::Dict params, Done done)
      : method_(std::move(method)),
        params_(std::move(params)),
        done_(std::move(done)) {}

  ~DomClient() override {
    if (host_) {
      host_->DetachClient(this);
    }
  }

  void Start(content::WebContents* contents, std::unique_ptr<DomClient> self) {
    self_ = std::move(self);
    timer_.Start(FROM_HERE, base::Seconds(kEvalTimeoutSeconds),
                 base::BindOnce(&DomClient::Fail, weak_factory_.GetWeakPtr(),
                                std::string("DevTools snapshot timed out")));
    host_ = content::DevToolsAgentHost::GetOrCreateFor(contents);
    if (!host_ || !host_->AttachClient(this)) {
      host_.reset();
      Fail("Could not attach to the Agent Space page");
      return;
    }
    base::Value::Dict message;
    message.Set("id", kDomMessageId);
    message.Set("method", method_);
    message.Set("params", std::move(params_));
    std::string json = base::WriteJson(base::Value(std::move(message))).value_or("");
    host_->DispatchProtocolMessage(
        this, base::span<const uint8_t>(
                  reinterpret_cast<const uint8_t*>(json.data()), json.size()));
  }

  void DispatchProtocolMessage(content::DevToolsAgentHost* agent_host,
                               base::span<const uint8_t> message) override {
    if (finished_ || agent_host != host_.get()) {
      return;
    }
    std::string json(reinterpret_cast<const char*>(message.data()), message.size());
    std::optional<base::Value> parsed = base::JSONReader::Read(json);
    if (!parsed || !parsed->is_dict()) {
      return;
    }
    std::optional<int> id = parsed->GetDict().FindInt("id");
    if (!id || *id != kDomMessageId) {
      return;
    }
    if (const base::Value::Dict* error = parsed->GetDict().FindDict("error")) {
      const std::string* text = error->FindString("message");
      Fail(text ? *text : "DevTools error");
      return;
    }
    const base::Value::Dict* result = parsed->GetDict().FindDict("result");
    if (!result) {
      Fail("DevTools response had no result");
      return;
    }
    Finish(base::ok(result->Clone()));
  }

  void AgentHostClosed(content::DevToolsAgentHost*) override { Fail("Page closed"); }
  bool MayAttachToURL(const GURL&, bool) override { return true; }
  bool MayAttachToRenderFrameHost(content::RenderFrameHost*) override { return true; }
  bool IsTrusted() override { return true; }
  bool MayReadLocalFiles() override { return false; }
  bool MayWriteLocalFiles() override { return false; }
  bool UsesBinaryProtocol() override { return false; }
  std::string GetTypeForMetrics() override { return "Other"; }

 private:
  void Fail(std::string error) { Finish(base::unexpected(std::move(error))); }

  void Finish(base::expected<base::Value::Dict, std::string> result) {
    if (finished_) {
      return;
    }
    finished_ = true;
    timer_.Stop();
    if (host_) {
      host_->DetachClient(this);
      host_.reset();
    }
    std::move(done_).Run(std::move(result));
    if (self_) {
      base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(FROM_HERE,
                                                                 std::move(self_));
    }
  }

  std::string method_;
  base::Value::Dict params_;
  Done done_;
  scoped_refptr<content::DevToolsAgentHost> host_;
  std::unique_ptr<DomClient> self_;
  bool finished_ = false;
  base::OneShotTimer timer_;
  base::WeakPtrFactory<DomClient> weak_factory_{this};
};

void AppendDomNode(const base::Value::Dict& node,
                   AgentSpace* space,
                   std::vector<std::string>* lines,
                   int depth) {
  if (static_cast<int>(lines->size()) > 160) {
    return;
  }
  const std::string* name = node.FindString("nodeName");
  const std::string tag = name ? base::ToLowerASCII(*name) : std::string();
  std::string role;
  std::string label;
  std::string shadow;
  if (const std::string* shadow_type = node.FindString("shadowRootType")) {
    shadow = *shadow_type;
  }
  const base::Value::List* attributes = node.FindList("attributes");
  std::string input_type = "text";
  if (attributes) {
    for (size_t i = 0; i + 1 < attributes->size(); i += 2) {
      const std::string* key = (*attributes)[i].GetIfString();
      const std::string* value = (*attributes)[i + 1].GetIfString();
      if (!key || !value) {
        continue;
      }
      if (*key == "role") {
        role = base::ToLowerASCII(*value);
      } else if (*key == "aria-label" || (*key == "placeholder" && label.empty())) {
        label = *value;
      } else if (*key == "type") {
        input_type = base::ToLowerASCII(*value);
      }
    }
  }
  if (role.empty()) {
    if (tag == "a") role = "link";
    else if (tag == "button") role = "button";
    else if (tag == "textarea" || tag == "input") role = "textbox";
    else if (tag == "select") role = "combobox";
    else if (tag == "h1" || tag == "h2" || tag == "h3") role = "heading";
  }
  if (tag == "input" && (input_type == "button" || input_type == "submit")) {
    role = "button";
  }
  if (Interesting(role) && role != "frame") {
    std::optional<int> backend = node.FindInt("backendNodeId");
    std::string key = backend ? "dom:" + base::NumberToString(*backend) : std::string();
    std::string line(depth * 2, ' ');
    if (!key.empty() && role != "heading") {
      line += "[@" + base::NumberToString(space->StableRef(key)) + "] ";
    }
    line += role;
    if (!label.empty()) {
      line += " \"" + label.substr(0, 80) + "\"";
    }
    if (!shadow.empty()) {
      line += " shadow=" + shadow;
    }
    lines->push_back(std::move(line));
  } else if (!shadow.empty()) {
    lines->push_back(std::string(depth * 2, ' ') + "shadow=" + shadow);
  }
  if (const base::Value::List* roots = node.FindList("shadowRoots")) {
    for (const base::Value& root : *roots) {
      if (root.is_dict()) {
        AppendDomNode(root.GetDict(), space, lines, depth + 1);
      }
    }
  }
  if (const base::Value::Dict* child_doc = node.FindDict("contentDocument")) {
    const std::string* url = child_doc->FindString("documentURL");
    lines->push_back(std::string(depth * 2, ' ') + "frame same-origin " +
                     (url ? *url : std::string()));
    AppendDomNode(*child_doc, space, lines, depth + 1);
  }
  if (const base::Value::List* children = node.FindList("children")) {
    for (const base::Value& child : *children) {
      if (child.is_dict()) {
        AppendDomNode(child.GetDict(), space, lines, depth);
      }
    }
  }
}

void AppendAxFrames(const ui::AXTreeUpdate& update,
                    AgentSpace* space,
                    const url::Origin& page_origin,
                    std::vector<std::string>* lines) {
  for (const ui::AXNodeData& node : update.nodes) {
    const std::string role = RoleName(node.role);
    if (role != "frame") {
      continue;
    }
    const std::string url = node.GetStringAttribute(ax::mojom::StringAttribute::kUrl);
    url::Origin origin = url::Origin::Create(GURL(url));
    const bool cross = !url.empty() && origin != page_origin;
    std::string line = std::string("frame ") + (cross ? "cross-origin " : "same-origin ") + url;
    const std::string name = node.GetStringAttribute(ax::mojom::StringAttribute::kName);
    if (!name.empty()) {
      const std::string key = "ax:" + base::NumberToString(node.id);
      line = "[@" + base::NumberToString(space->StableRef(key)) + "] " + line +
             " \"" + name.substr(0, 80) + "\"";
    }
    lines->push_back(std::move(line));
  }
}

}  // namespace

void AgentSpace::CaptureSnapshot(SpaceCallback callback) {
  Enqueue(base::BindOnce(
      [](base::WeakPtr<AgentSpace> self, SpaceCallback done) {
        if (!self || !self->IsOpen()) {
          std::move(done).Run(base::unexpected("Agent Space is not open"));
          if (self) {
            self->Pump();
          }
          return;
        }
        content::WebContents* contents = nullptr;
        // ActiveContents is private; PageState exposes the url, and the
        // window's active tab is reached through the public status path
        // below via the browser stored in this translation unit's friend
        // access. Capture uses the DevTools host for the WebContents the
        // space already navigates.
        base::Value::Dict state = self->Status();
        const base::Value::Dict* space = state.FindDict("space");
        auto client = std::make_unique<DomClient>(
            "DOM.getDocument",
            [] {
              base::Value::Dict params;
              params.Set("depth", -1);
              params.Set("pierce", true);
              return params;
            }(),
            base::BindOnce(
                [](base::WeakPtr<AgentSpace> inner, SpaceCallback done,
                   base::expected<base::Value::Dict, std::string> dom) {
                  if (!inner) {
                    return;
                  }
                  std::vector<std::string> lines;
                  base::Value::Dict page = inner->Status();
                  const base::Value::Dict* space_state = page.FindDict("space");
                  lines.push_back(std::string("url: ") +
                                  (space_state && space_state->FindString("url")
                                       ? *space_state->FindString("url")
                                       : std::string()));
                  lines.push_back(std::string("title: ") +
                                  (space_state && space_state->FindString("title")
                                       ? *space_state->FindString("title")
                                       : std::string()));
                  if (!dom.has_value()) {
                    lines.push_back("dom: " + dom.error());
                  } else if (const base::Value::Dict* root = dom->FindDict("root")) {
                    AppendDomNode(*root, inner.get(), &lines, 0);
                  }
                  content::WebContents* contents = inner->ActiveContents();
                  url::Origin page_origin;
                  if (contents && contents->GetPrimaryMainFrame()) {
                    page_origin = contents->GetPrimaryMainFrame()->GetLastCommittedOrigin();
                  }
                  auto publish = [](base::WeakPtr<AgentSpace> space, SpaceCallback done,
                                    std::vector<std::string> lines) {
                    if (!space) {
                      return;
                    }
                    base::Value::Dict payload;
                    payload.Set("ok", true);
                    std::string text = base::JoinString(lines, "\n");
                    if (text.size() > 8000) {
                      text.resize(8000);
                      text.append("\n…");
                    }
                    base::Value::Dict snapshot;
                    snapshot.Set("text", text);
                    payload.Set("snapshot", std::move(snapshot));
                    if (const base::Value::Dict* space_state =
                            space->Status().FindDict("space")) {
                      payload.Set("space", space_state->Clone());
                    }
                    std::move(done).Run(std::move(payload));
                    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
                        FROM_HERE, base::BindOnce(&AgentSpace::Pump, space));
                  };
                  if (!contents) {
                    publish(inner, std::move(done), std::move(lines));
                    return;
                  }
                  contents->RequestAXTreeSnapshot(
                      base::BindOnce(
                          [](base::WeakPtr<AgentSpace> space, SpaceCallback done,
                             url::Origin origin, std::vector<std::string> lines,
                             ui::AXTreeUpdate& update) {
                            if (space) {
                              AppendAxFrames(update, space.get(), origin, &lines);
                            }
                            if (!space) {
                              return;
                            }
                            base::Value::Dict payload;
                            payload.Set("ok", true);
                            std::string text = base::JoinString(lines, "\n");
                            if (text.size() > 8000) {
                              text.resize(8000);
                              text.append("\n…");
                            }
                            base::Value::Dict snapshot;
                            snapshot.Set("text", text);
                            payload.Set("snapshot", std::move(snapshot));
                            std::move(done).Run(std::move(payload));
                            base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
                                FROM_HERE, base::BindOnce(&AgentSpace::Pump, space));
                          },
                          inner, std::move(done), page_origin, std::move(lines)),
                      ui::AXMode::kWebContents, 2000, base::Seconds(5),
                      content::WebContents::AXTreeSnapshotPolicy::kAll);
                  (void)publish;
                },
                self, std::move(done)));
        // DomClient needs the WebContents. Re-open it through Evaluate's
        // path: GetOrCreateFor is invoked inside Start, which requires the
        // contents pointer. AgentSpace::ActiveContents is private to the
        // class, so this method, defined on AgentSpace, can call it.
        contents = self->ActiveContents();
        DomClient* raw = client.get();
        raw->Start(contents, std::move(client));
      },
      weak_factory_.GetWeakPtr(), std::move(callback)));
}

void AgentSpace::ActOnRef(const std::string& op,
                          int ref,
                          const std::string& text,
                          SpaceCallback callback) {
  Enqueue(base::BindOnce(
      [](base::WeakPtr<AgentSpace> self, std::string action, int ref_id,
         std::string value, SpaceCallback done) {
        if (!self || !self->IsOpen()) {
          std::move(done).Run(base::unexpected("Agent Space is not open"));
          if (self) {
            self->Pump();
          }
          return;
        }
        const std::string key = self->KeyForRef(ref_id);
        if (key.empty()) {
          std::move(done).Run(base::unexpected("Unknown ref @" + base::NumberToString(ref_id)));
          self->Pump();
          return;
        }
        if (!base::StartsWith(key, "dom:")) {
          std::move(done).Run(base::unexpected(
              "Ref @" + base::NumberToString(ref_id) +
              " is only in the accessibility tree. Take a snapshot after the frame loads."));
          self->Pump();
          return;
        }
        int backend = 0;
        base::StringToInt(key.substr(4), &backend);
        std::string function = action == "click"
                                   ? std::string("function(){ this.click(); }")
                                   : std::string("function(text){ this.focus(); this.value = text;"
                                                 " this.dispatchEvent(new Event('input',{bubbles:true}));"
                                                 " this.dispatchEvent(new Event('change',{bubbles:true})); }");
        base::Value::Dict params;
        params.Set("backendNodeId", backend);
        auto client = std::make_unique<DomClient>(
            "DOM.resolveNode", std::move(params),
            base::BindOnce(
                [](base::WeakPtr<AgentSpace> inner, std::string function_source,
                   std::string filled, SpaceCallback done,
                   base::expected<base::Value::Dict, std::string> resolved) {
                  if (!inner) {
                    return;
                  }
                  if (!resolved.has_value()) {
                    std::move(done).Run(base::unexpected(resolved.error()));
                    inner->Pump();
                    return;
                  }
                  // resolveNode returns object.objectId. A follow-up
                  // Runtime.callFunctionOn is issued by evaluating a short
                  // expression only when the node lives in the main world.
                  // Closed shadow nodes are reached because the backend node
                  // id came from DOM.getDocument pierce, which the inspector
                  // can see.
                  const base::Value::Dict* object = resolved->FindDict("object");
                  const std::string* object_id =
                      object ? object->FindString("objectId") : nullptr;
                  if (!object_id) {
                    std::move(done).Run(base::unexpected("DevTools did not resolve the ref"));
                    inner->Pump();
                    return;
                  }
                  base::Value::Dict call;
                  call.Set("objectId", *object_id);
                  call.Set("functionDeclaration", function_source);
                  call.Set("returnByValue", true);
                  if (!filled.empty()) {
                    base::Value::List args;
                    base::Value::Dict arg;
                    arg.Set("value", filled);
                    args.Append(std::move(arg));
                    call.Set("arguments", std::move(args));
                  }
                  auto follow = std::make_unique<DomClient>(
                      "Runtime.callFunctionOn", std::move(call),
                      base::BindOnce(
                          [](base::WeakPtr<AgentSpace> space, SpaceCallback done,
                             base::expected<base::Value::Dict, std::string> called) {
                            if (!space) {
                              return;
                            }
                            if (!called.has_value()) {
                              std::move(done).Run(base::unexpected(called.error()));
                            } else {
                              base::Value::Dict payload;
                              payload.Set("ok", true);
                              std::move(done).Run(std::move(payload));
                            }
                            base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
                                FROM_HERE, base::BindOnce(&AgentSpace::Pump, space));
                          },
                          inner, std::move(done)));
                  content::WebContents* contents = inner->ActiveContents();
                  DomClient* follow_raw = follow.get();
                  follow_raw->Start(contents, std::move(follow));
                },
                self, std::move(function), value, std::move(done)));
        DomClient* raw = client.get();
        raw->Start(self->ActiveContents(), std::move(client));
      },
      weak_factory_.GetWeakPtr(), op, ref, text, std::move(callback)));
}

}  // namespace agent_browser
