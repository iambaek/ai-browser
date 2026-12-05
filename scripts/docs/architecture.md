# 구조

Agent Browser는 Chromium 소스를 통째로 담지 않습니다. 고정한 커밋을 받은 뒤 `overlay/`의 새 파일을 복사하고 `patches/series`를 적용합니다. 체크아웃은 저장소 밖 `.chromium/`에 생깁니다.

## 창

사용자 창과 Agent Space는 같은 프로필을 씁니다. 그래서 Chrome에서 가져온 로그인과 쿠키가 에이전트 창에서도 유효합니다. Agent Space는 별도 `Browser` 창이고, 비활성으로 열리며 세션 복원 목록에 넣지 않습니다. 에이전트 동작은 그 창의 활성 `WebContents`만 대상으로 합니다. OS 마우스나 키보드 이벤트는 보내지 않습니다.

포커스를 가져오는 경로는 `POST /v1/space/focus`뿐입니다.

## 제어 채널

브라우저가 127.0.0.1에만 HTTP 서버를 엽니다. 기본 포트는 9244이고, `--agent-browser-port`로 바꿉니다. 토큰은 32바이트이며 `~/.agent-browser/token`에 0600으로 기록됩니다. 포트는 같은 디렉터리의 `port`에 기록됩니다.

요청은 루프백 peer, Host가 `127.0.0.1`/`localhost`/`::1`, Origin 헤더 없음, Bearer 토큰 일치를 모두 통과해야 합니다. 토큰 비교는 상수 시간입니다. 상태 조회도 토큰이 필요합니다. CORS는 없습니다.

CDP는 프로세스 안에서만 씁니다. `Runtime.evaluate` 하나로 페이지 안 자바스크립트를 실행합니다. 외부 DevTools 포트는 열지 않습니다.

## 토큰을 아끼는 호출

CLI가 동작을 묶습니다. 페이지 안 동작(`click`, `type`, `press`, `select`, `scroll`, `eval`, `wait`, `snapshot`)은 내비게이션 사이의 한 덩어리로 `protocol/page_runtime.js`에 실려 한 번의 evaluate가 됩니다. `navigate`는 문서가 바뀌므로 브라우저 쪽에서 따로 처리합니다.

스냅샷은 접근성 역할과 짧은 이름의 텍스트입니다. 참조는 `e1`부터이고 다음 내비게이션 전까지만 유효합니다.

## Chrome 가져오기

Chromium 158의 외부 임포터에는 Chrome 타입과 쿠키 항목이 없습니다. 그래서 macOS Chrome 프로필을 직접 읽습니다.

- 북마크와 기록은 Keychain 없이 가져옵니다.
- 쿠키와 암호는 Keychain 항목 `Chrome Safe Storage` / 계정 `Chrome`으로 복호화합니다. 알고리즘은 Chrome macOS와 같습니다. 접두사 `v10`, PBKDF2-HMAC-SHA1(salt `saltysalt`, 1003회, 16바이트), AES-128-CBC, IV는 0x20 16바이트입니다.
- 쿠키 값 앞에 붙는 32바이트 SHA-256(host) 무결성 접두사는 떼어 냅니다.
- 파티션 키가 있는 쿠키(CHIPS)는 이번 마일스톤에서 건너뜁니다.
- 허용 URL은 `http`, `https`, `about:blank`입니다.

첫 실행 2초 뒤에, Chrome `Local State`가 있고 headless가 아니면 가져오기 여부를 묻습니다. `--agent-browser-no-import-prompt` 또는 `~/.agent-browser/import-prompted`가 있으면 묻지 않습니다.
