# Dreamscapes account and licensing

현재 네이티브 앱 소스는 `DREAMSCAPES_ENABLE_LICENSE_VERIFICATION=ON`으로 빌드하면
Society의 SOC-4 서명 판정과 계정에 동기화된 30일 체험판을 확인한다. 기본 빌드 설정은
`OFF`이다. 검증이 켜진 상태에서 유효한 유료 권한이나 체험 기간이 없으면 기존 화면은 열람 전용이며,
권한이 다시 유효해지면 열려 있는 세션에서 쓰기를 복구한다.

열람 전용 알림의 계정 이동, 계정 화면의 Society·공식 가격 페이지 버튼, 체험 남은
일수와 재검증 안내 및 이번 자동 검사 범위는 [네이티브 라이선스 안내](NativeLicenseOverlay.md)를
따른다. 가격 페이지의 실제 판매 상태와 실계정 구매는 이번에 검증하지 않았다.

## 현재 네이티브 계정 경로

Dreamscapes는 동일 사용자 로컬 채널의 iiAccountManager `SocietySession`으로
Society 데몬에 비동기 확인을 요청하고, 전달받은 SOC-4 토큰의 서명·기기·제품·배포판·
실제 앱 버전과 유효기간을 검사한다. 연간 권한은 서명된 결제 기한부터 제한되며
7일 재검증 유예가 그 기한을 늘리지 않는다. 서버가 서명한 `past_due` 재결제 상태는
기존 정책대로 유효하게 처리한다. 만료·폐기·검증 불가 시 생성·편집·저장·내보내기를
제한하고 프로젝트 열람은 유지한다. `--iisaccson-stdin`의 생성 요청도 같은 판정을 쓴다.

서버는 같은 계정·제품·메이저 버전에 하나의 체험 종료 시각을 유지한다. 첫 유효
계정 확인에서 시작한 30일 뒤가 기본 만료이며, 기존 로컬 체험 기록이 더 이르면 그
시각을 채택한다. 종료 상태는 되돌릴 수 없고 다른 계정에 결합된 기록은 가져오지 않는다.
Dreamscapes는 SOC-4 응답의 서명된 계정 주체·메이저 버전·만료·종료 상태를 다시
검증한다. 새 기기에는 최초의 유효한 계정 증명이 필요하며, 먼저 오프라인이면 열람
전용이다. 확인된 증명의 수명은 최장 7일이지만 체험 만료를 넘기지 않으며 계정 세션과
로컬 증명 상태 때문에 더 일찍 제한될 수 있다.

한 기기에만 남아 있던 과거 기록이 나중에 서버에 이관되면 다음 확인부터 모든 기기가
더 이른 만료를 따른다. 이관 전에 발급된 증명을 쓰는 오프라인 기기는 그 증명의 남은
수명 또는 기존 만료 중 이른 시각까지 변경을 알 수 없다. 계정 서버와 클라이언트의 변경은
소스에 반영했으며 운영 서비스나 설치본에는 배포하지 않았다.

iOS와 Android에는 이 Society 데몬의 제품 검증 중개 경로가 없으므로 체험 시작과 계정
동기화가 완성되지 않았다. Android의 현재 iiAccountManager 기본 보안 저장소도 미지원이다.
모바일에서는 검증 불가 시 열람 전용이며, 모든 플랫폼에서의 사용 가능성을 뜻하지 않는다.

Windows Store판의 실제 PFN이 미정이므로 Society의
`SOCIETY_DREAMSCAPES_STORE_PACKAGE_FAMILY`에 확정값을 넣기 전에는 Store판 유료
검증을 완결할 수 없다. 현재 앱 버전 0.3.3은 1.x 라이선스 범위 밖이다. 자동 검사는
가짜 시계·서명과 작업자를 사용했으며 실제 설치본, 계정, 갱신, 데몬, GUI 또는 운영
서비스를 실행하지 않았다.

## 2026-12-12 자동 검증

macOS arm64에서 iiSDKBuilder의 Dreamscapes 앱과 Society 앱·데몬 컴파일 및 링크가
통과했다. 계정·라이선스 SDK, Society 검증, Dreamscapes 라이선스 정책·시작·문서
읽기 전용·셸 검사가 통과했으며 계정 서버의 합성 장부 및 HTTP 전달 검사와 서비스
프로덕션 빌드도 통과했다. 셸 검사는 주입된 체험·만료·갱신 판정을 사용한다. 이 셸 검사는 표시할 창이나 운영 계정을 사용하지 않는다.
기존 `Dreamscapes.NativeViewApp` 통합 검사는 다른 작업의 제거 대상 소셜 게시 화면이
목록에 남아 있다는 오류로 라이선스 검사 부분에 도달하기 전에 실패했다. 설치용 패키징도
서명 정규화 후 서로 다른 `libLVUINative.dylib` 사본이 발견되어 실패했다. 따라서 전체
회귀 검사와 설치·배포가 성공한 것으로 취급하지 않는다.

