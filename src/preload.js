const { contextBridge, ipcRenderer } = require('electron')

contextBridge.exposeInMainWorld('aiBrowser', {
  setInsets: (insets) => ipcRenderer.invoke('set-insets', insets),
  navigate: (url) => ipcRenderer.invoke('navigate', url),
  goBack: () => ipcRenderer.invoke('go-back'),
  goForward: () => ipcRenderer.invoke('go-forward'),
  reload: () => ipcRenderer.invoke('reload'),
  getSettings: () => ipcRenderer.invoke('get-settings'),
  setSettings: (settings) => ipcRenderer.invoke('set-settings', settings),
  ask: (payload) => ipcRenderer.invoke('ask', payload),
  onPage: (callback) => {
    const listener = (_event, state) => callback(state)
    ipcRenderer.on('page-state', listener)
    return () => ipcRenderer.removeListener('page-state', listener)
  }
})
