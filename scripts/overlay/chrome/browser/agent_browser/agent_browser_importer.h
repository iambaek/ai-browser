// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_IMPORTER_H_
#define CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_IMPORTER_H_

#include <string>

#include "base/functional/callback.h"
#include "base/values.h"

class Profile;

namespace agent_browser {

struct ImportResult {
  bool ok = false;
  std::string error;
  std::string profile_name;
  int bookmarks = 0;
  int history = 0;
  int passwords = 0;
  int cookies = 0;
  int extensions = 0;
  int tabs = 0;
  int tab_groups = 0;
  base::Value::List warnings;

  base::Value::Dict ToDict() const;
};

// Copies bookmarks, history, passwords, cookies, enabled extensions, and
// the last Chrome session (open tabs and tab groups) into `target`.
// Passwords and encrypted cookies are decrypted with the Chrome Safe Storage
// keychain item. Nothing is uploaded. `chrome_profile` empty means the
// last-used Chrome profile. Partitioned (CHIPS) cookies are skipped.
// Encrypted session files are reported as a warning and skipped.
void ImportChromeProfile(Profile* target,
                         const std::string& chrome_profile,
                         base::OnceCallback<void(ImportResult)> callback);

}  // namespace agent_browser

#endif  // CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_IMPORTER_H_
