#!/usr/bin/env bash
# Report whether this Mac can build the pinned Chromium revision.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# shellcheck source-path=SCRIPTDIR
# shellcheck source=lib.sh
source "${ROOT}/scripts/lib.sh"
agent_browser_read_pin "${ROOT}"

fail=0
warn() { echo "warning: $*" >&2; }
die() { echo "error: $*" >&2; fail=1; }

echo "Agent Browser fork on Chromium ${PIN_VERSION} (${PIN_COMMIT})"
echo "Pinned Chromium tag: ${PIN_TAG}"

os="$(uname -s)"
arch="$(uname -m)"
if [[ "${os}" != "Darwin" ]]; then
  die "This build is for macOS. Current OS is ${os}."
fi
if [[ "${arch}" != "arm64" ]]; then
  die "This build targets Apple Silicon (arm64). Current arch is ${arch}."
fi

if ! xcode-select -p >/dev/null 2>&1; then
  die "Xcode is not selected. Install Xcode 27 and run: sudo xcode-select -s /Applications/Xcode.app"
else
  echo "Developer dir: $(xcode-select -p)"
fi

if ! xcodebuild -version >/dev/null 2>&1; then
  die "xcodebuild failed. Accept the license with: sudo xcodebuild -license accept"
else
  xcodebuild -version
fi

# This Chromium revision's official SDK is macOS 27.0 (build 26A425), from
# Xcode 27. The declared minimum SDK is 15, but the tree is developed against
# the 27.0 SDK. Xcode 27 is arm64-only.
sdk_version="$(xcodebuild -version -sdk macosx SDKVersion 2>/dev/null || true)"
xcode_version="$(xcodebuild -version 2>/dev/null | awk '/Xcode/{print $2; exit}')"
echo "macOS SDK: ${sdk_version:-unknown}"
major="${xcode_version%%.*}"
if [[ -n "${major}" && "${major}" -lt 27 ]]; then
  warn "Xcode ${xcode_version} is older than 27. Chromium ${PIN_VERSION} expects the macOS 27.0 SDK (26A425)."
fi
if [[ "${sdk_version}" != 27.* && -n "${sdk_version}" ]]; then
  warn "SDK ${sdk_version} is not 27.x. Official args in the tree request SDK 27.0 build 26A425."
fi

mem_bytes="$(sysctl -n hw.memsize 2>/dev/null || echo 0)"
mem_gb="$((mem_bytes / 1024 / 1024 / 1024))"
echo "RAM: ${mem_gb} GB"
if [[ "${mem_gb}" -lt 16 ]]; then
  die "Need at least 16GB RAM. 24GB is the intended target, with a capped ninja job count."
elif [[ "${mem_gb}" -lt 24 ]]; then
  warn "Under 24GB. Use AGENT_BROWSER_JOBS=3 and close other apps during the link."
fi

avail_kb="$(df -k / | awk 'NR==2 {print $4}')"
avail_gb="$((avail_kb / 1024 / 1024))"
echo "Free disk on /: ${avail_gb} GB"
if [[ "${avail_gb}" -lt 120 ]]; then
  die "Need about 150GB free (200GB is more comfortable). Source is tens of GB and the build output is larger."
elif [[ "${avail_gb}" -lt 180 ]]; then
  warn "Free disk is under 180GB. A release build can still fit, but keep an eye on it."
fi

if ! command -v git >/dev/null 2>&1; then
  die "git is required (installed with Xcode)."
fi
if ! command -v python3 >/dev/null 2>&1; then
  die "python3 is required."
fi

echo "Deployment target of this Chromium revision: macOS 13.0 or newer."
echo "The build host should be the macOS release that ships with Xcode 27."
if [[ "${fail}" -ne 0 ]]; then
  echo "Prerequisite check failed." >&2
  exit 1
fi
echo "Prerequisite check passed."
