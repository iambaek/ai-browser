#!/usr/bin/env bash
# Checks that do not need a Chromium checkout or a Mac.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "${ROOT}"

echo "bash -n"
while IFS= read -r -d '' script; do
  bash -n "${script}"
done < <(find scripts -name '*.sh' -print0)

echo "check-prereqs on this host"
if [[ "$(uname -s)" == "Darwin" ]]; then
  bash scripts/check-prereqs.sh
else
  if bash scripts/check-prereqs.sh; then
    echo "check-prereqs should fail when not on macOS" >&2
    exit 1
  else
    echo "check-prereqs correctly rejected $(uname -s)"
  fi
fi

echo "python"
python3 -m unittest discover -s tests -v

echo "node"
node --test tests/page_runtime.test.js tests/semantic_snapshot.test.js
node --check protocol/page_runtime.js

if command -v shellcheck >/dev/null 2>&1; then
  echo "shellcheck"
  shellcheck -x --severity=style scripts/*.sh
else
  echo "shellcheck not installed; bash -n already ran"
fi

echo "patches"
python3 scripts/verify_patches.py
echo "verify ok"
