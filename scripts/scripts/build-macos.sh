#!/usr/bin/env bash
# Full macOS path: prerequisites, fetch, patch, configure, build, package.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
bash "${ROOT}/scripts/check-prereqs.sh"
bash "${ROOT}/scripts/fetch.sh"
bash "${ROOT}/scripts/apply.sh"
bash "${ROOT}/scripts/configure.sh"
bash "${ROOT}/scripts/build.sh"
bash "${ROOT}/scripts/package-macos.sh"
