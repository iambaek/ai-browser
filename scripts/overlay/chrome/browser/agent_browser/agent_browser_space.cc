// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/agent_browser/agent_browser_space.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/sequenced_task_runner.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "chrome/browser/agent_browser/agent_browser_constants.h"
#include "chrome/browser/agent_browser/agent_browser_focus_mac.h"
#include "chrome/browser/agent_browser/page_session.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/create_browser_window.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/web_contents.h"
#include "ui/base/base_window.h"
#include "ui/base/mojom/window_show_state.mojom.h"
#include "ui/base/page_transition_types.h"
#include "ui/base/window_open_disposition.h"

namespace agent_browser {
namespace {

bool IsAllowedAutomationUrl(const GURL& url) {
  return url.IsAboutBlank() || url.SchemeIsHTTPOrHTTPS();
}

}  // namespace

class AgentSpace::LoadWaiter : public content::WebContentsObserver {
 public:
  LoadWaiter(content::WebContents* contents,
             base::OnceCallback<void(bool, std::string)> callback)
      : content::WebContentsObserver(contents), callback_(std::move(callback)) {
    if (contents && contents->IsLoading()) {
      started_ = true;
    }
    timer_.Start(FROM_HERE, base::Seconds(kNavigateTimeoutSeconds),
                 base::BindOnce(&LoadWaiter::OnTimeout,
                                weak_factory_.GetWeakPtr()));
    fallback_.Start(
        FROM_HERE, base::Milliseconds(800),
        base::BindOnce(&LoadWaiter::OnQuiet, weak_factory_.GetWeakPtr()));
  }

  void DidStartNavigation(content::NavigationHandle* handle) override {
    if (handle && handle->IsInPrimaryMainFrame() && !handle->IsSameDocument()) {
      started_ = true;
    }
  }

  void DidStopLoading() override {
    if (started_) {
      Finish(true, std::string());
    }
  }

 private:
  void OnQuiet() {
    if (!started_ && web_contents() && !web_contents()->IsLoading()) {
      Finish(true, std::string());
    }
  }

  void OnTimeout() { Finish(false, "Timed out waiting for navigation"); }

  void Finish(bool ok, std::string error) {
    if (done_) {
      return;
    }
    done_ = true;
    timer_.Stop();
    fallback_.Stop();
    std::move(callback_).Run(ok, std::move(error));
  }

