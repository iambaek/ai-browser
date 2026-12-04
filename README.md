# ai-browser

현재 페이지를 읽고 답하는 로컬 브라우저입니다. 주소창으로 사이트를 열고, 옆 패널에서 그 페이지에 대해 질문합니다.

## 로컬 빌드

Node.js 22.12 이상이 필요합니다.

```bash
npm install
npm test
npm start
```

`npm install`이 Electron을 받고, `npm start`가 브라우저 창을 엽니다.

## API 설정

사이드바의 API 설정에 OpenAI 호환 주소, 모델, API 키를 입력합니다. 키는 저장소에 들어가지 않고 이 컴퓨터의 Electron userData 디렉터리 `settings.json`에만 저장됩니다.

- macOS: `~/Library/Application Support/ai-browser/settings.json`
- Linux: `~/.config/ai-browser/settings.json`
- Windows: `%APPDATA%\ai-browser\settings.json`

페이지 이동과 검색은 API 키 없이 동작합니다. 키를 저장한 뒤에 질문하면 현재 페이지 본문을 함께 보냅니다.
