#!/usr/bin/env bash
# Shared helpers for the Agent Browser Chromium fork. Source this file.

agent_browser_root() {
  local here
  here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
  cd "${here}/.." && pwd
}

agent_browser_read_pin() {
  local file="$1/chromium_version.txt"
  PIN_VERSION="$(awk -F= '/^version=/{print $2; exit}' "${file}")"
  PIN_TAG="$(awk -F= '/^tag=/{print $2; exit}' "${file}")"
  PIN_COMMIT="$(awk -F= '/^commit=/{print $2; exit}' "${file}")"
  if [[ -z "${PIN_VERSION}" || -z "${PIN_TAG}" || -z "${PIN_COMMIT}" ]]; then
    echo "Could not read chromium_version.txt" >&2
    return 1
  fi
}

agent_browser_checkout_root() {
  if [[ -n "${AGENT_BROWSER_SRC:-}" ]]; then
    printf '%s\n' "${AGENT_BROWSER_SRC}"
  else
    printf '%s\n' "$(agent_browser_root)/.chromium"
  fi
}

agent_browser_require_pin() {
  local root="$1"
  agent_browser_read_pin "${root}"
}
