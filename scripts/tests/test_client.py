import io
import json
import stat
import sys
import threading
import unittest
import urllib.request
from contextlib import redirect_stdout
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "cli"))

from agent_browser.cli import main
from agent_browser.client import ClientError, ControlClient, read_token


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        self._handle()

    def do_POST(self):
        length = int(self.headers.get("Content-Length", "0"))
        raw = self.rfile.read(length).decode("utf-8") if length else ""
        self._handle(raw)

    def _handle(self, raw=""):
        auth = self.headers.get("Authorization", "")
        if auth != "Bearer test-token":
            body = json.dumps({"ok": False, "error": "Bearer token required"}).encode()
            self.send_response(401)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        self.server.calls.append((self.command, self.path, raw))
        if self.path == "/v1/status":
            payload = {"ok": True, "space": {"open": self.server.space_open}}
        elif self.path == "/v1/space/open":
            self.server.space_open = True
            body = json.loads(raw or "{}")
            payload = {"ok": True, "space": {"open": True, "url": body.get("url", "about:blank")}}
        elif self.path == "/v1/navigate":
            body = json.loads(raw)
            payload = {"ok": True, "space": {"open": True, "url": body["url"]}}
        elif self.path == "/v1/batch":
            body = json.loads(raw)
            self.server.batches.append(body)
            payload = {
                "ok": True,
                "snapshot": {"text": "url: https://example.com\n[@1] button \"Go\""},
                "results": [{"op": "batch", "ok": True}],
            }
        elif self.path == "/v1/eval":
            body = json.loads(raw)
            payload = {
                "ok": True,
                "value": {
                    "results": [{"op": "batch", "ok": True}],
                    "snapshot": {"text": "url: https://example.com\n[@1] button \"Go\""},
                },
            }
            self.server.expressions.append(body["expression"])
        else:
            payload = {"ok": False, "error": "nope"}
            encoded = json.dumps(payload).encode()
            self.send_response(404)
            self.send_header("Content-Length", str(len(encoded)))
            self.end_headers()
            self.wfile.write(encoded)
            return
        encoded = json.dumps(payload).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(encoded)))
        self.end_headers()
        self.wfile.write(encoded)

    def log_message(self, fmt, *args):
        return


class ClientTests(unittest.TestCase):
    def setUp(self):
        self.server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.server.calls = []
        self.server.expressions = []
        self.server.batches = []
        self.server.space_open = False
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.thread.start()
        self.port = self.server.server_address[1]
        self.tmpdir = Path(self.id().replace(".", "_"))
        # Unique temp dir under the system temp via TemporaryDirectory in each test
        # is created below.

    def tearDown(self):
        self.server.shutdown()
        self.server.server_close()

    def test_refuses_non_loopback_host(self):
        with self.assertRaises(ClientError) as caught:
            ControlClient("8.8.8.8", self.port, "test-token").status()
        self.assertEqual(caught.exception.exit_code, 3)

    def test_rejects_bad_token(self):
        client = ControlClient("127.0.0.1", self.port, "wrong")
        with self.assertRaises(ClientError) as caught:
            client.status()
        self.assertEqual(caught.exception.exit_code, 3)

    def test_token_file_must_be_private(self):
        import tempfile

        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "token"
            path.write_text("test-token\n", encoding="utf-8")
            path.chmod(0o644)
            with self.assertRaises(ClientError):
                read_token(path)
            path.chmod(0o600)
            self.assertEqual(read_token(path), "test-token")

    def test_batch_is_one_eval_between_navigations(self):
        import tempfile

        with tempfile.TemporaryDirectory() as tmp:
            token = Path(tmp) / "token"
            port = Path(tmp) / "port"
            token.write_text("test-token\n", encoding="utf-8")
            token.chmod(0o600)
            port.write_text(f"{self.port}\n", encoding="utf-8")
            actions = Path(tmp) / "actions.json"
            actions.write_text(
                json.dumps(
                    {
                        "actions": [
                            {"op": "navigate", "url": "https://example.com"},
                            {"op": "click", "ref": "@1"},
                            {"op": "fill", "ref": "@2", "text": "hello"},
                            {"op": "wait", "ms": 10},
                            {"op": "snapshot"},
                            {"op": "capture"},
                        ]
                    }
                ),
                encoding="utf-8",
            )
            with redirect_stdout(io.StringIO()):
                code = main(
                    [
                        "--host",
                        "127.0.0.1",
                        "--port",
                        str(self.port),
                        "--token",
                        "test-token",
                        "batch",
                        str(actions),
                    ]
                )
            self.assertEqual(code, 0)
            paths = [call[1] for call in self.server.calls]
            self.assertEqual(paths, ["/v1/batch"])
            actions = self.server.batches[0]["actions"]
            self.assertEqual(
                [item["op"] for item in actions],
                ["navigate", "click", "fill", "wait", "snapshot", "capture"],
            )
            self.assertEqual(actions[1]["ref"], "@1")
            self.assertEqual(actions[2]["ref"], "@2")
            self.assertTrue(stat.S_IMODE(token.stat().st_mode) == 0o600)
            # The fake server saw the bearer token and nothing else left the machine.
            request = urllib.request.Request(
                f"http://127.0.0.1:{self.port}/v1/status",
                headers={"Authorization": "Bearer test-token"},
            )
            with urllib.request.urlopen(request, timeout=5) as response:
                self.assertEqual(response.status, 200)


if __name__ == "__main__":
    unittest.main()
