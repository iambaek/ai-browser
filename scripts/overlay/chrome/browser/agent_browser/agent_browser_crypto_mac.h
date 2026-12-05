// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_CRYPTO_MAC_H_
#define CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_CRYPTO_MAC_H_

#include <string>

namespace agent_browser {

// Reads the macOS Keychain item Chrome uses for cookie and password
// encryption ("Chrome Safe Storage" / account "Chrome"). May show a system
// prompt. Returns false and sets `error` when the item is missing or the
// user cancels. The secret is the raw password bytes, not hex.
bool ReadChromeSafeStorageSecret(std::string* secret, std::string* error);

}  // namespace agent_browser

#endif  // CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_CRYPTO_MAC_H_
