# Dreamscapes account and licensing

The native Dreamscapes app temporarily defaults to
`DREAMSCAPES_ENABLE_LICENSE_VERIFICATION=OFF`. In this mode it does not start
a Society license check, display the license gate, or claim a verified grant.
Configure `build/` with `-DDREAMSCAPES_ENABLE_LICENSE_VERIFICATION=ON` and
rebuild and reinstall to restore the policy described below. Running processes
must be restarted to use a changed build.

## 현재 네이티브 계정 경로

검증 ON 구성에서 Dreamscapes는 동일 사용자의 로컬 채널과 iiAccountManager
`SocietySession`으로 기존 서명된 계정 허가를 비동기 확인한다. 확인 중이거나
확인에 실패하면 기존 프로젝트와 시작 화면을 열람할 수 있고, 생성·편집·저장·
내보내기·게시를 제한한다. 이후 활성 세션에 성공 판정이 도착하면 쓰기 권한을
복원하며, 후속 거부는 보존된 초안을 열람 전용으로 전환한다. 최초 900ms 기한이
지나도 활성 세션의 후속 결과는 반영한다. 기존 데몬 경로, 계정 자격증명 소유권과
로컬 계정 토큰 검증은 iiAccountManager와 Society가 담당한다.

이 구현은 아직 30일 체험판이나 최신 SOC-4 서명 응답의 만료·철회·7일 유예 판정을
소비하지 않는다. 따라서 계정 허가의 성공만으로 최신 유료 라이선스가 유효하다고
보장할 수 없고 Dreamscapes #13은 미해결이다. 검증 OFF에서는 라이선스 판정을
생성하지 않으며 이 경로로 열람 전용 상태를 적용하지 않는다. 실제 계정·갱신·데몬과
GUI 동작은 이번 자동 검사에서 실행하지 않았다. `--iisaccson-stdin`은 셸 초기화 전에
실행되므로 이 열람 전용 권한 경계가 아직 적용되지 않는다.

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

The native channel currently supports macOS and Linux; Windows and mobile need
platform-specific local transport before this flow can work there. A previously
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

## 작성·변경 기록

- 변경: Codex | 2026-12-11T12:48:26+09:00 | 검증 ON의 후속 판정과 미완료 SOC-4·체험판 한계 기록
- 변경: Codex | 2026-12-11T12:50:46+09:00 | 셸 초기화 전 에이전트 명령의 권한 공백 명시
