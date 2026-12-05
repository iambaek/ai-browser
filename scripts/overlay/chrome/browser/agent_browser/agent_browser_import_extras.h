// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_IMPORT_EXTRAS_H_
#define CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_IMPORT_EXTRAS_H_

#include <string>
#include <vector>

#include "base/files/file_path.h"
#include "base/values.h"
#include "chrome/browser/agent_browser/agent_browser_importer.h"

class Profile;

namespace agent_browser {

struct ImportedExtension {
  base::FilePath path;
  std::string id;
  std::string name;
};

struct ImportedTab {
  std::string url;
  std::string group_id;
  std::string group_title;
};

struct ChromeExtras {
  std::vector<ImportedExtension> extensions;
  std::vector<ImportedTab> tabs;
  int tab_groups = 0;
  base::Value::List warnings;
};

// File-thread read of enabled Chrome extensions and the last session file.
ChromeExtras ReadChromeExtras(const base::FilePath& profile_dir);

// UI-thread install of those extensions and restoration of tabs into `profile`.
void ApplyChromeExtras(Profile* profile, ChromeExtras extras, ImportResult* result);

}  // namespace agent_browser

#endif  // CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_IMPORT_EXTRAS_H_
