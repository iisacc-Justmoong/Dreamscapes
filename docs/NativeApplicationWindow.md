# Native application window migration

The native app's `--iisaccson-stdin` command sends a user-provided prompt to the
same-user Society daemon, waits for the resident-model readiness event, and
returns its terminal JSON response. It starts no window and does not load model
weights in the app. The app's existing GUI starts normally without this option.
The desktop package includes the native client library; the Society service and
its resident model retain their own process lifetime.

Dreamscapes is moving from a QML-owned application window to LVUI views hosted
by iiGUI. The window boundary must not require a `QWindow`, `QQuickItem`, or
QML engine: it accepts a native widget factory and retains its resources until
the window closes. The product supplies its real view models and commands to
that factory; the window does not invent or persist application state.

## Window and event-loop contract

The application shell includes the Figma title bar above every workspace. Its
LVUI controls contain an Agent draft, notifications, and an account entry. The
native macOS window retains its system window controls and reserves their
space; a custom draggable surface occupies the remaining leading area. Other
desktop hosts retain their system window frame. The title bar is part of the
shell, so navigation and license state changes cannot remove it. The Agent
draft is editable; this layout does not submit it to an agent service. The
notification control remains disabled until a notification service is connected.
The account entry opens Account preferences. Headless widget tests cover the
shared layout, navigation, drag input, and narrow-window draft sizing.

The application attaches its iiGUI window to an iiSDKCore Application. Core owns
the event loop, common worker pool, stop signal and attachment lifecycle. The native
application lifecycle registers named stop handlers on its owner thread and executes
all of them once in order, even if one fails; late registration and reentry fail.
Generation, publication and audio use separate Core serial queues; preferences use
a dedicated Core worker. Core joins work before window resources are deactivated.

Window operations and callbacks belong to the creating thread. The content
factory runs once after the host opens and may use the host's UI event loop.
Its LVUI widget tree and retained services survive through the deferred close
callback. A failed factory reports its original and nested error and closes the
incomplete window. Layout size notifications can arrive during selected-file
publication without reentering the file state. Closing can be vetoed by the
existing unsaved-work policy; never destroy a host during an iiGUI callback.

`chooseFile` forwards file-dialog options and completion to the live iiGUI host
on the window's owner thread. A closed or unopened window rejects the request;
unsupported hosts return their own error. A headless boundary test checks those
state and thread rules without opening a window or a system dialog.

## Scope and verification

The default application builds LVUI and iiGUI views without Qt, QML or LVRS.
The retired Qt application entry point and Qt lifecycle implementations are removed.
This change does not establish former-UI parity: editor, publishing authorization,
accessibility and mobile behavior still need independent verification.

The Core runtime and lifecycle tests exercise normal and failed drivers, ordered
cleanup, callback failures, cancellation, preference writes and post-stop rejection.
The native Core window test checks the borrowed event loop, open and close on
macOS; other platforms and the installed application need separate verification.
The selected-file test covers layout notification during state publication.
External-host tests cover mounting, close veto and lifetime. Tests do not run models
or modify Society. The binary check rejects Qt dependencies throughout the link graph.

`Dreamscapes.NativeHomeQueueWindow` also connects this window to the product's
real generation and workspace session through `NativeHomeQueueSession`. It
uses an isolated Society fixture and a paused generation queue, checks that
live queued-job counts reach the LVUI widgets, and activates the existing
review navigation. The current controllers in that integration remain
Qt-based; the test does not instantiate a QML or Qt view.

## Society 업데이트 실행 잠금

macOS 앱 진입점은 운영체제 실행 파일 경로로 앱 번들을 확인하고, 비공개 사용자 설치인 경우
iiUpdateManager의 공유 실행 잠금을 앱 작업이 끝날 때까지 보유한다. 작업 기록이 남았거나
잠금을 얻지 못하면 앱 작업을 시작하지 않고 Society의 복구를 안내한다. 빌드된 번들의
서명된 `IISaccSocietyUpdateGate` 표식은 이 규약의 지원 여부를 나타낸다. 공유 시스템
설치나 구버전 배포본을 잠금 지원 릴리스로 간주하지 않는다.

2026-12-10 후속 작업에서는 소스와 실제 리소스 경로를 `App/Dreamscapes`에 맞추고,
저장된 LVUI 뷰 식별자는 기존 논리 경로로 유지하도록 등록을 바로잡았다. Society 데몬
시험은 비동기 큐가 모두 처리될 때까지 이벤트 루프를 구동한다. iiSDKBuilder 컴파일 전용 빌드와
전체 CTest 173건이 통과했다. 이 결과는 빌드와 자동 시험이며, 배포용 개발자 서명·공증이나
실제 앱 업데이트의 성공을 뜻하지 않는다.

---
수정: Codex (OpenAI Codex) · 2026-12-10 07:46 KST · Society 업데이트 실행 잠금과 빌드 제약 기록
수정: Codex (OpenAI Codex) · 2026-12-10 11:49 KST · 이전 경로 불일치 수정과 전체 자동 검증 결과 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-10T07:46:41+09:00 | Society 업데이트 실행 잠금과 빌드 제약 기록
- 변경: Codex | 2026-12-10T11:49:31+09:00 | 경로·LVUI 등록 수정과 173건 회귀 검사 결과 기록
