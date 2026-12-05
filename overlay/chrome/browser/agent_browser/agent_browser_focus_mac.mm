// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/agent_browser/agent_browser_focus_mac.h"

#import <AppKit/AppKit.h>

namespace agent_browser {

void SuppressSpaceActivation(gfx::NativeWindow window) {
  NSWindow* ns_window = window.GetNativeNSWindow();
  if (!ns_window) {
    return;
  }
  // Ordering the window without activating the app is the difference between
  // ShowInactive and actually leaving the user's key window alone.
  [ns_window setHidesOnDeactivate:NO];
  [ns_window setAnimationBehavior:NSWindowAnimationBehaviorNone];
  [NSApp preventWindowOrdering];
  [ns_window orderWindow:NSWindowBelow relativeTo:0];
}

}  // namespace agent_browser
