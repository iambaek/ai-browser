// Copyright 2026 The Agent Browser Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "chrome/browser/agent_browser/agent_browser_onboarding.h"

#include <string>
#include <vector>

#include <cstdlib>

#include "base/compiler_specific.h"
#include "base/containers/span.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/logging.h"
#include "base/path_service.h"
#include "base/strings/string_util.h"
#include "chrome/browser/agent_browser/agent_browser_constants.h"

namespace agent_browser {
namespace {

struct Destination {
  const char* skill_parts[4];
  int skill_count;
  const char* command_parts[4];
  int command_count;
};

// Keep this table aligned with DESTINATIONS in install_skill.py.
constexpr Destination kDestinations[] = {
    {{".cursor", "skills", "agent-browser", nullptr},
     3,
     {".cursor", "commands", "agent-browser.md", nullptr},
     3},
    {{".claude", "skills", "agent-browser", nullptr},
     3,
     {".claude", "commands", "agent-browser.md", nullptr},
     3},
    {{".codex", "skills", "agent-browser", nullptr},
     3,
     {".codex", "prompts", "agent-browser.md", nullptr},
     3},
};

base::FilePath Join(const base::FilePath& root, const char* const* parts, int count) {
  base::FilePath path = root;
  const base::span<const char* const> part_span =
      UNSAFE_BUFFERS(base::span(parts, static_cast<size_t>(count)));
  for (const char* part : part_span) {
    path = path.AppendASCII(part);
  }
  return path;
}

base::FilePath SkillSource() {
  base::FilePath exe;
  if (base::PathService::Get(base::DIR_EXE, &exe)) {
    base::FilePath packaged = exe.DirName()
                                  .DirName()
                                  .AppendASCII("Resources")
                                  .AppendASCII("agent-browser")
                                  .AppendASCII("skill")
                                  .AppendASCII("SKILL.md");
    if (base::PathExists(packaged)) {
      return packaged;
    }
  }
  const char* env = getenv("AGENT_BROWSER_ROOT");
  if (env && *env) {
    base::FilePath from_env =
        base::FilePath(env).AppendASCII("skills").AppendASCII("agent-browser").AppendASCII("SKILL.md");
    if (base::PathExists(from_env)) {
      return from_env;
    }
  }
  return base::FilePath();
}

base::FilePath CommandSource(const base::FilePath& skill) {
  if (skill.empty()) {
    return base::FilePath();
  }
  // skills/agent-browser/SKILL.md -> commands/agent-browser.md when the
  // source is a checkout. The packaged app stores the command beside the skill.
  base::FilePath packaged = skill.DirName().AppendASCII("agent-browser.md");
  if (base::PathExists(packaged)) {
    return packaged;
  }
  base::FilePath checkout =
      skill.DirName().DirName().DirName().AppendASCII("commands").AppendASCII("agent-browser.md");
  if (base::PathExists(checkout)) {
    return checkout;
  }
  return base::FilePath();
}

}  // namespace

void InstallAgentSkillOnce() {
  base::FilePath home;
  if (!base::PathService::Get(base::DIR_HOME, &home)) {
    return;
  }
  base::FilePath state = home.AppendASCII(kStateDirName);
  base::FilePath marker = state.AppendASCII("skill-installed");
  if (base::PathExists(marker)) {
    return;
  }
  base::FilePath skill = SkillSource();
  base::FilePath command = CommandSource(skill);
  if (skill.empty() || command.empty()) {
    LOG(WARNING) << "Agent Browser skill files were not next to the app. "
                 << "Run cli/agent-browser install-skill from the checkout.";
    return;
  }
  std::string skill_bytes;
  std::string command_bytes;
  if (!base::ReadFileToString(skill, &skill_bytes) ||
      !base::ReadFileToString(command, &command_bytes)) {
    return;
  }
  base::CreateDirectory(state);
  base::SetPosixFilePermissions(state, 0700);
  for (const Destination& dest : kDestinations) {
    base::FilePath skill_dir = Join(home, dest.skill_parts, dest.skill_count);
    base::FilePath command_path = Join(home, dest.command_parts, dest.command_count);
    base::CreateDirectory(skill_dir);
    base::WriteFile(skill_dir.AppendASCII("SKILL.md"), skill_bytes);
    base::CreateDirectory(command_path.DirName());
    base::WriteFile(command_path, command_bytes);
  }
  base::WriteFile(marker, std::string(kForkVersion) + "\n");
  LOG(INFO) << "Installed the Agent Browser skill for Cursor, Claude Code, and Codex";
}

}  // namespace agent_browser
