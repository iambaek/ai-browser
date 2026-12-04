const fs = require('fs')
const path = require('path')

const DEFAULTS = {
  apiBase: 'https://api.openai.com/v1',
  apiKey: '',
  model: 'gpt-4o-mini'
}

function pickSettings(input) {
  const source = input && typeof input === 'object' ? input : {}
  return {
    apiBase: typeof source.apiBase === 'string' && source.apiBase.trim() ? source.apiBase.trim() : DEFAULTS.apiBase,
    apiKey: typeof source.apiKey === 'string' ? source.apiKey.trim() : DEFAULTS.apiKey,
    model: typeof source.model === 'string' && source.model.trim() ? source.model.trim() : DEFAULTS.model
  }
}

function loadSettings(file) {
  try {
    return pickSettings(JSON.parse(fs.readFileSync(file, 'utf8')))
  } catch {
    return pickSettings(DEFAULTS)
  }
}

function saveSettings(file, next) {
  const current = loadSettings(file)
  const source = next && typeof next === 'object' ? next : {}
  const merged = { ...current }
  if (typeof source.apiBase === 'string') merged.apiBase = source.apiBase
  if (typeof source.apiKey === 'string') merged.apiKey = source.apiKey
  if (typeof source.model === 'string') merged.model = source.model
  const settings = pickSettings(merged)
  fs.mkdirSync(path.dirname(file), { recursive: true })
  fs.writeFileSync(file, `${JSON.stringify(settings, null, 2)}\n`)
  return settings
}

module.exports = {
  DEFAULTS,
  loadSettings,
  pickSettings,
  saveSettings
}
