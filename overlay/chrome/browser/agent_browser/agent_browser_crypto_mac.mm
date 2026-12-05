// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#import <Foundation/Foundation.h>
#import <Security/Security.h>

#include "chrome/browser/agent_browser/agent_browser_crypto_mac.h"

namespace agent_browser {

bool ReadChromeSafeStorageSecret(std::string* secret, std::string* error) {
  if (!secret || !error) {
    return false;
  }
  secret->clear();
  error->clear();

  @autoreleasepool {
    NSDictionary* query = @{
      (__bridge id)kSecClass : (__bridge id)kSecClassGenericPassword,
      (__bridge id)kSecAttrService : @"Chrome Safe Storage",
      (__bridge id)kSecAttrAccount : @"Chrome",
      (__bridge id)kSecReturnData : @YES,
      (__bridge id)kSecMatchLimit : (__bridge id)kSecMatchLimitOne,
    };
    CFTypeRef result = nullptr;
    OSStatus status =
        SecItemCopyMatching((__bridge CFDictionaryRef)query, &result);
    if (status != errSecSuccess || result == nullptr) {
      switch (status) {
        case errSecItemNotFound:
          *error = "Chrome Safe Storage was not found in Keychain";
          break;
        case errSecUserCanceled:
          *error = "Keychain prompt was canceled";
          break;
        case errSecAuthFailed:
          *error = "Keychain authentication failed";
          break;
        case errSecInteractionNotAllowed:
          *error = "Keychain UI is not allowed in this session";
          break;
        default:
          *error = "SecItemCopyMatching failed: " + std::to_string(status);
          break;
      }
      return false;
    }
    NSData* data = (__bridge_transfer NSData*)result;
    if (data.length == 0) {
      *error = "Chrome Safe Storage is empty";
      return false;
    }
    secret->assign(reinterpret_cast<const char*>(data.bytes), data.length);
    return true;
  }
}

}  // namespace agent_browser
