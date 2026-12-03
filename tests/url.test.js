const test = require('node:test')
const assert = require('node:assert/strict')
const { isAllowedNavigation, isAppNewtab, isHttpUrl, normalizeUserInput, SEARCH_URL } = require('../src/shared/url')

test('adds https to a bare domain', () => {
  assert.equal(normalizeUserInput('example.com/docs'), 'https://example.com/docs')
  assert.equal(normalizeUserInput(' example.com:8080 '), 'https://example.com:8080')
})

test('uses http for localhost and ip addresses', () => {
  assert.equal(normalizeUserInput('localhost:3000/app'), 'http://localhost:3000/app')
  assert.equal(normalizeUserInput('127.0.0.1:8080'), 'http://127.0.0.1:8080')
})

test('keeps http and https, rejects other schemes', () => {
  assert.equal(normalizeUserInput('https://example.com'), 'https://example.com')
  assert.equal(normalizeUserInput('javascript:alert(1)'), null)
  assert.equal(normalizeUserInput('file:///etc/passwd'), null)
  assert.equal(normalizeUserInput(''), null)
})

test('sends other text to search', () => {
  assert.equal(normalizeUserInput('오늘의 날씨'), `${SEARCH_URL}${encodeURIComponent('오늘의 날씨')}`)
})

test('allows http pages and the bundled new tab only', () => {
  assert.equal(isHttpUrl('https://example.com'), true)
  assert.equal(isHttpUrl('file:///tmp/x'), false)
  assert.equal(isAppNewtab('file:///work/src/renderer/newtab.html'), true)
  assert.equal(isAppNewtab('file:///etc/passwd'), false)
  assert.equal(isAllowedNavigation('https://example.com'), true)
  assert.equal(isAllowedNavigation('file:///etc/passwd'), false)
})
