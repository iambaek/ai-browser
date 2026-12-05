# Agent Browser

코딩 에이전트가 쓰는 macOS 데스크톱 브라우저입니다. Chromium을 통째로 담지 않고, 고정한 안정 버전 위에 패치와 오버레이를 얹습니다. 일상적인 탐색은 사용자 창에서 하고, 에이전트는 포커스를 빼앗지 않는 별도 창(Agent Space)에서 동작합니다.

포크 버전은 0.2.0입니다. 기반 Chromium은 **158.0.8127.108** (`5ff9b21a37fbc784561076fb23670ae4694bb605`)입니다. 기능별 Done과 Partial은 [docs/features.md](docs/features.md)에 있습니다.

## 이 마일스톤에 있는 것

- 일반 Chromium과 같은 탐색. H.264/AAC는 켜 두었습니다. Widevine은 없습니다.
- Google Chrome 프로필 가져오기. 북마크, 기록, 암호, 쿠키. 첫 실행에 묻거나 CLI로 실행합니다.
- Agent Space. 같은 로그인 상태를 쓰는 별도 창이고, 비활성으로 열리며 사용자 탭을 건드리지 않습니다.
- 로컬 제어 채널. 127.0.0.1만 수신하고 토큰이 있어야 합니다. 외부 DevTools 포트는 열지 않습니다.
- `cli/agent-browser`와 `skills/agent-browser/SKILL.md`. `batch` 한 번이 snapshot, fill, click, wait, navigate, capture를 보냅니다. 참조는 `@1` 형식입니다.
- Space는 프로필마다 따로 만들고, 만들 때 사용자 쿠키 복사를 시작합니다. `space list`와 `space close`가 있습니다.
- 첫 실행과 `cli/agent-browser install-skill`은 Cursor, Claude Code, Codex에 스킬을 복사합니다.

나중으로 미룬 항목은 [docs/milestones.md](docs/milestones.md)에 있습니다. 구조는 [docs/architecture.md](docs/architecture.md), HTTP 경로는 [docs/control-api.md](docs/control-api.md)입니다.

## macOS에서 빌드하기

빌드 머신은 Apple Silicon Mac입니다. 배포 대상은 macOS 13 이상이고, 컴파일에 쓰는 SDK는 이 Chromium 리비전이 공식 빌드에 지정한 **macOS 27.0 (빌드 26A425)** 입니다. Xcode 27이 그 SDK를 포함하며, Xcode 27은 arm64 전용입니다. 명령줄 도구만으로는 부족합니다.

```bash
sudo xcode-select -s /Applications/Xcode.app
sudo xcodebuild -license accept
```

| 자원 | 기준 |
| --- | --- |
| RAM | 24GB를 기준으로 잡았습니다. 16GB 미만이면 사전 검사가 실패합니다. |
| 디스크 | 150GB 여유를 권합니다. 200GB면 더 편합니다. 120GB 미만이면 실패합니다. |
| 받는 시간 | 소스와 의존성 동기화에 대략 30–90분. 측정값이 아니라 이 크기에서의 예상입니다. |
| 빌드 시간 | M5 Pro, 릴리스 인자, 작업 6개 기준으로 대략 2–5시간. 공식 LTO 인자는 더 걸리고 24GB에서는 링크 중 죽을 수 있습니다. |

`proprietary_codecs=true`는 Chromium에 이미 있는 H.264/AAC 경로를 켭니다. 이 코덱이 들어간 빌드를 배포하려면 특허 라이선스가 필요할 수 있습니다.

저장소를 받은 뒤:

```bash
bash scripts/check-prereqs.sh
AGENT_BROWSER_FETCH_YES=1 bash scripts/fetch.sh
bash scripts/apply.sh
bash scripts/configure.sh
AGENT_BROWSER_JOBS=6 bash scripts/build.sh
bash scripts/package-macos.sh
```

한 번에 가려면 `bash scripts/build-macos.sh` 입니다. 확인 없이 받으려면 `AGENT_BROWSER_FETCH_YES=1`이 필요합니다.

