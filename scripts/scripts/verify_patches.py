#!/usr/bin/env python3
"""Download the pinned Chromium files we patch and dry-run the series."""

from __future__ import annotations

import base64
import os
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PIN = {}
for line in (ROOT / "chromium_version.txt").read_text(encoding="utf-8").splitlines():
    if line.startswith("#") or "=" not in line:
        continue
    key, value = line.split("=", 1)
    PIN[key] = value

COMMIT = PIN["commit"]
BASE = f"https://chromium.googlesource.com/chromium/src/+/{COMMIT}"

FILES = [
    "chrome/app/theme/chromium/BRANDING",
    "chrome/app/chromium_strings.grd",
    "chrome/app/app-Info.plist",
    "chrome/browser/chrome_browser_main.cc",
    "chrome/browser/BUILD.gn",
]


def download(path: str) -> bytes:
    url = f"{BASE}/{path}?format=TEXT"
    last_error: Exception | None = None
    for attempt in range(4):
        try:
            raw = urllib.request.urlopen(url, timeout=120).read()
            if raw.lstrip().startswith(b")]}"):
                raw = raw.split(b"\n", 1)[-1]
            raw = b"".join(raw.split())
            decoded = base64.b64decode(raw, validate=True)
            head = decoded[:200].lower()
            if len(decoded) < 100 or b"service unavailable" in head or b"<html" in head:
                raise ValueError(f"unexpected payload for {path} ({len(decoded)} bytes)")
            return decoded
        except (urllib.error.URLError, TimeoutError, ValueError) as exc:
            last_error = exc
            time.sleep(2 * (attempt + 1))
    raise RuntimeError(f"could not fetch {path}: {last_error}")


# GN target defaults often seed configs/deps via set_defaults. These names
# are usually empty until assigned, so `+=` before `=` fails at gn gen the
# same way frameworks did on macOS for our patch.
_GN_APPEND_NEEDS_ASSIGNMENT = frozenset(
    {
        "frameworks",
        "weak_frameworks",
        "libs",
        "lib_dirs",
        "ldflags",
        "asmflags",
        "cflags",
        "cflags_c",
        "cflags_cc",
        "cflags_objc",
        "cflags_objcc",
        "defines",
        "include_dirs",
        "inputs",
        "outputs",
        "bundle_data",
        "bundle_deps",
        "public",
        "data",
        "data_deps",
        "all_dependent_configs",
        "public_configs",
        "public_deps",
    }
)


def check_gn_append_scopes(build_gn: str) -> list[str]:
    """Catch `foo +=` used before `foo =` for names without GN defaults.

    gn gen rejects that for identifiers such as frameworks. configs is left
    out because Chromium relies on set_defaults("source_set") for it. This
    does not run gn; it only checks scopes in the patched BUILD.gn.
    """
    errors: list[str] = []
    lines = build_gn.splitlines()
    assigned: list[set[str]] = [set()]
    depth = 0
    for number, raw in enumerate(lines, 1):
        code = raw.split("#", 1)[0]
        stripped = code.strip()
        open_braces = code.count("{")
        close_braces = code.count("}")

        for _ in range(close_braces):
            if depth == 0:
                errors.append(f"line {number}: unmatched closing brace")
                return errors
            assigned.pop()
            depth -= 1

        if "+=" in stripped:
            name = stripped.split("+=", 1)[0].strip()
            if name in _GN_APPEND_NEEDS_ASSIGNMENT:
                seen = set()
                for scope in assigned:
                    seen |= scope
                if name not in seen:
                    errors.append(
                        f"line {number}: `{name} +=` before `{name} =` in this scope: "
                        f"{stripped}"
                    )

        if "=" in stripped and "+=" not in stripped and "?=" not in stripped:
            left = stripped.split("=", 1)[0].strip()
            if left.isidentifier() or (
                left.replace("_", "").isalnum() and left[:1].isalpha()
            ):
                assigned[-1].add(left)

        for _ in range(open_braces):
            depth += 1
            assigned.append(set())

    if depth != 0:
        errors.append(f"unbalanced braces at end of file (depth={depth})")
    return errors


