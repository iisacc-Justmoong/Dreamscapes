# LVUI view cutover

## QML 제거 계약

Dreamscapes의 제품 소스와 활성 CMake 구성은 QML 엔진, JavaScript 엔진,
Qt Quick 화면 객체 및 LVRS를 사용하지 않는다. 네이티브 화면의 식별자와
CLI·Python 화면 조회는 실제 `.lvui` 경로를 사용한다. 이전 화면의 경로와
해시는 마이그레이션 이력으로만 남기며 실행 식별자로 사용하지 않는다.
더 이상 사용할 수 없는 QML 화면 어댑터와 등록 코드는 제거한다. 네이티브
LVUI 화면과 독립적인 데이터·백엔드 코드는 가능한 한 보존한다.

Dreamscapes is being switched to an iiGUI application window and LVUI views.
The native Home composer, Image and Video parameter screens, and the result
review route bind to session-local C++ view models. Their controls and review
state update dynamically; details and validation are documented in
[Native generation view models](NativeDynamicGeneration.md). The editor,
storage, publishing, preferences and New Canvas routes also have native models; see
[Native editor and workspace view models](NativeDynamicWorkspaces.md) for the
connected file, canvas and in-memory behavior and the absent providers. Many other migrated
views remain minimal static LVUI presentations retaining identifiable text.
The cutover is not functionally equivalent to the former application:
some editing tools, interactive social authorization and other product integrations
have not been reconnected. Local Society file browsing, native `.iisc`
open/save, canvas rendering, timeline audio/visual playback, Image/Video generation and
session-authorized publication are connected, with the limits
documented there. No action on an
unavailable backend should be represented as successful.

`resources/migration/view-manifest.json` records each removed QML view, its
content hash, and its LVUI replacement. No QML files remain in the source tree.
The replacement views use LVUI components and tokens and compile for iiGUI. The
native entry point must not instantiate a QML engine or link a Qt Quick view.
Independent legacy backend source remains where it does not depend on the
retired view host; it is not evidence that the new native application can
execute the prior product workflows. Setting
`DREAMSCAPES_NATIVE_VIEW_APP=OFF` without the foundation-only option is rejected:
the old Qt Quick view target cannot be built from the retired view sources.
The macOS build re-signs its generated bundle ad hoc after linking, so a
signature left by an older build cannot describe the new native executable.
LVUI와 iiAccountManager를 공유 라이브러리로 링크할 때는 빌드가 선택한
라이브러리를 서명 전에 앱 번들에 복사한다. `Dreamscapes.NativeLvuiPackage`
시험은 Mach-O UUID와 실행 파일의 라이브러리 검색 경로를 비교하여 이전 번들에
남은 파일이 선택한 라이브러리를 대신하지 않는지 확인한다. 이는 패키징 검증이며
실제 화면이나 상호작용 검증은 아니다.
macOS 서명에는 앱 설정과 같은 Society App Group 권한을 포함하며, 같은 시험에서
서명된 권한과 번들 설정이 일치하는지도 검사한다.

The app's `--help` and `--list-views` commands expose the view inventory to
agents without opening a window; `--view image` or `--view video` selects the
initial native view. Any replacement path returned by `--list-views` can also
be supplied to `--view`. `src/App/Native/dreamscapes_views.py` provides
the same view inventory to Python; lookup accepts the LVUI replacement path,
while the original path remains historical metadata. Neither interface performs generation or
accesses a user's files. The native Home shows unavailable services as such.

The build and windowless tests check the source tree and native bundle for QML, the replacement
inventory and the compiled widget tree. An actual launch, visual parity,
device behavior and previously available product functions are separate
claims and are not established by these tests.

## 빌더와 검증 환경

macOS에서 기존 `build/`를 재사용하는 iiSDKBuilder 직접 빌드는 구성과 컴파일을
수행한다. 현재 빌더의 이 경로는 라이브러리 모드 전용이므로 앱에 라이브러리
설치 산출물이 없으면 전체 보고서는 실패이다. 애플리케이션 모드의 기존
`build/` 직접 재사용은 지원하지 않는다. 구성·컴파일 성공과 빌더 전체 성공을
구별한다.

기존 CMake 캐시에 지정된 계정 SDK가 끊어진 라이브러리 경로 또는 다른 OpenSSL
주 버전을 참조하면 빌드가 성공해도 실행 파일을 불러오지 못할 수 있다. 검증은
호환되는 iiAccountManager Native 패키지를 명시적으로 선택하고, 테스트에서
외부 `DYLD_*` 라이브러리 검색 경로를 제거한 상태로 수행한다. 시험용 이미지와
서비스는 격리된 fixture이며 실제 모델 추론이나 앱 창 실행을 뜻하지 않는다.

2026-11-27 macOS 검증에서는 실제 창을 여는 두 시험을 제외한 151개 중
127개가 통과했다. QML 제거, 앱 바이너리·번들 의존성 및 네이티브 화면 시험은
통과했다. 23개 렌더러 경계 시험은 이전 개별 헤더 문자열을 요구하지만 현재
LVUI 컴파일러는 SDK 단일 헤더를 출력하므로 실패했다. 시험이나 공유 SDK를
이 불일치에 맞춰 변경하지 않았다. Society 데몬 모의 시험은 병렬 실행에서 한 번
실패했고 이후 단독 반복 13회는 통과했으므로 간헐 실패로 기록한다.

## LVUI Hello World 실행 계약

`--hello-world`는 독립된 LVUI 화면을 열어 본문 스타일의 `Hello World`를
창 중앙에 표시한다. 기본 앱 화면과 기존 CLI 명령은 유지한다. 메시지와 창
크기는 C++ 뷰모델에서 화면에 전달되며, 다른 메시지로 교체하거나 크기를
변경하면 화면에 반영된다. 창과 이벤트 루프는 iiGUI와 iiSDKCore가 소유하고
창을 닫으면 애플리케이션이 종료된다. Qt 및 QML 런타임은 필요하지 않다.
화면 설계와 동작 주석은 Dreamscapes Figma의 Hello World 화면에 기록한다.

[Figma의 Hello World 화면](https://www.figma.com/design/bn8O4AHKr1X9DWnhR1TgEy/Dreamscapes?node-id=1904-5689)은
LVUI 표면 및 본문 토큰을 사용한다. 자동 시험은 뷰모델의 메시지 갱신,
직접 마운트, 실제 네이티브 창의 초기 크기와 중앙 정렬 및 창 종료를 확인한다.
창의 크기는 iiGUI 호스트에서 전달하며, 최상위 뷰의 0 크기 알림이 이를
덮어쓰지 않는다.

2026-11-27 Hello World 변경 후 macOS 전체 회귀 시험은 155개 중 132개가
통과했다. 남은 23개는 위에 기록한 이전 개별 헤더 문자열 검사이다. 새 뷰와
실제 네이티브 창 시험, QML 제거 및 앱 번들의 Qt 의존성 검사는 통과했다.
macOS에서 빌드된 앱을 `--hello-world`로 실제 실행해 메시지의 중앙 표시를
시각적으로 확인했다. 다른 운영체제에서의 실행은 검증하지 않았다.
