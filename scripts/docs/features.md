# 기능 대조

기준은 [lite.ego.app/ko](https://lite.ego.app/ko)에 공개된 기능 목록입니다. 제품 이름, 로고, 문구는 가져오지 않았습니다. 상태는 이 저장소의 코드 기준이고, macOS에서 Chromium을 컴파일하거나 실행한 결과는 아닙니다.

| 기능 | 상태 | 설명 |
| --- | --- | --- |
| 일상적인 Chromium 탐색 | Partial | 패치와 릴리스 GN 인자는 준비됨. 이 환경에서는 컴파일하지 않음 |
| 로컬 데이터, 로컬 제어 | Done | 127.0.0.1과 토큰. Linux에서 호스트 거부, 토큰 거부, 파일 모드를 테스트함 |
| Chrome 북마크, 기록, 암호, 쿠키 | Partial | 가져오기 코드가 있음. macOS Keychain과 실제 DB는 여기서 실행하지 않음. CHIPS는 건너뜀 |
| Chrome 확장 프로그램 | Partial | 켜진 확장을 unpacked로 로드하는 코드. 컴포넌트 확장은 제외. 컴파일과 실제 로드는 안 함 |
| 열린 탭과 탭 그룹 | Partial | 마지막 세션 파일을 `RestoreSessionFromCommands`로 읽도록 작성. 암호화된 세션은 경고 후 건너뜀. 컴파일하지 않음 |
| 로그인 상태를 Space가 물려받음 | Partial | Space를 만들 때 사용자 프로필 쿠키 복사를 시작함. 이후 쿠키 저장소는 갈라짐. 실시간 동기화는 없음 |
| 여러 Space, 각각 다른 프로필 | Partial | `space open`, `space list`, `space close`. 창은 비활성으로 만들고 macOS에서 `preventWindowOrdering`을 호출. AppKit 동작은 실기기에서 확인하지 않음 |
| 사용자 탭과 포커스를 빼앗지 않음 | Partial | 자동화는 Space 창만 대상으로 함. OS 입력은 보내지 않음. 포커스 격리는 컴파일 후 확인이 필요 |
| 엔진 시맨틱 스냅샷, `@N`, shadow, 교차 출처 frame | Partial | 브라우저는 `DOM.getDocument` pierce와 `RequestAXTreeSnapshot(kAll)`로 트리를 만듦. 닫힌 shadow와 교차 출처 frame의 줄 형식은 Linux에서 `protocol/semantic_snapshot.js`로 고정함. Chromium 안에서의 수집은 컴파일하지 않음 |
| snapshot, fill, click, wait, navigate, capture를 한 번에 | Done | CLI `batch`는 HTTP 요청 하나. Linux 테스트가 여섯 동작을 한 본문으로 보내는지 확인 |
| 에이전트 스킬 온보딩 | Done | `install-skill`이 Cursor, Claude Code, Codex 경로에 스킬과 `/agent-browser`를 복사. 첫 실행 코드도 같은 경로를 씀. 브라우저 프로세스 안에서의 첫 실행은 실행하지 않음 |
| 자체 아이콘 | Partial | `branding/product_logo_128.png`와 오버레이 복사본. `.icns` 변환과 앱 번들 반영은 Mac에서 |
| Widevine | Partial | `build/args/macos-arm64-widevine.gn`만 있음. CDM은 포함하지 않음 |
| CAPTCHA가 줄어든다는 효과 | Partial | 실제 Chrome 쿠키를 쓰는 것이 전부. 별도의 우회 기능은 없음 |

컴파일 전에 깨질 수 있는 지점은 `RequestAXTreeSnapshot` 시그니처, `CanonicalCookie::SecureAttribute`, `TabStripModel::AddToNewGroup`, `gfx::NativeWindow::GetNativeNSWindow`, 세션 파일 암호화입니다.
