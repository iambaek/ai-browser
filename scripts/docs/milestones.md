# 마일스톤

## 1 — 이 저장소

- Chromium 158.0.8127.108 고정, macOS arm64 fetch / patch / gn / autoninja / .app 패키징
- 제품 이름 Agent Browser, 번들 ID `app.agentbrowser.desktop`, 데이터 디렉터리 분리
- 로컬 토큰 HTTP 채널, Agent Space 창, 페이지 안 자바스크립트 자동화
- Chrome 북마크, 기록, 암호, 쿠키 가져오기
- `cli/agent-browser`와 `/agent-browser` 스킬
- 기본 GN 인자는 공식 LTO를 끄고, 24GB 머신을 기준으로 ninja 작업을 6개로 제한

아이콘은 Chromium 기본 아이콘입니다. Widevine은 포함하지 않습니다.

## 2 — 코드는 있고, Mac 컴파일은 아직

엔진 스냅샷, Space별 프로필, 배치 호출, 확장 프로그램과 탭 가져오기, 스킬 설치, 아이콘, Widevine 플래그는 트리에 있습니다. 무엇을 실행했고 무엇을 컴파일하지 않았는지는 [features.md](features.md)에 적혀 있습니다.

## 3 — 아직 만들지 않음

- AppKit 쪽에서 포커스 격리가 `ShowInactive`만으로 부족할 때의 보강
- Agent Space 세션을 브라우저 재시작 뒤에도 유지
- HTTP 대신 Mojo 제어 채널
- Widevine, 확장 프로그램 가져오기, Windows/Linux
- 파티션 쿠키, 암호 메모, 패스키
- 트리 안 C++ 단위 테스트로 복호화 벡터 고정
- 앱 메뉴의 가져오기 항목
- 자체 아이콘
- 이 저장소를 실제 Mac에서 컴파일해 링크 오류를 닫기

Mac에서 컴파일하기 전까지 C++ API 적합성은 헤더 대조로만 확인했습니다. 어긋날 수 있는 지점은 README의 검증 절에 있습니다.
