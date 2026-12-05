// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_FOCUS_MAC_H_
#define CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_FOCUS_MAC_H_

#include "ui/gfx/native_ui_types.h"

namespace agent_browser {

// Keeps an Agent Space window from becoming the key window and from
// activating the application. The user's window stays in front.
void SuppressSpaceActivation(gfx::NativeWindow window);

// Asks whether to import the local Google Chrome profile. Button titles are
// literal strings so a missing Chromium .pak string cannot CHECK-fail.
bool AskToImportChrome();

}  // namespace agent_browser

#endif  // CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_FOCUS_MAC_H_
