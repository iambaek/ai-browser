// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_CONSTANTS_H_
#define CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_CONSTANTS_H_

namespace agent_browser {

// Fork version of the Agent Browser overlay, independent of the pinned
// Chromium version reported by chrome://version.
inline constexpr char kForkVersion[] = "0.2.0";
inline constexpr char kProductName[] = "Agent Browser";

// Local control channel. 9222 is Chrome's usual DevTools port; 9333-9444 is
// Chromium's remote-debugging tethering range. 9244 sits in neither.
inline constexpr int kDefaultControlPort = 9244;
inline constexpr char kControlPortSwitch[] = "agent-browser-port";
inline constexpr char kNoImportPromptSwitch[] = "agent-browser-no-import-prompt";

// State directory under $HOME. Mode 0700, token file mode 0600.
// The CLI reads this path; it does not depend on the Chromium user-data dir
// name, which branding changes.
inline constexpr char kStateDirName[] = ".agent-browser";
inline constexpr char kTokenFileName[] = "token";
inline constexpr char kPortFileName[] = "port";

inline constexpr int kMaxRequestBytes = 2 * 1024 * 1024;
inline constexpr int kEvalTimeoutSeconds = 45;
inline constexpr int kNavigateTimeoutSeconds = 45;

}  // namespace agent_browser

#endif  // CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_CONSTANTS_H_
