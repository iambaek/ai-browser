# 패치

기준은 Chromium **158.0.8127.108**, 커밋 `5ff9b21a37fbc784561076fb23670ae4694bb605`입니다. `scripts/apply.sh`가 `src/`에서 `patch -p1`으로 이 목록을 적용합니다. 새 파일은 패치가 아니라 `overlay/`에 있습니다.

| 패치 | 고치는 파일 | 하는 일 |
| --- | --- | --- |
| `0001-branding.patch` | `chrome/app/theme/chromium/BRANDING` | 제품 이름, 번들 ID `app.agentbrowser.desktop`, 크리에이터 코드 `AgBr` |
| `0002-product-name.patch` | `chrome/app/chromium_strings.grd` | 비 Chrome-for-Testing 제품 이름과 앱 메뉴 헤더 |
| `0003-mac-product-dir.patch` | `chrome/app/app-Info.plist` | `CrProductDirName` = `Agent Browser`. 사용자 데이터는 `~/Library/Application Support/Agent Browser` |
| `0004-startup-hook.patch` | `chrome/browser/chrome_browser_main.cc` | macOS 시작 시 `AgentBrowserExtraParts` 등록 |
| `0005-build-gn.patch` | `chrome/browser/BUILD.gn` | mac 소스, `frameworks =` 목록에 AppKit·Security 추가, sqlite·boringssl·bookmarks·sessions·extensions 의존성. `frameworks +=`는 쓰지 않음 (`source_set("core")`에 기본값이 없음) |

`chrome/VERSION`은 바꾸지 않습니다. `chrome://version`에는 Chromium 버전이 남고, 포크 버전은 저장소 루트의 `VERSION`과 `agent_browser::kForkVersion`에 있습니다.

Chromium 쪽이 이 줄을 옮기면 패치는 거부됩니다. 그때는 같은 커밋의 원본을 받아 문맥만 다시 맞추고, 동작은 그대로 둡니다.
