# Native Home workspace composition

## 현재 배포 대상 홈

실제 앱은 [선택된 Dreamscapes 홈 시안](https://www.figma.com/design/bn8O4AHKr1X9DWnhR1TgEy/Dreamscapes?node-id=1956-4075)을 기준으로 `NativeHomeLanding.lvui`와 `HomeLandingModel`을 사용한다. 기존 네이티브 타이틀바와 사이드바, 생성 입력기 및 문서 에디터는 유지한다. 생성 입력 아래에 최신 완료 결과 하나를 큰 미리보기와 사용 가능한 정보로 표시하고, 그 아래 최근 생성과 최근 파일을 각각 가로 카드 행으로 배치한다. 강조한 결과는 최근 생성 행에서 제외한다. 전체 콘텐츠는 세로로 스크롤하며 창이 좁아지면 강조 영역은 위아래로 바뀌고 각 행의 카드 수가 줄어든다. 전체 목록은 각 행의 `View all`로 연다. 파일 열기와 새 캔버스 동작도 기존 셸에 연결한다.

앱의 기본 진입과 Home 복귀는 같은 화면을 사용한다. 시안에 없는 상단 `Workspace` 행을 두지 않고 생성 입력기를 콘텐츠의 첫 영역에 둔다. 그 아래 `Latest generation` 제목과 전체 이력 버튼, LVUI 캔버스 색상의 대표 결과 패널, `Recently generated`와 `Recent files` 순서로 배치한다. 대표 패널은 이미지와 상세 정보를 나란히 보여 주며 좁은 창에서는 세로로 쌓는다. 기준 콘텐츠 폭 1,248에서 대표 이미지는 610 × 378, 각 최근 항목 카드는 300 × 290 논리 단위이다. 여백과 배경색은 LVUI 토큰을 사용한다. 새 캔버스는 사이드바에서 열고 외부 파일 열기는 최근 파일 영역의 버튼에서 실행한다.

최근 항목과 미리보기는 Society 공급자에서 받으며 시안의 예시 데이터는 사용하지 않는다. 홈 뷰모델은 공급자의 최신순 스냅샷과 기존 파일·생성 뷰모델의 토큰을 투영하고, 각 클릭은 현재 토큰을 다시 확인하여 기존 파일 열기 또는 생성 결과 검토 경로로 전달한다. 이력에서 첫 번째로 확인된 로컬 PNG에 대해 백그라운드 작업이 크기와 PNG 청크 체크섬을 검증하고 `Dreamscapes.Parameters` 메타데이터를 읽는다. 실제로 존재하는 프롬프트, 모델 식별자, 해상도, 확인된 시드와 날짜만 표시하며 원격 파일을 이 목적으로 내려받지 않는다. 정보가 없거나 손상되면 임의로 채우지 않는다.

대표 결과의 모델, 해상도, 종횡비, 시드와 날짜는 각각 별도 항목으로 표시한다. 종횡비는 유효한 정수 해상도에서만 계산한다. Society가 제공하는 `dateText`는 파일의 마지막 수정일이므로 `Modified`로 표시하며, 시안의 생성 시각이나 완료 시각으로 해석하지 않는다. 대표 결과가 없으면 빈 상태를 표시한다.

`Use basic settings`는 현재 모델 목록과 홈 생성 입력기가 표현할 수 있는 저장 설정을 확인한 경우에만 활성화한다. 모델, 프롬프트, 제외 프롬프트, 이미지 비율과 크기, 수량 및 시드를 홈 입력으로 복원한다. 고급 생성 파라미터의 복원은 이 버튼의 계약에 포함하지 않는다.

2026-12-11 macOS arm64에서 기존 `build/` 전체 CMake 빌드와 창 없는 자동 회귀 검사 171건이 통과했다. 홈 모델 검사는 기준 크기, 유효하지 않은 메타데이터와 상태 복원을 확인하며, 위젯 검사는 실제 셸의 영역 순서, 대표 패널과 상세 항목, 이력 탐색, 좁은 창과 빈 상태를 확인한다. 실제 창 표시 또는 시스템 클립보드를 사용하는 검사 4건과 앱 직접 실행, 실제 생성 및 서비스 환경 검증은 수행하지 않았다.

2026-12-10 검증에서는 macOS arm64의 기존 `build/` 전체 CMake 빌드가 통과했다. LVUI 간격 전달을 최종 정리하기 전 창을 띄우지 않는 자동 회귀 검사 171건이 통과했고, 최종 코드에서는 홈·이력·셸과 비디오 검토 관련 7건을 재검증해 모두 통과했다. 최종 전체 재검사에서는 다른 작업과 저장 장치를 공유하는 동안 비디오 검토 검사 하나가 90초 제한을 넘겨 실행을 중단했으며, 해당 검사는 별도 재실행에서 통과했다. 실제 창 표시 및 시스템 클립보드를 사용하는 4건은 실행하지 않았다. iiSDKBuilder 컴파일 전용 모드는 Mach-O 산출물 검증에 성공했다. 기본 패키징 모드는 기존 정적 SDK 연결을 감지해 실패했으며, 이 작업에서 SDK 링크 방식을 바꾸거나 패키지를 배포하지 않았다. 앱 직접 실행, 실제 생성 및 서비스 환경 검증은 수행하지 않았다.

## 이전 홈 구성 기록

다음 내용은 이전 홈 조합과 그 검증 이력이다. 현재 배포 진입점의 레이아웃은 위의 현재 홈 계약을 따른다.

The native Home workspace follows Dreamscapes Figma `1467:4554` and the
existing `DesktopHome.qml` behavior. The sidebar, recent files, selected file,
queue, recent generations and generation composer are independently supplied
native view sources. A source is required for every region: missing or failed
content must not silently turn into an empty production panel. The application
adapter owns live data, translation, navigation, file commands and generation;
the workspace owns only layout and presentation state.

The sidebar is 181 points wide with 165-point rows and dividers. Below a
window width of 700 points it switches to 48 points with 32-point icon rows.
The content viewport scrolls. At a viewport width of 1040 or more the file and
session panels are placed in two columns; otherwise they stack vertically.
The 12 or 16 point content inset, 12 point gaps, 360 point minimum file-panel
height and 160 point session panels follow the existing layout. Caller-supplied
composer height participates in the file-panel height calculation. Resizing
must not modify files or submit a generation. Header and footer content and
actions are supplied by the application rather than example data from Figma.

The LVUI workspace composes the existing native views through iiGUI NativeView.
Until LVUI supplies a responsive grid, a small C++ layout backend moves the
two already-mounted child views instead of destroying them at a breakpoint.
It does not draw or style the controls. This retains the native collection's
scroll position and focus while resizing, independently of document state.
The LVUI view passes `Metric.space12` and `Metric.space16` to that layout
backend; the application does not define its own spacing tokens.
The enclosing view requires an actual composer source instead of substituting
an empty one. A headless widget test mounts the real native panels, exercises
commands and resizing, and checks the compact sidebar tooltip's geometry and
clip. It also verifies that a failed replacement preserves the prior workspace
and that retirement releases the model. A separate headless test mounts the
real LVUI composer with the other native panels, checks prompt focus and
workspace height across a resize, and sends a command to an isolated draft
handler. It does not open the application or run generation.

The native application shell mounts this composition for the Home route.
`Dreamscapes.NativeViewApp` exercises Home's expanded and compact sidebar
through the shell viewport and clicks a compact row with iiGUI pointer input.
Installed-app checks exercise the same sequence in the native window host.

When the composer reports a new natural height during a Home resize, the
workspace retains the latest height and recalculates after the active layout
publication. A resize must not discard that height or trigger generation.
The composer-to-workspace binding observes the panel's measured height and
retains no generation or file ownership. Retiring the binding stops future
layout updates; it does not close either model or cancel work.

The recent-file and recent-generation views may use separate preview resolvers:
their session adapters generate different lazy preview identifiers. The
selected-file preview continues to use the common resolver. If a specialized
resolver is not supplied, that view falls back to the common one.

The Home content adapter reads the active generation controller's Society
mirror and applies the same history projection as the existing Home. It keeps
recent-file selection, filtering, result focus and multi-selection as view
state across mirror updates. Removing a selected file reconciles the selection
to the next available entry and updates the selected-file panel. It passes the
original Society value to the existing open/edit commands, and View all uses
the existing storage navigation. Changing or destroying the active controller
must detach the old mirror; retiring the adapter must detach its commands.
Mirror notifications do not request storage refreshes or run generation.
The adapter is tested with an isolated `GenerationController` and Society
mirror, including reentrant notifications, controller replacement and
retirement. A headless LVUI workspace test combines that adapter with the
existing generation draft, checks thumbnails and file selection, and follows
the existing View all and submit signals. It tests pointer selection after
resizing and scrolling. It does not run an inference job or launch the app.
The nested collection input fix is in iiGUI's shared
`CollectionWidgetNavigation` header; builds must use a version containing it.

The old `HomeContentRow`, `HomePromptStarters` and `GenerationHistory` QML
definitions had no remaining application references and are no longer bundled.
The active recent-file, selected-file and recent-generation paths are distinct
views and remain present while the application transition is in progress.

The product Home session composes the real generation draft, Society content,
queue, reference picker and native workspace into a single retained source.
It forwards submission and advanced settings to the existing workspace
controller, routes the active generation controller's complete submitted job
batch to the existing review navigation, and disconnects the previous
controller on replacement. It exposes file and new-canvas commands, and uses
caller-provided navigation, translations, artwork and host file dialog. View resizing and
content synchronization must never submit generation. The product session is
not the application entrypoint until the other routes and window controls have
equivalent native views.

`Dreamscapes.NativeHomeProductSession` exercises that composition with a
temporary Society store, a fake model fixture and a paused generation queue.
It verifies multi-job submission, review navigation and controller replacement
without executing model inference or launching the application. Its iiGUI
widget tree also checks that the same session presents the selected Society
file and accepts the attachment and queue commands.

---
수정: Codex (GPT-6) · 2026-12-10 21:25 KST · 이미지 중심 홈 구현과 검증 범위 기록

수정: Codex (GPT-6) · 2026-12-10 21:42 KST · 최종 회귀 검사 범위와 재검증 결과 명확화

수정: Codex (GPT-6) · 2026-12-11 19:32 KST · 진입 홈의 시안 배치와 수정일 의미 및 검증 결과 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-10T21:25:13+09:00 | 이미지 중심 홈 구현과 검증 범위 기록
- 변경: Codex | 2026-12-10T21:42:06+09:00 | 최종 회귀 검사 범위와 재검증 결과 명확화
- 변경: Codex | 2026-12-11T19:32:19+09:00 | 진입 홈의 시안 배치와 수정일 의미 및 검증 결과 기록
