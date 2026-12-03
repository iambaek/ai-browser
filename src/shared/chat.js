async function chatComplete({ apiBase, apiKey, model, messages, fetchImpl = globalThis.fetch }) {
  if (!apiKey) {
    const error = new Error('설정에서 API 키를 입력하세요. 페이지 이동은 키 없이 동작합니다.')
    error.code = 'MISSING_API_KEY'
    throw error
  }

  const base = String(apiBase || '').replace(/\/$/, '')
  let response
  try {
    response = await fetchImpl(`${base}/chat/completions`, {
      method: 'POST',
      headers: {
        'content-type': 'application/json',
        authorization: `Bearer ${apiKey}`
      },
      body: JSON.stringify({
        model,
        messages,
        temperature: 0.2
      })
    })
  } catch (cause) {
    const error = new Error('API 서버에 연결하지 못했습니다.')
    error.code = 'API_UNREACHABLE'
    error.cause = cause
    throw error
  }

  if (!response.ok) {
    const body = await response.text()
    const error = new Error(`API ${response.status}: ${body.slice(0, 300)}`)
    error.code = 'API_ERROR'
    throw error
  }

  const data = await response.json()
  const text = data?.choices?.[0]?.message?.content
  if (typeof text !== 'string' || !text.trim()) {
    const error = new Error('API 응답에 답변이 없습니다.')
    error.code = 'API_EMPTY'
    throw error
  }
  return text
}

module.exports = { chatComplete }
