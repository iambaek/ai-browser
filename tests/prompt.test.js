const test = require('node:test')
const assert = require('node:assert/strict')
const { MAX_HISTORY, MAX_PAGE_CHARS, buildMessages } = require('../src/shared/prompt')

test('includes the page and drops non user or assistant history', () => {
  const pageText = '가'.repeat(MAX_PAGE_CHARS + 40)
  const history = [
    { role: 'system', content: '무시' },
    ...Array.from({ length: MAX_HISTORY + 2 }, (_, index) => ({ role: 'user', content: `q${index}` }))
  ]
  const messages = buildMessages({ history, page: { title: '제목', url: 'https://example.com', text: pageText }, question: '요약해 줘' })
  assert.equal(messages[0].role, 'system')
  assert.match(messages[1].content, /제목/)
  assert.equal(messages[1].content.includes('가'.repeat(MAX_PAGE_CHARS + 1)), false)
  assert.match(messages[1].content, new RegExp(`가{${MAX_PAGE_CHARS}}`))
  assert.equal(messages.filter((message) => message.content === '무시').length, 0)
  assert.deepEqual(messages.at(-1), { role: 'user', content: '요약해 줘' })
  assert.equal(messages.filter((message) => message.role === 'user' && message.content.startsWith('q')).length, MAX_HISTORY)
})
