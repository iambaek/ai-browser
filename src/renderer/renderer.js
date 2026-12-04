const toolbar = document.getElementById('toolbar')
const sidebar = document.getElementById('sidebar')
const address = document.getElementById('address')
const back = document.getElementById('back')
const forward = document.getElementById('forward')
const reload = document.getElementById('reload')
const log = document.getElementById('log')
const question = document.getElementById('question')
const askButton = document.getElementById('ask')
const apiBase = document.getElementById('api-base')
const model = document.getElementById('model')
const apiKey = document.getElementById('api-key')
const settingsStatus = document.getElementById('settings-status')

const history = []

function syncInsets() {
  const side = sidebar.classList.contains('collapsed') ? 0 : sidebar.getBoundingClientRect().width
  return window.aiBrowser.setInsets({
    top: toolbar.getBoundingClientRect().height,
    side
  })
}

function addMessage(role, text) {
  const item = document.createElement('article')
  item.className = `message ${role}`
  const who = document.createElement('p')
  who.className = 'who'
  who.textContent = role === 'user' ? '나' : role === 'assistant' ? 'AI' : '안내'
  const body = document.createElement('p')
  body.className = 'body'
  body.textContent = text
  item.append(who, body)
  log.append(item)
  log.scrollTop = log.scrollHeight
}

document.getElementById('address-form').addEventListener('submit', async (event) => {
  event.preventDefault()
  const result = await window.aiBrowser.navigate(address.value)
  address.classList.toggle('error', !result.ok)
  if (result.ok && result.url) address.value = result.url
  address.title = result.ok ? '' : (result.error || '')
  address.blur()
})

back.addEventListener('click', () => window.aiBrowser.goBack())
forward.addEventListener('click', () => window.aiBrowser.goForward())
reload.addEventListener('click', () => window.aiBrowser.reload())

document.getElementById('toggle-sidebar').addEventListener('click', async (event) => {
  const collapsed = sidebar.classList.toggle('collapsed')
  document.body.classList.toggle('sidebar-collapsed', collapsed)
  event.currentTarget.setAttribute('aria-pressed', String(!collapsed))
  await syncInsets()
})

document.getElementById('ask-form').addEventListener('submit', async (event) => {
  event.preventDefault()
  const text = question.value.trim()
  if (!text) return
  addMessage('user', text)
  question.value = ''
  askButton.disabled = true
  const result = await window.aiBrowser.ask({ question: text, history })
  askButton.disabled = false
  if (result.ok) {
    history.push({ role: 'user', content: text }, { role: 'assistant', content: result.answer })
    addMessage('assistant', result.answer)
  } else {
    addMessage('error', result.error || '요청에 실패했습니다.')
  }
})

document.getElementById('settings-form').addEventListener('submit', async (event) => {
  event.preventDefault()
  await window.aiBrowser.setSettings({
    apiBase: apiBase.value,
    model: model.value,
    apiKey: apiKey.value
  })
  settingsStatus.textContent = '저장했습니다.'
})

question.addEventListener('keydown', (event) => {
  if (event.key === 'Enter' && !event.shiftKey) {
    event.preventDefault()
    event.currentTarget.form.requestSubmit()
  }
})

window.aiBrowser.onPage((state) => {
  if (document.activeElement !== address) address.value = state.url || ''
  back.disabled = !state.canGoBack
  forward.disabled = !state.canGoForward
  reload.classList.toggle('loading', Boolean(state.loading))
  if (state.title) document.title = state.title
})

window.addEventListener('resize', () => { syncInsets() })
new ResizeObserver(() => { syncInsets() }).observe(toolbar)

window.aiBrowser.getSettings().then((settings) => {
  if (!settings) return
  apiBase.value = settings.apiBase
  model.value = settings.model
  apiKey.value = settings.apiKey
})

syncInsets()
addMessage('note', '주소창으로 페이지를 연 뒤, API 키를 저장하면 이 페이지에 대해 질문할 수 있습니다.')
