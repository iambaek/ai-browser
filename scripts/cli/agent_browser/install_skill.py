"""Install the Agent Browser skill where local coding agents look for it."""

from __future__ import annotations

import os
import shutil
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[2]
SKILL_DIR = REPO_ROOT / "skills" / "agent-browser"
COMMAND_FILE = REPO_ROOT / "commands" / "agent-browser.md"

# Home-relative destinations. The browser first-run path uses the same list.
DESTINATIONS = (
    ("cursor", ".cursor/skills/agent-browser", ".cursor/commands/agent-browser.md"),
    ("claude", ".claude/skills/agent-browser", ".claude/commands/agent-browser.md"),
    ("codex", ".codex/skills/agent-browser", ".codex/prompts/agent-browser.md"),
)


def install(home: Path | None = None) -> list[dict]:
    root = Path(home) if home is not None else Path.home()
    if not (SKILL_DIR / "SKILL.md").is_file():
        raise FileNotFoundError(f"Missing skill: {SKILL_DIR / 'SKILL.md'}")
    if not COMMAND_FILE.is_file():
        raise FileNotFoundError(f"Missing command: {COMMAND_FILE}")
    written = []
    for name, skill_rel, command_rel in DESTINATIONS:
        skill_dest = root / skill_rel
        command_dest = root / command_rel
        skill_dest.parent.mkdir(parents=True, exist_ok=True)
        command_dest.parent.mkdir(parents=True, exist_ok=True)
        if skill_dest.exists():
            shutil.rmtree(skill_dest)
        shutil.copytree(SKILL_DIR, skill_dest)
        shutil.copyfile(COMMAND_FILE, command_dest)
        os.chmod(skill_dest, 0o700)
        written.append(
            {
                "agent": name,
                "skill": str(skill_dest),
                "command": str(command_dest),
            }
        )
    marker_dir = root / ".agent-browser"
    marker_dir.mkdir(mode=0o700, exist_ok=True)
    try:
        os.chmod(marker_dir, 0o700)
    except OSError:
        pass
    (marker_dir / "skill-installed").write_text("0.2.0\n", encoding="utf-8")
    return written