  base::OnceCallback<void(bool, std::string)> callback_;
  bool started_ = false;
  bool done_ = false;
  base::OneShotTimer timer_;
  base::OneShotTimer fallback_;
  base::WeakPtrFactory<LoadWaiter> weak_factory_{this};
};

AgentSpace::AgentSpace() = default;

AgentSpace::~AgentSpace() = default;

bool AgentSpace::IsOpen() const {
  return browser_ != nullptr;
}

void AgentSpace::SetId(std::string id) {
  id_ = std::move(id);
}

const std::string& AgentSpace::id() const {
  return id_;
}

void AgentSpace::SetProfilePath(base::FilePath path) {
  profile_path_ = std::move(path);
}

void AgentSpace::ClearRefs() {
  ref_by_key_.clear();
  key_by_ref_.clear();
  next_ref_ = 1;
}

int AgentSpace::StableRef(const std::string& key) {
  auto found = ref_by_key_.find(key);
  if (found != ref_by_key_.end()) {
    return found->second;
  }
  const int ref = next_ref_++;
  ref_by_key_[key] = ref;
  key_by_ref_[ref] = key;
  return ref;
}

std::string AgentSpace::KeyForRef(int ref) const {
  auto found = key_by_ref_.find(ref);
  if (found == key_by_ref_.end()) {
    return std::string();
  }
  return found->second;
}

void AgentSpace::Close() {
  if (browser_) {
    if (ui::BaseWindow* window = browser_->GetWindow()) {
      window->Close();
    }
    browser_ = nullptr;
    close_subscription_ = {};
  }
  ClearRefs();
}

content::WebContents* AgentSpace::ActiveContents() const {
  if (!browser_) {
    return nullptr;
  }
  TabStripModel* tabs = browser_->GetTabStripModel();
  if (!tabs) {
    return nullptr;
  }
  return tabs->GetActiveWebContents();
}

base::Value::Dict AgentSpace::PageState() const {
  base::Value::Dict state;
  state.Set("id", id_);
  state.Set("open", IsOpen());
  if (!profile_path_.empty()) {
    state.Set("profile", profile_path_.AsUTF8Unsafe());
  }
  content::WebContents* contents = ActiveContents();
  if (!contents) {
    state.Set("tabs", 0);
    return state;
  }
  TabStripModel* tabs = browser_->GetTabStripModel();
  state.Set("tabs", tabs ? tabs->count() : 0);
  state.Set("url", contents->GetVisibleURL().spec());
  state.Set("title", base::UTF16ToUTF8(contents->GetTitle()));
  state.Set("loading", contents->IsLoading());
  return state;
}

base::Value::Dict AgentSpace::Status() const {
  base::Value::Dict dict;
  dict.Set("ok", true);
  dict.Set("space", PageState());
  return dict;
}

void AgentSpace::OnBrowserClosed(BrowserWindowInterface* browser) {
  if (browser_.get() == browser) {
    browser_ = nullptr;
    close_subscription_ = {};
  }
}

void AgentSpace::Enqueue(base::OnceClosure task) {
  queue_.push_back(std::move(task));
  if (!running_) {
    Pump();
  }
}

void AgentSpace::Pump() {
  if (queue_.empty()) {
    running_ = false;
    return;
  }
  running_ = true;
  base::OnceClosure task = std::move(queue_.front());
  queue_.pop_front();
  std::move(task).Run();
}

void AgentSpace::Open(Profile* profile, const GURL& url, SpaceCallback callback) {
  if (!profile) {
    std::move(callback).Run(base::unexpected("No browser profile"));
    return;
  }
  if (!IsAllowedAutomationUrl(url)) {
    std::move(callback).Run(base::unexpected(
        "Only http, https, and about:blank can be opened in Agent Space"));
    return;
  }
  if (!browser_) {
    BrowserWindowCreateParams params(profile, /*from_user_gesture=*/false);
    params.initial_show_state = ui::mojom::WindowShowState::kInactive;
    params.should_trigger_session_restore = false;
    params.omit_from_session_restore = true;
    params.user_title =
        id_.empty() ? std::string("Agent Space") : "Agent Space " + id_;
    browser_ = CreateBrowserWindow(std::move(params));
    if (!browser_) {
      std::move(callback).Run(
          base::unexpected("Could not create the Agent Space window"));
      return;
    }
    close_subscription_ = browser_->RegisterBrowserDidClose(base::BindRepeating(
        &AgentSpace::OnBrowserClosed, weak_factory_.GetWeakPtr()));
    NavigateParams nav(browser_, url, ui::PAGE_TRANSITION_TYPED);
    nav.disposition = WindowOpenDisposition::NEW_FOREGROUND_TAB;
    nav.window_action = NavigateParams::WindowAction::kShowWindowInactive;
    nav.user_gesture = false;
    nav.original_user_gesture = false;
    Navigate(&nav);
    if (ui::BaseWindow* window = browser_->GetWindow()) {
      window->ShowInactive();
      SuppressSpaceActivation(window->GetNativeWindow());
    }
    content::WebContents* contents = ActiveContents();
    if (!contents) {
      std::move(callback).Run(base::unexpected("Agent Space has no tab"));
      return;
    }
    load_waiter_ = std::make_unique<LoadWaiter>(
        contents, base::BindOnce(
                      [](base::WeakPtr<AgentSpace> self, SpaceCallback done,
                         bool ok, std::string error) {
                        if (!self) {
                          return;
                        }
                        self->load_waiter_.reset();
                        if (!ok) {
                          std::move(done).Run(base::unexpected(std::move(error)));
                          return;
                        }
                        base::Value::Dict dict = self->PageState();
                        dict.Set("ok", true);
                        std::move(done).Run(std::move(dict));
                      },
                      weak_factory_.GetWeakPtr(), std::move(callback)));
    return;
  }

  if (ui::BaseWindow* window = browser_->GetWindow()) {
    window->ShowInactive();
    SuppressSpaceActivation(window->GetNativeWindow());
  }
  Navigate(url, std::move(callback));
}

void AgentSpace::Focus(SpaceCallback callback) {
  if (!browser_) {
    std::move(callback).Run(base::unexpected("Agent Space is not open"));
    return;
  }
  if (ui::BaseWindow* window = browser_->GetWindow()) {
    window->Show();
    window->Activate();
  }
  base::Value::Dict dict = PageState();
  dict.Set("ok", true);
  dict.Set("focused", true);
  std::move(callback).Run(std::move(dict));
}

void AgentSpace::Navigate(const GURL& url, SpaceCallback callback) {
  if (!IsAllowedAutomationUrl(url)) {
    std::move(callback).Run(base::unexpected(
        "Only http, https, and about:blank can be opened in Agent Space"));
    return;
  }
  Enqueue(base::BindOnce(
      [](base::WeakPtr<AgentSpace> self, GURL target, SpaceCallback done) {
        if (!self || !self->browser_) {
          std::move(done).Run(base::unexpected("Agent Space is not open"));
          if (self) {
            self->Pump();
          }
          return;
        }
        content::WebContents* contents = self->ActiveContents();
        if (!contents) {
          std::move(done).Run(base::unexpected("Agent Space has no tab"));
          self->Pump();
          return;
        }
        content::NavigationController::LoadURLParams params(target);
        params.transition_type = ui::PAGE_TRANSITION_TYPED;
        contents->GetController().LoadURLWithParams(params);
        self->load_waiter_ = std::make_unique<LoadWaiter>(
            contents,
            base::BindOnce(&AgentSpace::FinishNavigate, self, std::move(done)));
      },
      weak_factory_.GetWeakPtr(), url, std::move(callback)));
}

void AgentSpace::FinishNavigate(SpaceCallback callback,
                                bool ok,
                                std::string error) {
  load_waiter_.reset();
  if (ok) {
    ClearRefs();
  }
  if (!ok) {
    std::move(callback).Run(base::unexpected(std::move(error)));
  } else {
    base::Value::Dict dict = PageState();
    dict.Set("ok", true);
    std::move(callback).Run(std::move(dict));
  }
  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&AgentSpace::Pump, weak_factory_.GetWeakPtr()));
}

void AgentSpace::Evaluate(const std::string& expression, SpaceCallback callback) {
  Enqueue(base::BindOnce(
      [](base::WeakPtr<AgentSpace> self, std::string source, SpaceCallback done) {
        if (!self || !self->browser_) {
          std::move(done).Run(base::unexpected("Agent Space is not open"));
          if (self) {
            self->Pump();
          }
          return;
        }
        EvaluateInPage(
            self->ActiveContents(), source,
            base::BindOnce(
                [](base::WeakPtr<AgentSpace> inner, SpaceCallback done,
                   base::expected<base::Value, std::string> result) {
                  if (!result.has_value()) {
                    std::move(done).Run(base::unexpected(result.error()));
                  } else {
                    base::Value::Dict dict;
                    dict.Set("ok", true);
                    dict.Set("value", std::move(result.value()));
                    if (inner) {
                      dict.Set("space", inner->PageState());
                    }
                    std::move(done).Run(std::move(dict));
                  }
                  if (inner) {
                    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
                        FROM_HERE,
                        base::BindOnce(&AgentSpace::Pump, inner));
                  }
                },
                self, std::move(done)));
      },
      weak_factory_.GetWeakPtr(), expression, std::move(callback)));
}

}  // namespace agent_browser
