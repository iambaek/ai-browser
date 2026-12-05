// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/agent_browser/agent_browser_import_extras.h"

#include <map>
#include <memory>
#include <set>
#include <utility>

#include "base/files/file_enumerator.h"
#include "base/files/file_util.h"
#include "base/json/json_reader.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/thread_pool.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser.h"
#include "components/sessions/core/session_id.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/profile_browser_collection.h"
#include "chrome/browser/ui/navigator/browser_navigator.h"
#include "chrome/browser/ui/navigator/browser_navigator_params.h"
#include "chrome/browser/ui/tabs/tab_strip_model.h"
#include "ui/base/page_transition_types.h"
#include "ui/base/window_open_disposition.h"
#include "components/sessions/core/command_storage_backend.h"
#include "components/sessions/core/command_storage_manager.h"
#include "components/sessions/core/serialized_navigation_entry.h"
#include "components/sessions/core/session_service_commands.h"
#include "components/sessions/core/session_types.h"
#include "components/tab_groups/tab_group_id.h"
#include "components/tab_groups/tab_group_visual_data.h"
#include "extensions/browser/unpacked_installer.h"
#include "url/gurl.h"

namespace agent_browser {
namespace {

constexpr int kMaxExtensions = 100;
constexpr int kMaxTabs = 200;

base::FilePath NewestExtensionVersion(const base::FilePath& extension_dir) {
  base::FilePath best;
  base::FileEnumerator dirs(extension_dir, false, base::FileEnumerator::DIRECTORIES);
  for (base::FilePath version = dirs.Next(); !version.empty(); version = dirs.Next()) {
    if (base::PathExists(version.AppendASCII("manifest.json"))) {
      best = version;
    }
  }
  return best;
}

void ReadExtensions(const base::FilePath& dir, ChromeExtras* out) {
  std::string json;
  if (!base::ReadFileToString(dir.AppendASCII("Preferences"), &json)) {
    out->warnings.Append("Chrome Preferences was not found, so extensions were skipped");
    return;
  }
  std::optional<base::Value> parsed = base::JSONReader::Read(json, base::JSON_PARSE_RFC);
  if (!parsed || !parsed->is_dict()) {
    out->warnings.Append("Chrome Preferences could not be parsed");
    return;
  }
  const base::DictValue* settings =
      parsed->GetDict().FindDictByDottedPath("extensions.settings");
  if (!settings) {
    return;
  }
  int kept = 0;
  for (const auto [id, value] : *settings) {
    if (kept >= kMaxExtensions || !value.is_dict()) {
      continue;
    }
    const base::DictValue& info = value.GetDict();
    const std::optional<int> state = info.FindInt("state");
    const std::optional<int> location = info.FindInt("location");
    // ManifestLocation::kComponent is 5 and kExternalComponent is 10.
    if (state != 1 || location == 5 || location == 10) {
      continue;
    }
    base::FilePath version = NewestExtensionVersion(dir.AppendASCII("Extensions").AppendASCII(id));
    if (version.empty()) {
      out->warnings.Append("Extension " + id + " had no manifest to copy");
      continue;
    }
    ImportedExtension item;
    item.path = version;
    item.id = id;
    if (const base::DictValue* manifest = info.FindDict("manifest")) {
      if (const std::string* name = manifest->FindString("name")) {
        item.name = *name;
      }
    }
    out->extensions.push_back(std::move(item));
    ++kept;
  }
}

void ReadSession(const base::FilePath& dir, ChromeExtras* out) {
  const base::FilePath sessions = dir.AppendASCII("Sessions");
  if (!base::DirectoryExists(sessions)) {
    out->warnings.Append("Chrome Sessions directory was not found");
    return;
  }
  auto runner = base::ThreadPool::CreateSequencedTaskRunner({base::MayBlock()});
  auto backend = base::MakeRefCounted<sessions::CommandStorageBackend>(
      runner, sessions, sessions::CommandStorageManager::SessionType::kSessionRestore,
      /*encryptor=*/nullptr);
  sessions::CommandStorageBackend::ReadCommandsResult read =
      backend->ReadLastSessionCommands();
  if (read.commands.empty()) {
    out->warnings.Append(
        "Chrome open tabs could not be read. The session file may be encrypted or empty.");
    return;
  }
  std::vector<std::unique_ptr<sessions::SessionWindow>> windows;
  SessionID active = SessionID::InvalidValue();
  std::string platform_id;
  std::set<SessionID> discarded;
  sessions::RestoreSessionFromCommands(read.commands, &windows, &active, &platform_id,
                                       &discarded);
  std::map<std::string, std::string> titles;
  int groups = 0;
  for (const auto& window : windows) {
    if (!window || window->type != sessions::SessionWindow::TYPE_NORMAL) {
      continue;
    }
    for (const auto& group : window->tab_groups) {
      if (!group) {
        continue;
      }
      titles[group->id.ToString()] = base::UTF16ToUTF8(group->visual_data.title());
      ++groups;
    }
    for (const auto& tab : window->tabs) {
      if (!tab || tab->navigations.empty() || static_cast<int>(out->tabs.size()) >= kMaxTabs) {
        continue;
      }
      const sessions::SerializedNavigationEntry& entry =
          tab->navigations[tab->normalized_navigation_index()];
      GURL url = entry.virtual_url();
      if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS()) {
        continue;
      }
      ImportedTab imported;
      imported.url = url.spec();
      if (tab->group) {
        imported.group_id = tab->group->ToString();
        auto title = titles.find(imported.group_id);
        if (title != titles.end()) {
          imported.group_title = title->second;
        }
      }
      out->tabs.push_back(std::move(imported));
    }
  }
  out->tab_groups = groups;
}

}  // namespace

