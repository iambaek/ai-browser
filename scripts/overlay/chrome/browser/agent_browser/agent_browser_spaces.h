// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_SPACES_H_
#define CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_SPACES_H_

#include <map>
#include <memory>
#include <string>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/weak_ptr.h"
#include "base/types/expected.h"
#include "base/values.h"
#include "chrome/browser/agent_browser/agent_browser_space.h"
#include "url/gurl.h"

class Profile;

namespace agent_browser {

// Unlimited Agent Spaces. Each one has its own profile directory under
// "<user data>/Agent Space/<id>" and a background window. Cookies are copied
// from the user's profile when the Space is created so the agent starts
// signed in, then the jars diverge.
class AgentSpaces {
 public:
  AgentSpaces();
  AgentSpaces(const AgentSpaces&) = delete;
  AgentSpaces& operator=(const AgentSpaces&) = delete;
  ~AgentSpaces();

  void Create(Profile* primary, const GURL& url, SpaceCallback callback);
  void Close(const std::string& id, SpaceCallback callback);
  void Focus(const std::string& id, SpaceCallback callback);
  void Snapshot(const std::string& id, SpaceCallback callback);
  void RunBatch(const std::string& id,
                base::Value::List actions,
                SpaceCallback callback);
  base::Value::Dict List() const;
  AgentSpace* Find(const std::string& id);
  AgentSpace* Select(const std::string& id);

 private:
  void SeedCookies(Profile* from, Profile* to);
  std::string NextId();

  raw_ptr<Profile> primary_ = nullptr;
  int next_id_ = 1;
  std::map<std::string, std::unique_ptr<AgentSpace>> spaces_;
  base::WeakPtrFactory<AgentSpaces> weak_factory_{this};
};

}  // namespace agent_browser

#endif  // CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_SPACES_H_
