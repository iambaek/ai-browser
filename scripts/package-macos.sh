#!/usr/bin/env bash
# Copy the built .app into dist/ and ad-hoc sign it so it can launch locally.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# shellcheck source-path=SCRIPTDIR
# shellcheck source=lib.sh
source "${ROOT}/scripts/lib.sh"

CHECKOUT="$(agent_browser_checkout_root)"
OUT="${CHECKOUT}/src/out/AgentBrowser"

app=""
while IFS= read -r candidate; do
  app="${candidate}"
  break
done < <(find "${OUT}" -maxdepth 2 -type d -name '*.app' ! -name '*Helper*' | sort)

if [[ -z "${app}" ]]; then
  echo "No main .app under ${OUT}. Run scripts/build.sh first." >&2
  exit 1
fi

if [[ ! -f "${app}/Contents/Info.plist" ]]; then
  echo "Incomplete app bundle: ${app}" >&2
  exit 1
fi

dest="${ROOT}/dist/$(basename "${app}")"
mkdir -p "${ROOT}/dist"
rm -rf "${dest}"
cp -R "${app}" "${dest}"
xattr -cr "${dest}" || true
codesign --force --deep --sign - --timestamp=none "${dest}"
resources="${dest}/Contents/Resources/agent-browser"
mkdir -p "${resources}/skill"
cp "${ROOT}/skills/agent-browser/SKILL.md" "${resources}/skill/SKILL.md"
cp "${ROOT}/commands/agent-browser.md" "${resources}/skill/agent-browser.md"
cp "${ROOT}/protocol/semantic_snapshot.js" "${resources}/semantic_snapshot.js"
cp "${ROOT}/protocol/page_runtime.js" "${resources}/page_runtime.js"
echo "Packaged ${dest}"
echo "Launch: open \"${dest}\""
echo "Control files: ~/.agent-browser/token and ~/.agent-browser/port"