ChromeExtras ReadChromeExtras(const base::FilePath& profile_dir) {
  ChromeExtras extras;
  ReadExtensions(profile_dir, &extras);
  ReadSession(profile_dir, &extras);
  return extras;
}

void ApplyChromeExtras(Profile* profile, ChromeExtras extras, ImportResult* result) {
  for (base::Value& warning : extras.warnings) {
    if (warning.is_string()) {
      result->warnings.Append(warning.GetString());
    }
  }
  for (const ImportedExtension& extension : extras.extensions) {
    scoped_refptr<extensions::UnpackedInstaller> installer =
        extensions::UnpackedInstaller::Create(profile);
    installer->set_be_noisy_on_failure(false);
    installer->Load(extension.path);
    ++result->extensions;
  }
  BrowserWindowInterface* browser =
      ProfileBrowserCollection::GetForProfile(profile)->FindTabbedBrowser(true);
  if (!browser) {
    if (!extras.tabs.empty()) {
      result->warnings.Append("No browser window was open, so Chrome tabs were not restored");
    }
    return;
  }
  TabStripModel* tabs = browser->GetTabStripModel();
  std::map<std::string, std::vector<int>> groups;
  std::map<std::string, std::string> titles;
  for (const ImportedTab& tab : extras.tabs) {
    NavigateParams params(browser, GURL(tab.url), ui::PAGE_TRANSITION_AUTO_BOOKMARK);
    params.disposition = WindowOpenDisposition::kNewBackgroundTab;
    params.window_action = NavigateParams::WindowAction::kNoAction;
    Navigate(&params);
    ++result->tabs;
    if (tabs && !tab.group_id.empty()) {
      groups[tab.group_id].push_back(tabs->count() - 1);
      titles[tab.group_id] = tab.group_title;
    }
  }
  if (!tabs) {
    return;
  }
  for (const auto& [id, indices] : groups) {
    if (indices.empty()) {
      continue;
    }
    std::optional<tab_groups::TabGroupId> created = tabs->AddToNewGroup(indices);
    if (!created) {
      continue;
    }
    const std::u16string title = base::UTF8ToUTF16(titles[id]);
    tabs->ChangeTabGroupVisuals(
        *created, tab_groups::TabGroupVisualData(title, tab_groups::TabGroupColorId::kGrey));
    ++result->tab_groups;
  }
}

}  // namespace agent_browser
