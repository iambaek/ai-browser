const MAX_PAGE_CHARS = 8000
const MAX_HISTORY = 8
const MAX_MESSAGE_CHARS = 4000

function buildMessages({ history, page, question }) {
  const prior = (Array.isArray(history) ? history : [])
    .filter((message) => message && (message.role === 'user' || message.role === 'assistant') && typeof message.content === 'string')
    .slice(-MAX_HISTORY)
    .map((message) => ({
      role: message.role,
      content: message.content.slice(0, MAX_MESSAGE_CHARS)
    }))

  const pageText = typeof page?.text === 'string' ? page.text.slice(0, MAX_PAGE_CHARS) : ''
  const pageBlock = page
    ? `현재 페이지\n제목: ${page.title || ''}\nURL: ${page.url || ''}\n본문:\n${pageText}`
    : '현재 페이지 본문을 읽지 못했습니다.'

  return [
    {
      role: 'system',
      content: '당신은 브라우저 옆에서 현재 페이지를 읽고 답하는 조수입니다. 페이지에 없는 내용은 없다고 말하고, 추측은 추측이라고 밝힙니다.'
    },
    { role: 'system', content: pageBlock },
    ...prior,
    { role: 'user', content: String(question ?? '').slice(0, MAX_MESSAGE_CHARS) }
  ]
}

module.exports = {
  MAX_HISTORY,
  MAX_MESSAGE_CHARS,
  MAX_PAGE_CHARS,
  buildMessages
}
