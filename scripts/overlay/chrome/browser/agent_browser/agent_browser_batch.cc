// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/agent_browser/agent_browser_space.h"

#include <memory>
#include <string>
#include <utility>

#include "base/functional/bind.h"
#include "base/strings/string_number_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "base/values.h"
#include "url/gurl.h"

namespace agent_browser {
namespace {

bool Allowed(const GURL& url) {
  return url.IsAboutBlank() || url.SchemeIsHTTPOrHTTPS();
}

class BatchRunner {
 public:
  BatchRunner(base::WeakPtr<AgentSpace> space,
              base::Value::List actions,
              SpaceCallback done)
      : space_(std::move(space)),
        actions_(std::move(actions)),
        done_(std::move(done)) {}

  void Start(std::unique_ptr<BatchRunner> self) {
    self_ = std::move(self);
    Step();
  }

 private:
  void Step() {
    if (!space_) {
      Finish(base::unexpected("Agent Space is gone"));
      return;
    }
    if (index_ >= actions_.size()) {
      base::Value::Dict payload;
      payload.Set("ok", true);
      payload.Set("results", std::move(results_));
      if (!last_text_.empty()) {
        base::Value::Dict snapshot;
        snapshot.Set("text", last_text_);
        payload.Set("snapshot", std::move(snapshot));
      }
      payload.Set("space", space_->Status());
      Finish(std::move(payload));
      return;
    }
    const base::Value& current = actions_[index_++];
    if (!current.is_dict()) {
      results_.Append("action is not an object");
      Step();
      return;
    }
    const base::Value::Dict& action = current.GetDict();
    const std::string* op = action.FindString("op");
    if (!op) {
      results_.Append("action needs an op");
      Step();
      return;
    }
    if (*op == "navigate") {
      const std::string* url_text = action.FindString("url");
      GURL url(url_text ? *url_text : std::string());
      if (!Allowed(url)) {
        results_.Append("navigate url is not allowed");
        Step();
        return;
      }
      space_->Navigate(
          url, base::BindOnce(&BatchRunner::After, base::Unretained(this)));
      return;
    }
    if (*op == "snapshot" || *op == "capture") {
      space_->CaptureSnapshot(
          base::BindOnce(&BatchRunner::AfterSnapshot, base::Unretained(this), *op));
      return;
    }
    if (*op == "wait") {
      int ms = action.FindInt("ms").value_or(0);
      if (ms < 0) {
        ms = 0;
      }
      if (ms > 10000) {
        ms = 10000;
      }
      timer_.Start(FROM_HERE, base::Milliseconds(ms),
                   base::BindOnce(&BatchRunner::AfterWait, base::Unretained(this)));
      return;
    }
    if (*op == "click" || *op == "fill" || *op == "type") {
      const std::string* ref = action.FindString("ref");
      int number = 0;
      if (!ref || ref->size() < 2 || (*ref)[0] != '@' ||
          !base::StringToInt(ref->substr(1), &number)) {
        results_.Append("ref must look like @1");
        Step();
        return;
      }
      const std::string* text = action.FindString("text");
      space_->ActOnRef(*op, number, text ? *text : std::string(),
                       base::BindOnce(&BatchRunner::After, base::Unretained(this)));
      return;
    }
    results_.Append("unsupported op " + *op);
    Step();
  }

  void After(base::expected<base::Value::Dict, std::string> result) {
    if (!result.has_value()) {
      results_.Append(result.error());
    } else {
      results_.Append(std::move(result.value()));
    }
    Step();
  }

  void AfterSnapshot(std::string op,
                     base::expected<base::Value::Dict, std::string> result) {
    if (!result.has_value()) {
      results_.Append(result.error());
    } else {
      if (const base::Value::Dict* snapshot = result->FindDict("snapshot")) {
        if (const std::string* text = snapshot->FindString("text")) {
          last_text_ = *text;
        }
      }
      base::Value::Dict entry;
      entry.Set("op", op);
      entry.Set("ok", true);
      if (!last_text_.empty()) {
        entry.Set("text", last_text_);
      }
      results_.Append(std::move(entry));
    }
    Step();
  }

  void AfterWait() {
    base::Value::Dict entry;
    entry.Set("op", "wait");
    entry.Set("ok", true);
    results_.Append(std::move(entry));
    Step();
  }

  void Finish(base::expected<base::Value::Dict, std::string> result) {
    std::move(done_).Run(std::move(result));
    std::unique_ptr<BatchRunner> self = std::move(self_);
    if (self) {
      base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(FROM_HERE,
                                                                 std::move(self));
    }
  }

  base::WeakPtr<AgentSpace> space_;
  base::Value::List actions_;
  SpaceCallback done_;
  base::Value::List results_;
  std::string last_text_;
  size_t index_ = 0;
  base::OneShotTimer timer_;
  std::unique_ptr<BatchRunner> self_;
};

}  // namespace

void AgentSpace::RunBatch(base::Value::List actions, SpaceCallback callback) {
  auto runner = std::make_unique<BatchRunner>(weak_factory_.GetWeakPtr(),
                                              std::move(actions),
                                              std::move(callback));
  BatchRunner* raw = runner.get();
  raw->Start(std::move(runner));
}

}  // namespace agent_browser
