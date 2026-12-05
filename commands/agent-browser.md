# /agent-browser

Drive the local Agent Browser. Read `skills/agent-browser/SKILL.md` for the full contract. The rules below are enough to act.

- Launch is the user's job. You only talk to `127.0.0.1` with the token in `~/.agent-browser/token`.
- Never print or forward the token.
- Agent Space is a background window. It does not take the user's mouse, keyboard, or tabs. `space focus` is how the user watches or takes over.
- Prefer one `cli/agent-browser batch` call. It sends snapshot, fill, click, wait, navigate, and capture together. Refs look like `@1` and stay until the next navigation.
- Allowed URLs are `http`, `https`, and `about:blank`.
- Clicks and typing are in-page DOM events, not OS input.
- Exit 2 means the app is not running. Exit 3 means the token was rejected. Do not invent a token.

```bash
cli/agent-browser status
cli/agent-browser batch actions.json
cli/agent-browser space focus
cli/agent-browser import-chrome --profile Default
```
