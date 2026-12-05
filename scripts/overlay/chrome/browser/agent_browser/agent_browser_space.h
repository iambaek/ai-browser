// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_SPACE_H_
#define CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_SPACE_H_

#include <deque>
#include <map>
#include <string>

#include "base/files/file_path.h"

#include "base/callback_list.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/types/expected.h"
#include "base/values.h"
#include "url/gurl.h"

class BrowserWindowInterface;
class Profile;

namespace content {
class WebContents;
}

namespace agent_browser {

using SpaceCallback =
    base::OnceCallback<void(base::expected<base::Value::Dict, std::string>)>;

// One agent workspace: its own profile and a background window. The window
// stays inactive unless Focus() is called. @N refs come from the engine
// snapshot and survive until the next navigation.
class AgentSpace {
 public:
  AgentSpace();
  AgentSpace(const AgentSpace&) = delete;
  AgentSpace& operator=(const AgentSpace&) = delete;
  ~AgentSpace();

  void SetId(std::string id);
  const std::string& id() const;
  void SetProfilePath(base::FilePath path);

  void Open(Profile* profile, const GURL& url, SpaceCallback callback);
  void Focus(SpaceCallback callback);
  void Close();
  void Navigate(const GURL& url, SpaceCallback callback);
  void Evaluate(const std::string& expression, SpaceCallback callback);
  void CaptureSnapshot(SpaceCallback callback);
  void ActOnRef(const std::string& op,
                int ref,
                const std::string& text,
                SpaceCallback callback);
  void RunBatch(base::Value::List actions, SpaceCallback callback);

  void ClearRefs();
  int StableRef(const std::string& key);
  std::string KeyForRef(int ref) const;

  base::Value::Dict Status() const;
  bool IsOpen() const;

 private:
  class LoadWaiter;

  void OnBrowserClosed(BrowserWindowInterface* browser);
  void Enqueue(base::OnceClosure task);
  void Pump();
  content::WebContents* ActiveContents() const;
  void FinishNavigate(SpaceCallback callback, bool ok, std::string error);
  base::Value::Dict PageState() const;

  std::string id_;
  base::FilePath profile_path_;
  std::map<std::string, int> ref_by_key_;
  std::map<int, std::string> key_by_ref_;
  int next_ref_ = 1;
  raw_ptr<BrowserWindowInterface> browser_ = nullptr;
  base::CallbackListSubscription close_subscription_;
  std::deque<base::OnceClosure> queue_;
  bool running_ = false;
  std::unique_ptr<LoadWaiter> load_waiter_;

  base::WeakPtrFactory<AgentSpace> weak_factory_{this};
};

}  // namespace agent_browser

#endif  // CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_SPACE_H_
