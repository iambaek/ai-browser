"""Command line for Agent Browser."""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

from agent_browser.client import ClientError, ControlClient, read_port, read_token
from agent_browser.install_skill import install as install_skill
from agent_browser.planner import PlanError, build_expression, validate_batch

REPO_ROOT = Path(__file__).resolve().parents[2]
RUNTIME_PATH = REPO_ROOT / "protocol" / "page_runtime.js"


def runtime_source() -> str:
    if not RUNTIME_PATH.is_file():
        raise ClientError(f"Page runtime is missing: {RUNTIME_PATH}")
    return RUNTIME_PATH.read_text(encoding="utf-8")


def make_client(args: argparse.Namespace) -> ControlClient:
    host = args.host
    port = args.port if args.port is not None else read_port(args.port_file)
    token = args.token if args.token is not None else read_token(args.token_file)
    return ControlClient(host, port, token)


def snapshot_text(payload: dict) -> str | None:
    snapshot = payload.get("snapshot")
    if isinstance(snapshot, dict) and isinstance(snapshot.get("text"), str):
        return snapshot["text"]
    value = payload.get("value")
    if isinstance(value, dict):
        nested = value.get("snapshot")
        if isinstance(nested, dict) and isinstance(nested.get("text"), str):
            return nested["text"]
    return None


def print_result(payload: dict, as_text: bool) -> None:
    if as_text:
        text = snapshot_text(payload)
        if text is not None:
            print(text)
            return
    print(json.dumps(payload, ensure_ascii=False, indent=2))


def ensure_space(client: ControlClient, url: str | None = None) -> dict:
    status = client.status()
    space = status.get("space") or {}
    if not space.get("open"):
        return client.space_open(url or "about:blank")
    return status


def run_batch(
    client: ControlClient,
    actions: list[dict],
    limits: dict | None,
    space: str | None,
) -> dict:
    # One HTTP call. The browser sequences snapshot, fill, click, wait,
    # navigate, and capture, including @N refs from the engine snapshot.
    validate_batch(actions)
    payload: dict = {"actions": actions, "limits": limits or {}}
    if space:
        payload["space"] = space
    return client.batch(payload)


def chrome_profiles() -> list[dict]:
    local_state = (
        Path.home() / "Library" / "Application Support" / "Google" / "Chrome" / "Local State"
    )
    if not local_state.is_file():
        return []
    data = json.loads(local_state.read_text(encoding="utf-8"))
    info = ((data.get("profile") or {}).get("info_cache")) or {}
    last = (data.get("profile") or {}).get("last_used")
    profiles = []
    for name, meta in info.items():
        profiles.append(
            {
                "directory": name,
                "name": (meta or {}).get("name") or name,
                "last_used": name == last,
            }
        )
    return profiles


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="agent-browser",
        description="Drive the local Agent Browser. The token never leaves localhost.",
    )
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int)
    parser.add_argument("--token")
    parser.add_argument("--token-file", type=Path)
    parser.add_argument("--port-file", type=Path)
    parser.add_argument("--space", help="Space id, such as s1")
    parser.add_argument(
        "--text",
        action="store_true",
        help="Print the compact page snapshot instead of JSON.",
    )
    sub = parser.add_subparsers(dest="command", required=True)

    sub.add_parser("status")
    space = sub.add_parser("space")
    space_sub = space.add_subparsers(dest="space_command", required=True)
    open_parser = space_sub.add_parser("open")
    open_parser.add_argument("--url", default="about:blank")
    space_sub.add_parser("list")
    close_parser = space_sub.add_parser("close")
    close_parser.add_argument("id")
    space_sub.add_parser("focus")

    nav = sub.add_parser("nav")
    nav.add_argument("url")
    snap = sub.add_parser("snapshot")
    snap.add_argument("--max-chars", type=int, default=8000)
    evaluate = sub.add_parser("eval")
    evaluate.add_argument("expression")

    batch = sub.add_parser("batch")
    batch.add_argument("file", nargs="?", type=Path)
    batch.add_argument("--inline")
    batch.add_argument("--max-chars", type=int, default=8000)

    importer = sub.add_parser("import-chrome")
    importer.add_argument("--profile", help="Chrome profile directory, such as Default")
    importer.add_argument("--list", action="store_true", help="List local Chrome profiles and exit")
    install = sub.add_parser("install-skill")
    install.add_argument("--home", type=Path, help="Home directory to install into")
    return parser


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    try:
        if args.command == "install-skill":
            written = install_skill(args.home)
            print(json.dumps({"ok": True, "installed": written}, ensure_ascii=False, indent=2))
            return 0
        if args.command == "import-chrome" and args.list:
            print(json.dumps({"profiles": chrome_profiles()}, ensure_ascii=False, indent=2))
            return 0
        client = make_client(args)
        if args.command == "status":
            payload = client.status()
        elif args.command == "space" and args.space_command == "open":
            payload = client.space_create(args.url)
        elif args.command == "space" and args.space_command == "list":
            payload = client.spaces()
        elif args.command == "space" and args.space_command == "close":
            payload = client.space_close(args.id)
        elif args.command == "space" and args.space_command == "focus":
            payload = client.space_focus(args.space)
        elif args.command == "nav":
            ensure_space(client, args.url)
            payload = client.navigate(args.url)
        elif args.command == "snapshot":
            payload = client.snapshot(args.space)
        elif args.command == "eval":
            ensure_space(client)
            payload = client.evaluate(args.expression)
        elif args.command == "batch":
            if args.inline:
                raw = json.loads(args.inline)
            elif args.file:
                raw = json.loads(args.file.read_text(encoding="utf-8"))
            else:
                raw = json.load(sys.stdin)
            actions = raw["actions"] if isinstance(raw, dict) else raw
            limits = {"maxChars": args.max_chars}
            payload = run_batch(client, actions, limits, args.space)
        elif args.command == "import-chrome":
            payload = client.import_chrome(args.profile)
        else:
            parser.error(f"unknown command {args.command}")
            return 2
    except (ClientError, PlanError, OSError, json.JSONDecodeError, KeyError) as exc:
        code = exc.exit_code if isinstance(exc, ClientError) else 1
        print(str(exc), file=sys.stderr)
        return code
    print_result(payload, args.text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
