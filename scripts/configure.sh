#!/usr/bin/env bash
# Generate the macOS arm64 build directory.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# shellcheck source-path=SCRIPTDIR
# shellcheck source=lib.sh
source "${ROOT}/scripts/lib.sh"

CHECKOUT="$(agent_browser_checkout_root)"
SRC="${CHECKOUT}/src"
DEPOT="${CHECKOUT}/depot_tools"
OUT="${SRC}/out/AgentBrowser"
ARGS_NAME="${AGENT_BROWSER_GN_ARGS:-macos-arm64.gn}"
ARGS_FILE="${ROOT}/build/args/${ARGS_NAME}"

if [[ ! -f "${ARGS_FILE}" ]]; then
  echo "GN args file not found: ${ARGS_FILE}" >&2
  exit 1
fi
if [[ ! -x "${DEPOT}/gn" && ! -f "${DEPOT}/gn" ]]; then
  echo "depot_tools not found at ${DEPOT}. Run scripts/fetch.sh first." >&2
  exit 1
fi

export PATH="${DEPOT}:${PATH}"
mkdir -p "${OUT}"
cp "${ARGS_FILE}" "${OUT}/args.gn"
cd "${SRC}"
gn gen "${OUT}"
echo "Generated ${OUT}"
echo "args: ${ARGS_FILE}"
