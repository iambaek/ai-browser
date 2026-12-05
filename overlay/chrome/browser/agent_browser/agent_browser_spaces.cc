// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/agent_browser/agent_browser_spaces.h"
#include "base/functional/callback_helpers.h"

#include <utility>

#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/strings/string_number_conversions.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "content/public/browser/storage_partition.h"
#include "net/cookies/cookie_options.h"
#include "services/network/public/mojom/cookie_manager.mojom.h"

namespace agent_browser {

AgentSpaces::AgentSpaces() = default;

AgentSpaces::~AgentSpaces() = default;

std::string AgentSpaces::NextId() {
  return "s" + base::NumberToString(next_id_++);
}

AgentSpace* AgentSpaces::Find(const std::string& id) {
  auto found = spaces_.find(id);
  if (found == spaces_.end()) {
    return nullptr;
  }
  return found->second.get();
}

AgentSpace* AgentSpaces::Select(const std::string& id) {
  if (id.empty() && !spaces_.empty()) {
    return spaces_.begin()->second.get();
  }
  return Find(id);
}

base::DictValue AgentSpaces::List() const {
  base::ListValue items;
  for (const auto& entry : spaces_) {
    items.Append(entry.second->Status());
  }
  base::DictValue dict;
  dict.Set("ok", true);
  dict.Set("spaces", std::move(items));
  return dict;
}

void AgentSpaces::SeedCookies(Profile* from, Profile* to) {
  if (!from || !to) {
    return;
  }
  auto* source = from->GetDefaultStoragePartition();
  auto* dest_partition = to->GetDefaultStoragePartition();
  if (!source || !dest_partition) {
    return;
  }
  network::mojom::CookieManager* cookies =
      source->GetCookieManagerForBrowserProcess();
  network::mojom::CookieManager* dest =
      dest_partition->GetCookieManagerForBrowserProcess();
  if (!cookies || !dest) {
    return;
  }
  cookies->GetAllCookies(base::BindOnce(
      [](network::mojom::CookieManager* dest_cookies, const net::CookieList& list) {
        if (!dest_cookies) {
          return;
        }
        for (const net::CanonicalCookie& cookie : list) {
          std::string host = cookie.Domain();
          if (!host.empty() && host.front() == '.') {
            host.erase(0, 1);
          }
          GURL source_url(cookie.SecureAttribute() ? "https://" + host : "http://" + host);
          dest_cookies->SetCanonicalCookie(
              cookie, source_url, net::CookieOptions::MakeAllInclusive(),
              base::DoNothing());
        }
      },
      dest));
}

void AgentSpaces::Create(Profile* primary, const GURL& url, SpaceCallback callback) {
  if (!primary) {
    std::move(callback).Run(base::unexpected("No browser profile"));
    return;
  }
  primary_ = primary;
  ProfileManager* manager = g_browser_process->profile_manager();
  if (!manager) {
    std::move(callback).Run(base::unexpected("Profile manager is not ready"));
    return;
  }
  const std::string id = NextId();
  base::FilePath path = primary->GetPath().DirName().AppendASCII("Agent Space").AppendASCII(id);
  manager->CreateProfileAsync(
      path,
      base::BindOnce(
          [](base::WeakPtr<AgentSpaces> self, Profile* primary_profile,
             std::string space_id, base::FilePath profile_path, GURL target,
             SpaceCallback done, Profile* created) {
            if (!self) {
              return;
            }
            if (!created) {
              std::move(done).Run(base::unexpected("Could not create a Space profile"));
              return;
            }
            self->SeedCookies(primary_profile, created);
            auto space = std::make_unique<AgentSpace>();
            AgentSpace* raw = space.get();
            raw->SetId(space_id);
            raw->SetProfilePath(profile_path);
            self->spaces_.emplace(space_id, std::move(space));
            raw->Open(created, target,
                      base::BindOnce(
                          [](std::string space_id, SpaceCallback done,
                             base::expected<base::DictValue, std::string> opened) {
                            if (!opened.has_value()) {
                              std::move(done).Run(base::unexpected(opened.error()));
                              return;
                            }
                            opened->Set("id", space_id);
                            opened->Set("loginSeed", "started");
                            std::move(done).Run(std::move(opened));
                          },
                          space_id, std::move(done)));
          },
          weak_factory_.GetWeakPtr(), primary, id, path, url, std::move(callback)));
}

void AgentSpaces::Close(const std::string& id, SpaceCallback callback) {
  AgentSpace* space = Find(id);
  if (!space) {
    std::move(callback).Run(base::unexpected("No Space with id " + id));
    return;
  }
  space->Close();
  spaces_.erase(id);
  base::DictValue dict;
  dict.Set("ok", true);
  dict.Set("closed", id);
  std::move(callback).Run(std::move(dict));
}

void AgentSpaces::Focus(const std::string& id, SpaceCallback callback) {
  AgentSpace* space = id.empty() && !spaces_.empty() ? spaces_.begin()->second.get()
                                                     : Find(id);
  if (!space) {
    std::move(callback).Run(base::unexpected("Agent Space is not open"));
    return;
  }
  space->Focus(std::move(callback));
}

void AgentSpaces::Snapshot(const std::string& id, SpaceCallback callback) {
  AgentSpace* space = id.empty() && !spaces_.empty() ? spaces_.begin()->second.get() : Find(id);
  if (!space) {
    std::move(callback).Run(base::unexpected("Agent Space is not open"));
    return;
  }
  space->CaptureSnapshot(std::move(callback));
}

void AgentSpaces::RunBatch(const std::string& id,
                           base::ListValue actions,
                           SpaceCallback callback) {
  AgentSpace* space = id.empty() && !spaces_.empty() ? spaces_.begin()->second.get() : Find(id);
  if (!space) {
    std::move(callback).Run(base::unexpected("Agent Space is not open"));
    return;
  }
  space->RunBatch(std::move(actions), std::move(callback));
}

}  // namespace agent_browser