def main() -> int:
    series = [
        line.strip()
        for line in (ROOT / "patches" / "series").read_text(encoding="utf-8").splitlines()
        if line.strip() and not line.startswith("#")
    ]
    if not series:
        print("patches/series is empty", file=sys.stderr)
        return 1
    with tempfile.TemporaryDirectory(prefix="agent-browser-patch-") as tmp:
        tree = Path(tmp)
        for path in FILES:
            dest = tree / path
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(download(path))
            print(f"fetched {path} ({dest.stat().st_size} bytes)")
        for name in series:
            patch = ROOT / "patches" / name
            result = subprocess.run(
                ["patch", "-p1", "--forward", "--dry-run", "--batch", "-d", str(tree)],
                input=patch.read_bytes(),
                capture_output=True,
            )
            if result.returncode != 0:
                sys.stderr.write(result.stdout.decode())
                sys.stderr.write(result.stderr.decode())
                print(f"dry-run failed: {name}", file=sys.stderr)
                return result.returncode
            print(f"dry-run ok {name}")
        env = dict(**os.environ)
        env["AGENT_BROWSER_APPLY_DRY_ROOT"] = str(tree)
        applied = subprocess.run(
            ["bash", str(ROOT / "scripts" / "apply.sh")],
            cwd=ROOT,
            env=env,
            capture_output=True,
            text=True,
        )
        sys.stdout.write(applied.stdout)
        sys.stderr.write(applied.stderr)
        if applied.returncode != 0:
            return applied.returncode
        branding = (tree / "chrome/app/theme/chromium/BRANDING").read_text(encoding="utf-8")
        if "MAC_BUNDLE_ID=app.agentbrowser.desktop" not in branding:
            print("apply.sh did not rewrite BRANDING", file=sys.stderr)
            return 1
        hooked = (tree / "chrome/browser/chrome_browser_main.cc").read_text(encoding="utf-8")
        if "agent_browser::AgentBrowserExtraParts" not in hooked:
            print("apply.sh did not install the startup hook", file=sys.stderr)
            return 1
        copied = tree / "chrome/browser/agent_browser/agent_browser_service.cc"
        if not copied.is_file():
            print("apply.sh did not copy the overlay", file=sys.stderr)
            return 1
        build_gn = (tree / "chrome/browser/BUILD.gn").read_text(encoding="utf-8")
        if "frameworks +=" in build_gn:
            print(
                "patched BUILD.gn still uses frameworks +=; append to frameworks = instead",
                file=sys.stderr,
            )
            return 1
        if '"AppKit.framework"' not in build_gn or '"Security.framework"' not in build_gn:
            print("patched BUILD.gn is missing AppKit or Security frameworks", file=sys.stderr)
            return 1
        gn_errors = check_gn_append_scopes(build_gn)
        if gn_errors:
            for item in gn_errors:
                print(f"gn scope: {item}", file=sys.stderr)
            return 1
        print("gn scope ok for chrome/browser/BUILD.gn")
        again = subprocess.run(
            ["bash", str(ROOT / "scripts" / "apply.sh")],
            cwd=ROOT,
            env=env,
            capture_output=True,
            text=True,
        )
        sys.stdout.write(again.stdout)
        if again.returncode != 0 or "Already applied 0001-branding.patch" not in again.stdout:
            sys.stderr.write(again.stderr)
            print("second apply.sh did not skip already-applied patches", file=sys.stderr)
            return 1
    overlay = [path for path in (ROOT / "overlay").rglob("*") if path.is_file()]
    if len(overlay) < 8:
        print("overlay is incomplete", file=sys.stderr)
        return 1
    print(f"overlay files: {len(overlay)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
