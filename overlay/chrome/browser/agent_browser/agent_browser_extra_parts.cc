// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/agent_browser/agent_browser_extra_parts.h"

#include "base/logging.h"
#include "chrome/browser/agent_browser/agent_browser_service.h"
#include "chrome/browser/profiles/profile.h"

namespace agent_browser {

AgentBrowserExtraParts::AgentBrowserExtraParts() = default;

AgentBrowserExtraParts::~AgentBrowserExtraParts() {
  service_.reset();
  profile_ = nullptr;
}

void AgentBrowserExtraParts::PostProfileInit(Profile* profile,
                                             bool is_initial_profile) {
  if (!is_initial_profile || !profile || profile->IsOffTheRecord()) {
    return;
  }
  if (!profile_) {
    profile_ = profile;
  }
}

void AgentBrowserExtraParts::PostBrowserStart() {
  if (started_ || !profile_) {
    return;
  }
  started_ = true;
  service_ = std::make_unique<AgentBrowserService>();
  service_->Start(profile_);
  LOG(INFO) << "Agent Browser control service starting";
}

void AgentBrowserExtraParts::PostMainMessageLoopRun() {
  if (service_) {
    service_->Shutdown();
    service_.reset();
  }
  profile_ = nullptr;
}

}  // namespace agent_browser
