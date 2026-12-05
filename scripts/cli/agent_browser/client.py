"""HTTP client for the localhost control channel."""

from __future__ import annotations

import json
import os
import urllib.error
import urllib.request
from pathlib import Path


class ClientError(RuntimeError):
    def __init__(self, message: str, status: int | None = None, exit_code: int = 1):
        super().__init__(message)
        self.status = status
        self.exit_code = exit_code


def state_dir() -> Path:
    override = os.environ.get("AGENT_BROWSER_STATE_DIR")
    if override:
        return Path(override).expanduser()
    return Path.home() / ".agent-browser"


def read_token(path: Path | None = None) -> str:
    token_path = path or (state_dir() / "token")
    if not token_path.is_file():
        raise ClientError(
            f"Token file not found: {token_path}. Launch Agent Browser first.",
            exit_code=2,
        )
    mode = token_path.stat().st_mode & 0o777
    if mode & 0o077:
        raise ClientError(
            f"Token file {token_path} is group or world accessible ({oct(mode)}). "
            "Expected mode 0600.",
            exit_code=3,
        )
    token = token_path.read_text(encoding="utf-8").strip()
    if not token:
        raise ClientError(f"Token file {token_path} is empty.", exit_code=3)
    return token


def read_port(path: Path | None = None) -> int:
    port_path = path or (state_dir() / "port")
    if not port_path.is_file():
        raise ClientError(
            f"Port file not found: {port_path}. Launch Agent Browser first.",
            exit_code=2,
        )
    raw = port_path.read_text(encoding="utf-8").strip()
    if not raw.isdigit():
        raise ClientError(f"Port file {port_path} does not contain a port.", exit_code=2)
    port = int(raw)
    if port <= 0 or port > 65535:
        raise ClientError(f"Port {port} is out of range.", exit_code=2)
    return port


def assert_loopback(host: str) -> str:
    if host not in {"127.0.0.1", "localhost", "::1"}:
        raise ClientError(
            f"Refusing to send the control token to {host}. The channel is localhost-only.",
            exit_code=3,
        )
    return host


class ControlClient:
    def __init__(self, host: str, port: int, token: str):
        self.host = assert_loopback(host)
        self.port = port
        self.token = token

    def request(self, method: str, path: str, payload: dict | None = None) -> dict:
        netloc = f"[{self.host}]" if ":" in self.host else self.host
        url = f"http://{netloc}:{self.port}{path}"
        data = None
        headers = {"Authorization": f"Bearer {self.token}"}
        if payload is not None:
            data = json.dumps(payload).encode("utf-8")
            headers["Content-Type"] = "application/json"
        req = urllib.request.Request(url, data=data, headers=headers, method=method)
        try:
            with urllib.request.urlopen(req, timeout=60) as response:
                body = response.read().decode("utf-8")
                status = response.status
        except urllib.error.HTTPError as exc:
            body = exc.read().decode("utf-8", errors="replace")
            status = exc.code
        except urllib.error.URLError as exc:
            raise ClientError(
                f"Agent Browser is not reachable at {url}: {exc.reason}",
                exit_code=2,
            ) from exc
        try:
            parsed = json.loads(body) if body else {}
        except json.JSONDecodeError as exc:
            raise ClientError(f"Control channel returned non-JSON (HTTP {status}).", status) from exc
        if status == 401:
            raise ClientError("Control channel rejected the token.", status, exit_code=3)
        if status >= 400:
            message = parsed.get("error") if isinstance(parsed, dict) else body
            raise ClientError(f"{message or 'request failed'} (HTTP {status})", status)
        if not isinstance(parsed, dict):
            raise ClientError("Control channel returned a non-object JSON response.", status)
        return parsed

    def status(self) -> dict:
        return self.request("GET", "/v1/status")

    def space_open(self, url: str | None = None) -> dict:
        payload = {"url": url} if url else {}
        return self.request("POST", "/v1/space/open", payload)

    def space_focus(self, space: str | None = None) -> dict:
        payload = {"space": space} if space else {}
        return self.request("POST", "/v1/space/focus", payload)

    def navigate(self, url: str) -> dict:
        return self.request("POST", "/v1/navigate", {"url": url})

    def evaluate(self, expression: str) -> dict:
        return self.request("POST", "/v1/eval", {"expression": expression})

    def import_chrome(self, profile: str | None = None) -> dict:
        payload = {"profile": profile} if profile else {}
        return self.request("POST", "/v1/import/chrome", payload)

    def spaces(self) -> dict:
        return self.request("GET", "/v1/spaces")

    def space_create(self, url: str | None = None) -> dict:
        payload = {"url": url} if url else {}
        return self.request("POST", "/v1/spaces", payload)

    def space_close(self, space_id: str) -> dict:
        return self.request("POST", "/v1/spaces/close", {"id": space_id})

    def snapshot(self, space: str | None = None) -> dict:
        payload = {"space": space} if space else {}
        return self.request("POST", "/v1/snapshot", payload)

    def batch(self, payload: dict) -> dict:
        return self.request("POST", "/v1/batch", payload)
