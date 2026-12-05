#!/usr/bin/env bash
# Copy the Agent Browser overlay into the Chromium tree and apply patches.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# shellcheck source-path=SCRIPTDIR
# shellcheck source=lib.sh
source "${ROOT}/scripts/lib.sh"
agent_browser_read_pin "${ROOT}"

CHECKOUT="$(agent_browser_checkout_root)"
SRC="${CHECKOUT}/src"
if [[ ! -d "${SRC}/.git" && "${AGENT_BROWSER_APPLY_DRY_ROOT:-}" == "" ]]; then
  echo "Chromium source is missing at ${SRC}. Run scripts/fetch.sh first." >&2
  exit 1
fi
if [[ -n "${AGENT_BROWSER_APPLY_DRY_ROOT:-}" ]]; then
  SRC="${AGENT_BROWSER_APPLY_DRY_ROOT}"
fi

if [[ -d "${SRC}/.git" && "${AGENT_BROWSER_ALLOW_MISMATCH:-}" != "1" ]]; then
  actual="$(git -C "${SRC}" rev-parse HEAD)"
  if [[ "${actual}" != "${PIN_COMMIT}" ]]; then
    echo "Source commit ${actual} does not match pin ${PIN_COMMIT}." >&2
    echo "Set AGENT_BROWSER_ALLOW_MISMATCH=1 to patch anyway." >&2
    exit 1
  fi
fi

echo "Copying overlay into ${SRC}"
while IFS= read -r -d '' file; do
  rel="${file#"${ROOT}/overlay/"}"
  mkdir -p "${SRC}/$(dirname "${rel}")"
  cp "${file}" "${SRC}/${rel}"
done < <(find "${ROOT}/overlay" -type f -print0)

echo "Applying patches"
while IFS= read -r patch || [[ -n "${patch}" ]]; do
  [[ -z "${patch}" || "${patch}" == \#* ]] && continue
  path="${ROOT}/patches/${patch}"
  if [[ ! -f "${path}" ]]; then
    echo "Missing patch ${path}" >&2
    exit 1
  fi
  if patch -p1 -R --dry-run -s -f -d "${SRC}" < "${path}" >/dev/null 2>&1; then
    echo "Already applied ${patch}"
    continue
  fi
  echo "Applying ${patch}"
  patch -p1 --forward --batch -d "${SRC}" < "${path}"
done < "${ROOT}/patches/series"

stamp="${SRC}/.agent-browser-applied"
{
  echo "fork=$(git -C "${ROOT}" rev-parse HEAD 2>/dev/null || echo unknown)"
  echo "chromium=${PIN_COMMIT}"
} > "${stamp}"
echo "Overlay and patches are applied."
