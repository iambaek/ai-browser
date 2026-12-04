const { app, BaseWindow, WebContentsView, ipcMain } = require('electron')
const path = require('path')

const { chatComplete } = require('./shared/chat')
const { buildMessages } = require('./shared/prompt')
const { loadSettings, saveSettings } = require('./shared/settings')
const { isAllowedNavigation, isHttpUrl, normalizeUserInput } = require('./shared/url')

const NEW_TAB = path.join(__dirname, 'renderer', 'newtab.html')

let win
let chromeView
let pageView
let insets = { top: 48, side: 340 }

function settingsFile() {
  return path.join(app.getPath('userData'), 'settings.json')
}

function layout() {
  const [width, height] = win.getContentSize()
  chromeView.setBounds({ x: 0, y: 0, width, height })
  pageView.setBounds({
    x: 0,
    y: insets.top,
    width: Math.max(0, width - insets.side),
    height: Math.max(0, height - insets.top)
  })
}

function emitState() {
  const contents = pageView.webContents
  const history = contents.navigationHistory
  const current = contents.getURL()
  chromeView.webContents.send('page-state', {
    url: isHttpUrl(current) ? current : '',
    title: contents.getTitle(),
    loading: contents.isLoading(),
    canGoBack: history.canGoBack(),
    canGoForward: history.canGoForward()
  })
}

function fromChrome(event) {
  return event.sender === chromeView.webContents
}

async function readPage() {
  const contents = pageView.webContents
  const current = contents.getURL()
  if (!isHttpUrl(current)) {
    return { title: contents.getTitle(), url: current, text: '' }
  }
  try {
    return await contents.executeJavaScript(`(() => ({
      title: document.title || '',
      url: location.href,
      text: (document.body && document.body.innerText || '').slice(0, 8000)
    }))()`, true)
  } catch {
    return { title: contents.getTitle(), url: current, text: '' }
  }
}

function createWindow() {
  win = new BaseWindow({
    width: 1280,
    height: 800,
    minWidth: 880,
    minHeight: 560,
    title: 'AI Browser',
    backgroundColor: '#efeae1',
    show: true
  })

  chromeView = new WebContentsView({
    webPreferences: {
      preload: path.join(__dirname, 'preload.js'),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true
    }
  })
  pageView = new WebContentsView({
    webPreferences: {
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true
    }
  })

  win.contentView.addChildView(chromeView)
  win.contentView.addChildView(pageView)
  layout()

  chromeView.webContents.loadFile(path.join(__dirname, 'renderer', 'index.html'))
  pageView.webContents.loadFile(NEW_TAB)

  const page = pageView.webContents
  page.setWindowOpenHandler(({ url }) => {
    if (isHttpUrl(url)) page.loadURL(url)
    return { action: 'deny' }
  })
  page.on('will-navigate', (event, legacyUrl) => {
    if (event.isMainFrame === false) return
    const url = typeof event.url === 'string' ? event.url : legacyUrl
    if (!isAllowedNavigation(url)) event.preventDefault()
  })
  page.on('did-navigate', emitState)
  page.on('did-navigate-in-page', emitState)
  page.on('did-start-loading', emitState)
  page.on('did-stop-loading', emitState)
  page.on('page-title-updated', emitState)
  page.on('did-fail-load', emitState)

  win.on('resize', layout)
  win.on('closed', () => {
    win = null
    chromeView = null
    pageView = null
  })
}

function registerIpc() {
  ipcMain.handle('set-insets', (event, next) => {
    if (!fromChrome(event)) return
    const top = Number(next?.top)
    const side = Number(next?.side)
    insets = {
      top: Number.isFinite(top) ? Math.min(Math.max(top, 0), 240) : insets.top,
      side: Number.isFinite(side) ? Math.min(Math.max(side, 0), 800) : insets.side
    }
    if (win) layout()
  })

  ipcMain.handle('navigate', async (event, raw) => {
    if (!fromChrome(event)) return { ok: false }
    const url = normalizeUserInput(raw)
    if (!url) return { ok: false, error: '이 주소는 열 수 없습니다.' }
    try {
      await pageView.webContents.loadURL(url)
      return { ok: true, url: pageView.webContents.getURL() }
    } catch (error) {
      return { ok: false, error: error instanceof Error ? error.message : '페이지를 열지 못했습니다.' }
    }
  })

  ipcMain.handle('go-back', (event) => {
    if (!fromChrome(event)) return
    const history = pageView.webContents.navigationHistory
    if (history.canGoBack()) history.goBack()
  })

  ipcMain.handle('go-forward', (event) => {
    if (!fromChrome(event)) return
    const history = pageView.webContents.navigationHistory
    if (history.canGoForward()) history.goForward()
  })

  ipcMain.handle('reload', (event) => {
    if (!fromChrome(event)) return
    const current = pageView.webContents.getURL()
    if (isHttpUrl(current)) pageView.webContents.reload()
    else pageView.webContents.loadFile(NEW_TAB)
  })

  ipcMain.handle('get-settings', (event) => {
    if (!fromChrome(event)) return null
    return loadSettings(settingsFile())
  })

  ipcMain.handle('set-settings', (event, next) => {
    if (!fromChrome(event)) return null
    return saveSettings(settingsFile(), next)
  })

  ipcMain.handle('ask', async (event, payload) => {
    if (!fromChrome(event)) return { ok: false, error: '요청을 거부했습니다.' }
    const question = typeof payload?.question === 'string' ? payload.question.trim() : ''
    if (!question) return { ok: false, error: '질문을 입력하세요.' }
    const settings = loadSettings(settingsFile())
    const page = await readPage()
    const messages = buildMessages({
      history: payload?.history,
      page,
      question
    })
    try {
      const answer = await chatComplete({ ...settings, messages })
      return { ok: true, answer }
    } catch (error) {
      return { ok: false, error: error instanceof Error ? error.message : '요청에 실패했습니다.' }
    }
  })
}

app.whenReady().then(() => {
  registerIpc()
  createWindow()
  app.on('activate', () => {
    if (BaseWindow.getAllWindows().length === 0) createWindow()
  })
})

app.on('window-all-closed', () => {
  app.quit()
})
