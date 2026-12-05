// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_ONBOARDING_H_
#define CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_ONBOARDING_H_

namespace agent_browser {

// Copies the Agent Browser skill and /agent-browser command into the
// directories Claude Code, Codex, and Cursor read. Runs once, then writes
// ~/.agent-browser/skill-installed. Paths match cli/agent_browser/install_skill.py.
void InstallAgentSkillOnce();

}  // namespace agent_browser

#endif  // CHROME_BROWSER_AGENT_BROWSER_AGENT_BROWSER_ONBOARDING_H_
