const SEARCH_URL = 'https://duckduckgo.com/?q='

const LOCAL_HOST = /^(?:localhost|\d{1,3}(?:\.\d{1,3}){3})(?::\d+)?(?:[/?#][^\s]*)?$/i
const DOMAIN = /^(?:[a-z0-9-]+\.)+[a-z]{2,}(?::\d+)?(?:[/?#][^\s]*)?$/i

function isHttpUrl(value) {
  try {
    const url = new URL(value)
    return url.protocol === 'http:' || url.protocol === 'https:'
  } catch {
    return false
  }
}

function isAppNewtab(target) {
  try {
    const url = new URL(target)
    if (url.protocol !== 'file:') return false
    const pathname = decodeURIComponent(url.pathname).replaceAll('\\', '/')
    return pathname.endsWith('/src/renderer/newtab.html')
  } catch {
    return false
  }
}

function isAllowedNavigation(target) {
  return isHttpUrl(target) || isAppNewtab(target)
}

function normalizeUserInput(input) {
  const value = String(input ?? '').trim()
  if (!value) return null
  if (LOCAL_HOST.test(value)) return `http://${value}`
  if (DOMAIN.test(value)) return `https://${value}`
  if (isHttpUrl(value)) return value
  if (/^[a-zA-Z][a-zA-Z\d+.-]*:/.test(value)) return null
  return SEARCH_URL + encodeURIComponent(value)
}

module.exports = {
  SEARCH_URL,
  isAllowedNavigation,
  isAppNewtab,
  isHttpUrl,
  normalizeUserInput
}
