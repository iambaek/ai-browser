// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_SERVICE_H_
#define CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_SERVICE_H_

#include <memory>
#include <string>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/threading/thread.h"
#include "chrome/browser/agent_browser/agent_browser_spaces.h"

class Profile;

namespace agent_browser {

// Localhost-only control service. Every request needs the bearer token
// written to ~/.agent-browser/token (mode 0600). The TCP socket binds
// 127.0.0.1. Requests with an Origin header are rejected so a web page
// cannot drive the browser. Page automation is limited to the Agent Space
// window. Spaces are separate profiles. Page actions use engine refs (@N)
// and in-page JavaScript, not OS input.
class AgentBrowserService {
 public:
  using ReplyCallback = base::OnceCallback<void(int http_status, std::string json)>;

  AgentBrowserService();
  AgentBrowserService(const AgentBrowserService&) = delete;
  AgentBrowserService& operator=(const AgentBrowserService&) = delete;
  ~AgentBrowserService();

  void Start(Profile* profile);
  void Shutdown();

  void HandleRequest(std::string method,
                     std::string path,
                     std::string body,
                     ReplyCallback reply);

 private:
  class ControlServer;

  void MaybePromptImport();
  void OnPromptResult(bool accepted);

  raw_ptr<Profile> profile_ = nullptr;
  AgentSpaces spaces_;
  std::string token_;
  int port_ = 0;
  bool shutdown_ = false;
  scoped_refptr<ControlServer> server_;
  std::unique_ptr<base::Thread> io_thread_;

  base::WeakPtrFactory<AgentBrowserService> weak_factory_{this};
};

}  // namespace agent_browser

#endif  // CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_SERVICE_H_
