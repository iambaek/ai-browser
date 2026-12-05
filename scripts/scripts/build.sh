#!/usr/bin/env bash
# Build the Agent Browser (Chromium "chrome" target) with autoninja.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# shellcheck source-path=SCRIPTDIR
# shellcheck source=lib.sh
source "${ROOT}/scripts/lib.sh"

CHECKOUT="$(agent_browser_checkout_root)"
SRC="${CHECKOUT}/src"
DEPOT="${CHECKOUT}/depot_tools"
OUT="${SRC}/out/AgentBrowser"
JOBS="${AGENT_BROWSER_JOBS:-6}"

if [[ ! -f "${OUT}/build.ninja" && ! -f "${OUT}/args.gn" ]]; then
  echo "Build directory is not configured. Run scripts/configure.sh first." >&2
  exit 1
fi

export PATH="${DEPOT}:${PATH}"
cd "${SRC}"
echo "Building chrome with ${JOBS} jobs. On a 24GB Mac, lower AGENT_BROWSER_JOBS if the linker is killed."
autoninja -C "${OUT}" -j "${JOBS}" chrome
echo "Build finished: ${OUT}"
