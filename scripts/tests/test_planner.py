import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "cli"))

from agent_browser.planner import PlanError, build_expression, group_actions


class GroupTests(unittest.TestCase):
    def test_groups_page_actions_around_navigation(self):
        groups = group_actions(
            [
                {"op": "navigate", "url": "https://example.com"},
                {"op": "click", "ref": "e1"},
                {"op": "type", "ref": "e2", "text": "hi"},
                {"op": "press", "key": "Enter"},
                {"op": "navigate", "url": "https://example.com/next"},
                {"op": "click", "ref": "e3"},
            ]
        )
        self.assertEqual(
            [group["kind"] for group in groups],
            ["navigate", "page", "navigate", "page"],
        )
        self.assertEqual(len(groups[1]["actions"]), 3)
        self.assertEqual(groups[1]["actions"][0]["ref"], "e1")
        self.assertEqual(groups[3]["actions"][0]["ref"], "e3")

    def test_rejects_unknown_op(self):
        with self.assertRaises(PlanError):
            group_actions([{"op": "screenshot"}])

    def test_expression_contains_one_call_and_every_action(self):
        runtime = Path(__file__).resolve().parents[1].joinpath(
            "protocol", "page_runtime.js"
        ).read_text(encoding="utf-8")
        actions = [
            {"op": "click", "ref": "e1"},
            {"op": "type", "ref": "e2", "text": "hello"},
            {"op": "press", "key": "Enter"},
        ]
        expression = build_expression(runtime, actions, {"maxChars": 1000})
        self.assertEqual(expression.count("createAgentBrowserRuntime().run"), 1)
        self.assertIn('"op": "click"', expression)
        self.assertIn('"op": "type"', expression)
        self.assertIn('"op": "press"', expression)
        self.assertIn("hello", expression)
        # The runtime is source text, not a second tool call.
        self.assertTrue(expression.startswith("(async () => {"))
        json.loads(json.dumps(actions))


if __name__ == "__main__":
    unittest.main()
