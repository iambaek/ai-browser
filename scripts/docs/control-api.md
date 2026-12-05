# 로컬 제어 API

기준 주소는 `http://127.0.0.1:<port>`입니다. 모든 경로에 `Authorization: Bearer <token>`이 필요합니다. 본문 상한은 2MB입니다. 응답은 JSON입니다.

| 메서드 | 경로 | 본문 | 결과 |
| --- | --- | --- | --- |
| GET | `/v1/status` | 없음 | 제품 정보와 Space가 열려 있는지 |
| POST | `/v1/space/open` | `{ "url"? }` | 비활성 Space 창. 이미 있으면 다시 열지 않음 |
| POST | `/v1/space/focus` | `{}` | 창을 앞으로 가져옴 |
| POST | `/v1/navigate` | `{ "url" }` | Space의 활성 탭 이동 |
| POST | `/v1/eval` | `{ "expression" }` | 그 탭에서 표현식 실행. 45초 제한 |
| GET | `/v1/spaces` | 없음 | Space 목록 |
| POST | `/v1/spaces` | `{ "url"? }` | 새 프로필과 비활성 창. 사용자 쿠키 복사를 시작 |
| POST | `/v1/spaces/close` | `{ "id" }` | 그 Space 창을 닫음 |
| POST | `/v1/spaces/focus` | `{ "id"? }` | 창을 앞으로 가져옴 |
| POST | `/v1/snapshot` | `{ "space"? }` | 엔진 시맨틱 스냅샷. 참조는 `@N` |
| POST | `/v1/batch` | `{ "space"?, "actions" }` | snapshot, fill, click, wait, navigate, capture를 한 요청으로 |
| POST | `/v1/import/chrome` | `{ "profile"? }` | 북마크, 기록, 암호, 쿠키, 확장, 마지막 세션의 탭과 탭 그룹 |

상태 코드: 200 성공, 400 잘못된 JSON이나 가져오기 실패, 401 인증, 403 루프백이 아님, 404 경로 없음, 405 메서드 불일치, 409 Space가 닫힘, 503 종료 중.

일괄 실행 경로는 없습니다. CLI가 여러 동작을 하나의 `/v1/eval`로 접습니다.

토큰과 포트 파일:

```text
~/.agent-browser/token
~/.agent-browser/port
```

디렉터리는 0700, 토큰 파일은 0600입니다.
