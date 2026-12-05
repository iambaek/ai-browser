import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "cli"))

from agent_browser.install_skill import DESTINATIONS, install


class InstallSkillTests(unittest.TestCase):
    def test_installs_cursor_claude_and_codex(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp)
            written = install(home)
            self.assertEqual([item["agent"] for item in written], ["cursor", "claude", "codex"])
            for _name, skill_rel, command_rel in DESTINATIONS:
                skill = home / skill_rel / "SKILL.md"
                command = home / command_rel
                self.assertTrue(skill.is_file(), skill)
                self.assertIn("agent-browser", skill.read_text(encoding="utf-8"))
                self.assertTrue(command.is_file(), command)
                self.assertIn("/agent-browser", command.read_text(encoding="utf-8"))
            marker = home / ".agent-browser" / "skill-installed"
            self.assertEqual(marker.read_text(encoding="utf-8").strip(), "0.2.0")


if __name__ == "__main__":
    unittest.main()
