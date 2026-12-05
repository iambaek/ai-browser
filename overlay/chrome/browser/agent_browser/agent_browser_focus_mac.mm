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

bool AskToImportChrome() {
  @autoreleasepool {
    NSAlert* alert = [[NSAlert alloc] init];
    alert.messageText = @"Google Chrome 데이터 가져오기";
    alert.informativeText =
        @"북마크, 방문 기록, 비밀번호, 쿠키를 이 프로필로 가져옵니다. "
        @"비밀번호와 쿠키를 복호화하려면 macOS 키체인 승인이 필요합니다. "
        @"데이터는 이 Mac 밖으로 나가지 않습니다.";
    [alert addButtonWithTitle:@"가져오기"];
    [alert addButtonWithTitle:@"나중에"];
    alert.alertStyle = NSAlertStyleInformational;
    return [alert runModal] == NSAlertFirstButtonReturn;
  }
}

}  // namespace agent_browser
