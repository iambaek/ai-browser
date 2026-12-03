const test = require('node:test')
const assert = require('node:assert/strict')
const { chatComplete } = require('../src/shared/chat')

test('refuses to call the API without a key', async () => {
  let called = false
  await assert.rejects(
    () => chatComplete({
      apiBase: 'https://example.test/v1',
      apiKey: '',
      model: 'm',
      messages: [],
      fetchImpl: () => { called = true }
    }),
    (error) => error.code === 'MISSING_API_KEY'
  )
  assert.equal(called, false)
})

test('returns the assistant text', async () => {
  const answer = await chatComplete({
    apiBase: 'https://example.test/v1/',
    apiKey: 'test-key',
    model: 'm',
    messages: [{ role: 'user', content: '안녕' }],
    fetchImpl: async (url, options) => {
      assert.equal(url, 'https://example.test/v1/chat/completions')
      assert.equal(options.headers.authorization, 'Bearer test-key')
      return {
        ok: true,
        json: async () => ({ choices: [{ message: { content: '안녕하세요' } }] })
      }
    }
  })
  assert.equal(answer, '안녕하세요')
})
