// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_EXTRA_PARTS_H_
#define CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_EXTRA_PARTS_H_

#include <memory>

#include "base/memory/raw_ptr.h"
#include "chrome/browser/chrome_browser_main_extra_parts.h"

class Profile;

namespace agent_browser {
class AgentBrowserService;
}

namespace agent_browser {

// Startup hook registered from ChromeBrowserMainParts::Create on macOS.
// Owns the localhost control service for the initial profile.
class AgentBrowserExtraParts : public ChromeBrowserMainExtraParts {
 public:
  AgentBrowserExtraParts();
  AgentBrowserExtraParts(const AgentBrowserExtraParts&) = delete;
  AgentBrowserExtraParts& operator=(const AgentBrowserExtraParts&) = delete;
  ~AgentBrowserExtraParts() override;

  // ChromeBrowserMainExtraParts:
  void PostProfileInit(Profile* profile, bool is_initial_profile) override;
  void PostBrowserStart() override;
  void PostMainMessageLoopRun() override;

 private:
  raw_ptr<Profile> profile_ = nullptr;
  std::unique_ptr<AgentBrowserService> service_;
  bool started_ = false;
};

}  // namespace agent_browser

#endif  // CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_EXTRA_PARTS_H_
