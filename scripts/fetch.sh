#!/usr/bin/env bash
# Download depot_tools and the pinned Chromium commit, then sync dependencies.
# Does not apply Agent Browser patches. See scripts/apply.sh.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# shellcheck source-path=SCRIPTDIR
# shellcheck source=lib.sh
source "${ROOT}/scripts/lib.sh"
agent_browser_read_pin "${ROOT}"

if [[ "$(uname -s)" != "Darwin" && "${AGENT_BROWSER_ALLOW_NON_MAC:-}" != "1" ]]; then
  echo "fetch.sh is for the macOS build machine. Set AGENT_BROWSER_ALLOW_NON_MAC=1 to override." >&2
  exit 1
fi

CHECKOUT="$(agent_browser_checkout_root)"
SRC="${CHECKOUT}/src"
DEPOT="${CHECKOUT}/depot_tools"
URL="https://chromium.googlesource.com/chromium/src.git"

if [[ "${AGENT_BROWSER_FETCH_YES:-}" != "1" ]]; then
  echo "This will download the Chromium ${PIN_VERSION} source and its dependencies."
  echo "Expect tens of gigabytes and a long transfer. Checkout: ${CHECKOUT}"
  if [[ -t 0 ]]; then
    read -r -p "Continue? [y/N] " answer
    if [[ "${answer}" != "y" && "${answer}" != "Y" ]]; then
      echo "Aborted."
      exit 1
    fi
  else
    echo "Set AGENT_BROWSER_FETCH_YES=1 to run without a prompt." >&2
    exit 1
  fi
fi

mkdir -p "${CHECKOUT}"

if [[ ! -d "${DEPOT}/.git" ]]; then
  git clone https://chromium.googlesource.com/chromium/tools/depot_tools.git "${DEPOT}"
fi
export PATH="${DEPOT}:${PATH}"
export DEPOT_TOOLS_UPDATE="${DEPOT_TOOLS_UPDATE:-1}"

if [[ ! -d "${SRC}/.git" ]]; then
  mkdir -p "${SRC}"
  git -C "${SRC}" init
  git -C "${SRC}" remote add origin "${URL}"
fi

echo "Fetching tag ${PIN_TAG} (${PIN_COMMIT})"
git -C "${SRC}" fetch --depth 1 origin "refs/tags/${PIN_TAG}:refs/tags/${PIN_TAG}"
git -C "${SRC}" checkout --detach "${PIN_TAG}"
actual="$(git -C "${SRC}" rev-parse HEAD)"
if [[ "${actual}" != "${PIN_COMMIT}" ]]; then
  echo "Pinned tag ${PIN_TAG} resolved to ${actual}, expected ${PIN_COMMIT}." >&2
  exit 1
fi

cat > "${CHECKOUT}/.gclient" <<EOF
solutions = [
  {
    "name": "src",
    "url": "${URL}",
    "managed": False,
    "custom_deps": {},
    "custom_vars": {},
  },
]
target_os = ["mac"]
EOF

echo "Syncing dependencies. This is the large download."
cd "${CHECKOUT}"
gclient sync --nohooks --with_branch_heads --with_tags -D --jobs "${AGENT_BROWSER_SYNC_JOBS:-8}"
gclient runhooks
echo "Chromium ${PIN_VERSION} is checked out at ${SRC}"
