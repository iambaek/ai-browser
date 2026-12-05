---
name: agent-browser
description: Drive the local Agent Browser from a coding agent. Use when the user wants pages opened, forms filled, or a signed-in site checked without taking the user's mouse, keyboard, or tabs. One batch call runs many in-page actions and returns a compact snapshot.
---

# /agent-browser

Agent Browser is a local Chromium fork. The user browses in the normal window. You work in Agent Space, a second window that stays in the background until the user focuses it. You do not start Chrome with `--remote-debugging-port` and you do not install a browser SDK.

## Before every browser task

1. The user launches Agent Browser. On first launch it can import Google Chrome bookmarks, history, passwords, and cookies. Data stays on this Mac.
2. The browser writes `~/.agent-browser/token` (mode 0600) and `~/.agent-browser/port`.
3. From the repo, run `cli/agent-browser`. It reads the token itself and refuses any host other than `127.0.0.1`, `localhost`, or `::1`.

Never print the token, copy it into a prompt, or send it anywhere except that localhost port.

## Commands

```bash
cli/agent-browser status
cli/agent-browser space open --url https://example.com
cli/agent-browser space list
cli/agent-browser --space s1 space focus
cli/agent-browser space close s1
cli/agent-browser --space s1 snapshot
cli/agent-browser import-chrome --profile Default
cli/agent-browser install-skill
cli/agent-browser batch actions.json
```

`nav`, `snapshot`, `eval`, and `batch` open Agent Space if it is closed. They do not activate the window. `space focus` is the only command that brings the window forward so the user can watch or take over.

Prefer `batch`. It is one process and one model tool call. The CLI groups actions so everything between navigations is a single in-page JavaScript call, then returns a compact accessibility-style snapshot.

`actions.json`:

```json
{
  "space": "s1",
  "actions": [
    {"op": "navigate", "url": "https://example.com"},
    {"op": "snapshot"},
    {"op": "fill", "ref": "@1", "text": "hello"},
    {"op": "click", "ref": "@2"},
    {"op": "wait", "ms": 200},
    {"op": "capture"}
  ]
}
```

`batch` is one process and one localhost request. The browser runs `snapshot`, `fill`, `click`, `wait`, `navigate`, and `capture` in order. Refs look like `@1` and come from the engine snapshot, which includes closed shadow trees and cross-origin frames. They last until the next navigation. Only `http`, `https`, and `about:blank` are accepted.

Each `space open` creates another isolated profile and a background window. `space list` shows them. `space close s1` closes that window. `space focus` is the only command that brings a Space forward.

A snapshot looks like:

```text
url: https://example.com
title: Example
[@1] link "More information..."
[@2] textbox "Email"
  [@3] textbox "Card number" shadow=closed
frame cross-origin https://js.stripe.com/v3
  [@4] button "Pay"
heading "Example Domain"
```

Read `text` from the JSON. Do not ask for a screenshot unless the snapshot is not enough. Clicks and typing are DOM events inside the page. They do not move the user's pointer or steal keystrokes.

## If it fails

- Exit code 2: Agent Browser is not running, or `~/.agent-browser/port` is missing. Ask the user to launch the app.
- Exit code 3: the token file is missing, readable by other users, or the channel rejected it. Do not guess a token.
- HTTP 409: Agent Space is not open. `space open` or another command that opens it comes first.
- Importing passwords and cookies needs the macOS Keychain item "Chrome Safe Storage". The user must approve that prompt. Quit Google Chrome first if its database is locked.

## Out of scope

Do not drive the user's own tabs. Do not point this CLI at another machine. Do not use a raw DevTools port. Widevine and partitioned cookies are not part of this milestone.