공식 스타일 인자가 필요하면 `AGENT_BROWSER_GN_ARGS=macos-arm64-official.gn bash scripts/configure.sh` 입니다. 이 파일은 `is_official_build=true`와 `chrome_pgo_phase=0`을 켭니다. 메모리 여유가 24GB뿐이면 기본 파일 `build/args/macos-arm64.gn`을 쓰세요. 그 파일은 최적화된 릴리스이고 LTO는 꺼져 있습니다.

Widevine 컴파일 훅은 `AGENT_BROWSER_GN_ARGS=macos-arm64-widevine.gn` 입니다. CDM 바이너리는 들어 있지 않습니다. 아이콘은 `branding/product_logo_128.png`이고, 빌드 트리에 넣는 방법은 `branding/README.md`에 있습니다.

결과물은 `dist/` 아래 `.app`입니다.

```bash
open "dist/Agent Browser.app"
```

사용자 데이터는 `~/Library/Application Support/Agent Browser`입니다. 제어 파일은 `~/.agent-browser/token`과 `~/.agent-browser/port`입니다. 디렉터리는 0700, 토큰 파일은 0600입니다.

체크아웃은 `.chromium/`입니다. 지우고 다시 받으려면 그 디렉터리를 지운 뒤 `fetch.sh`를 다시 실행합니다.

## CLI와 스킬

```bash
cli/agent-browser status
cli/agent-browser space open --url https://example.com
cli/agent-browser batch actions.json
cli/agent-browser space focus
cli/agent-browser import-chrome --profile Default
```

`--host`는 `127.0.0.1`, `localhost`, `::1`만 허용합니다. 종료 코드 0은 성공, 1은 사용법이나 실행 오류, 2는 브라우저에 연결되지 않음, 3은 토큰 거부입니다.

스킬을 에이전트가 읽게 하려면 이 디렉터리를 복사합니다.

```bash
mkdir -p ~/.cursor/skills ~/.claude/skills
cp -R skills/agent-browser ~/.cursor/skills/agent-browser
cp -R skills/agent-browser ~/.claude/skills/agent-browser
```

슬래시 명령 초안은 `commands/agent-browser.md`입니다.

## 보안

제어 서버는 루프백만 바인딩합니다. Host가 로컬이 아니거나 Origin 헤더가 있으면 거절합니다. 토큰은 로그에 찍지 않습니다. 클릭과 입력은 페이지 DOM 이벤트입니다. 사용자 포인터나 키 입력을 가로채지 않습니다. 토큰 파일을 프롬프트나 다른 기기로 복사하지 마세요.

## 이 환경에서 확인한 것

Linux에서 Chromium 전체를 받지 않았습니다. `bash scripts/verify.sh`가 다음을 확인합니다.

- 셸 스크립트 `bash -n`, 가능하면 shellcheck
- 사전 검사가 macOS가 아니면 실패하는지
- CLI 묶음 계획, 가짜 제어 서버에 대한 토큰 거부, 내비게이션 사이 동작을 evaluate 한 번으로 접는지
- 페이지 런타임의 참조와 클릭, Chrome macOS 복호화 벡터
- 고정 커밋에서 패치 대상 5개 파일만 받아 `patch --dry-run`과 `apply.sh` 재적용 건너뛰기

Mac에서 아직 컴파일하지 않았습니다. 헤더와 어긋나면 다음이 먼저 깨질 수 있습니다.

- `BookmarkModel`의 `AddURL` / `AddFolder` 인자, `CookieAccessResult::status.IsInclude`
- `base::Thread`의 IO 펌프 옵션, traffic annotation 플러그인
- 가져오기 도중 종료하면 워커가 잡은 `Profile*`가 무효가 됩니다
- `gn`의 `frameworks +=`가 해당 타깃에서 처음 쓰일 때의 처리

아이콘, 메뉴 항목, Widevine, 파티션 쿠키는 마일스톤 2입니다.
