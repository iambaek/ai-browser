# 아이콘

`product_logo_128.png`는 Agent Browser용으로 만든 표식입니다. 다른 제품의 로고를 쓰지 않습니다.

`scripts/apply.sh`가 `overlay/`만 복사하므로, 이 파일은 테마 경로로 한 번 더 복사해야 빌드에 들어갑니다.

```bash
cp branding/product_logo_128.png \
  .chromium/src/chrome/app/theme/chromium/product_logo_128.png
```

macOS `.icns`는 Xcode가 있는 머신에서 만듭니다.

```bash
mkdir -p icon.iconset
sips -z 128 128 branding/product_logo_128.png --out icon.iconset/icon_128x128.png
iconutil -c icns icon.iconset -o AppIcon.icns
```

Widevine을 컴파일에 포함하려면 `AGENT_BROWSER_GN_ARGS=macos-arm64-widevine.gn`을 씁니다. CDM 바이너리는 이 저장소에 없습니다. 서명된 컴포넌트가 없으면 재생은 되지 않습니다.