## 이전 전체 차단 경로의 기록

아래는 이전 전체 차단 화면 및 당시 테스트의 기록이며 현재 앱의 기본 경로가 아니다.

The macOS and Windows source configurations select iiLicenseManager's LVUI license gate
and its independent `iiLicenseManager::Presentation` model. Dreamscapes
provides the existing account decision and the Society-open command. It does
not provide a retry command because a completed decision is fixed until the
next launch; the LVUI retry control is therefore disabled and explains that
the app must be restarted. If the external native host cannot be mounted, the
isolated legacy QML view remains as a fallback. That view is embedded from
`DREAMSCAPES_LICENSEMANAGER_VIEWS_DIR` at build time, first looking under
`src/Legacy/qml` or the installed `share/iiLicenseManager/legacy/qml` directory.
The Windows presenter is source-level integration; its product build and
window/input behavior have not been verified on Windows. `Dreamscapes.LicenseEntry` covers checking, denial and
grant states. `Dreamscapes.LicenseEntrySociety`
checks the actual account-to-window binding when Society is unavailable and
rejects a tampered response before a signed grant through a local fixture broker,
then verifies that the authorized workspace remains open for the current run.
The GUI entry fixtures use temporary containers rather than the user's shared
storage. A separate signed-token fixture also checks the account policy.

In that historical implementation the native channel supported macOS and Linux;
Windows and mobile had no platform-specific local transport. A previously
saved direct-browser Dreamscapes credential is no longer read by this account
model, but is not automatically deleted by this change. Network revocation and
durable removal of Society's own session remain Society's responsibility.

The `Dreamscapes.SocietyAccount` fixture checks a signed local grant, denial,
tampered token, unavailable service and retention after token expiry. A registered URL-handler fixture
checks the Society-open command without launching the user's application. This
is not evidence of a production account, installed app, successful paid
activation, shutdown responsiveness or cross-platform operation.

The independent presentation package, generated LVUI view and Dreamscapes
bridge were also checked with a fake paint device and an offscreen presenter.
Those tests do not start the installed application or establish production
license service or visible-window behavior.

On 2026-11-15 the macOS Dreamscapes target and its app bundle built with the
independent presentation package. The global `CPATH` selected an older
iiLocalDiffusion header ahead of the configured package, so the build was run
with global C/C++ include-path variables removed and the affected application
object was recompiled. The final executable refers to the presentation library
and no longer directly refers to the old license-client library. This was a
build-tree artifact, not an installation or an application launch.
A second work session also built the same app bundle during the final rebuild;
after that build finished, the executable and bundled library were inspected:
the executable refers to the presentation library, the C API symbols are
present, and a strict deep code-signature verification passed. This inspection
does not establish visible-window or license-service behavior. The subsequently
added C model-lease API was verified in a separate SDK staging package; this
bundle has not been rebuilt to include that later C API revision.

---
수정: Codex (GPT-6) · 2026-12-11 12:48 KST · 현재 열람 전용 계정 경로와 과거 차단 기록 구분
수정: Codex (GPT-6) · 2026-12-11 12:50 KST · 독립 에이전트 명령의 권한 공백 기록
수정: Codex (GPT-6) · 2026-12-12 10:14 KST · Dreamscapes 체험·만료 판정과 검증 범위 반영
수정: Codex (GPT-6) · 2026-12-12 10:28 KST · 자동 검증과 패키징 제한 기록

수정: Codex (GPT-6) · 2026-12-12 11:16 KST · 계정별 체험 이력 동기화와 검증 범위 반영
수정: Codex (GPT-6) · 2026-12-13 10:02 KST · 검증 기본값과 현재 라이선스 안내 문서 연결

## 작성·변경 기록

- 변경: Codex | 2026-12-11T12:48:26+09:00 | 검증 ON의 후속 판정과 미완료 SOC-4·체험판 한계 기록
- 변경: Codex | 2026-12-11T12:50:46+09:00 | 셸 초기화 전 에이전트 명령의 권한 공백 명시
- 변경: Codex | 2026-12-12T10:14:50+09:00 | Dreamscapes 체험·만료 판정과 검증 범위 반영
- 변경: Codex | 2026-12-12T10:28:38+09:00 | 라이선스 자동 검사와 미완료 통합 검사·패키징 결과 기록
- 변경: Codex | 2026-12-12T11:16:41+09:00 | 계정별 체험 이력 동기화와 검증 범위 반영
- 변경: Codex | 2026-12-13T10:02:32+09:00 | 검증 기본값과 현재 라이선스 안내 문서 연결
