# Editor Graphic Panels

Color, Adjust, Mask, Effects의 상세 뷰는 `GraphicPanels.json`의 편집 가능한 행 모델과 `EditorGraphicDefinitions.js`의 조회 API를 사용한다. 패널의 공통 컨트롤 아이콘은 LVRS 라이브러리에서 조회한다. 히스토그램·파형·복제 원본 미리보기의 시각화 색상은 호스트가 LVRS 전경·표면·가이드 역할을 주입하며, 이 표시 전용 설정은 문서나 편집 이력을 변경하지 않는다. 기존 19개 도구 계약에서 `auto-enhance`는 Adjust, `masking`은 Mask로 연결된다. manifest의 family 이름은 `adjust`와 `mask`이며 기존 toolbar key는 그대로 유지된다.

요청된 Figma 노드는 384개이다. 이 중 3개는 Parameter, ToolTile, Curve plot의 재사용 컴포넌트이며 나머지 381개는 Color 31개, Adjust 43개, Mask 18개, Effects 289개의 상세 뷰이다. 원본 Color/Adjust/Effects Main 3개는 요청된 상세 뷰의 Overview 링크, Looks와 Presets 탐색을 연결하기 위해 별도 `overviews` 배열에 포함된다. 따라서 `panels`의 381개 개수에는 Main을 더하지 않는다.

## 원본과 재생성

원본은 Workspace의 `Design/Dreamscapes/figma-adjust-filter-20261008/` 아래의 `expanded-states.json`, `main-states.json`, `state.json`, `build/render-panels.js`이다. 각 공개 SDK API, 옵션 멤버, 표시 단위, 수치 범위, enum 값, 실제 collection 초기 값, 제약 조건, 하위 편집 대상은 authoring source에서 가져온다. 실제 인터랙티브 노드 ID와 navigation destination은 저장된 node ledger에서 가져온다. 추가 추측으로 API 이름이나 parameter 이름을 생성하지 않는다.

이번 조회의 `build/figma-editor-panels/inventory.json`은 요청된 381개 frame의 이름, ID, width, height를 확인한 결과이다. 성공한 high fidelity `get_design_context` 응답은 상세 frame 80개와 재사용 component 3개이며 나머지 frame 301개에는 해당 응답이 없다. Figma 도구 호출 한도 오류는 성공한 디자인 컨텍스트로 계산하지 않는다. 성공한 응답은 typed label과 control node ID를 교차검증하며 자산 파일 이름과 해시를 `evidence`에 기록한다. 이번 전체 frame의 상세 live semantic 조회는 Color Light 1개에 한정된다. 나머지는 원본 authoring source 및 저장된 ledger를 사용한다.

`tools/generate_graphic_panels.py`는 원본 Auto Layout 규칙과 saved frame 치수를 함께 확인한다. Parameter는 63px, header/footer는 22px, gallery tile은 51px, root gap은 12px, section gap은 8px이다. 원본의 4개 caption은 2줄로 감싸며 saved frame 높이에서 확인된 11px 추가 높이를 해당 caption에만 적용한다. 임의로 수치 컨트롤을 늘려 frame 높이를 맞추지 않는다. 인터랙티브 컨트롤에는 실제 Figma ID를 유지한다. ledger에 저장되지 않은 구조용 wrapper에는 생성된 ID를 사용하고 `figmaNode: null`로 구분한다.

Dreamscapes 디렉터리에서 재생성하고 결과를 검사하는 명령은 다음과 같다.

```sh
python3 tools/generate_graphic_panels.py
python3 tools/generate_graphic_panels.py --check
python3 -B -m unittest discover -s tests -p test_graphic_panels.py -v
node --test tests/test_graphic_state.js
```

`--harvest`와 `--design-source`로 다른 저장된 원본을 명시할 수 있다. 생성된 JS는 JSON과 같은 catalog를 내장하여 QML loader가 파일을 비동기로 다시 읽을 필요가 없다. 임시 Figma asset URL은 런타임 데이터에 들어가지 않는다.

## 데이터와 상태 계약

최상위 데이터는 `schemaVersion`, `fileKey`, `sdk`, `defaults`, `statusViews`, `counts`, `source`, `evidence`, `panels`, `overviews`이다. 각 view는 `tool`, `id`, `name`, `title`, `width`, `height`, `operation`, `api`, `presentation`, `rows`, `navigation`을 가진다. 원본에 존재하면 `sourceType`, `optionsType`, `developField`, `requires`, `constraints`, `parent`, collection 정보도 보존한다.

`operation`은 원본의 공개 API 이름이며 같은 SDK 기능의 부모와 하위 편집 뷰가 같은 설정을 공유한다. 원본 command alias는 `sourceCommand`로 보존한다. 예를 들면 Color Light는 `developLight`, Exposure의 parameter는 `exposure`이다. HSL Blue는 `developColor`의 `mixer[5].hue`이며, RGB Curve는 `developCurve`의 `master.points[0].input`이다. Gaussian Blur는 `filterGaussianBlur`의 `sigma`이고 원본 command는 `filter.blur.gaussianBlur`이다. SDK 경계는 iiGraphicAdjust 0.4.0이다.

Figma 원문의 parameter와 host SDK binding 이름이 다른 경우 `sdkParameter`를 명시한다. Shear와 Offset의 Edge handling은 원문 `parameter: e`와 선택 값 및 노드 ID를 보존하면서 `sdkParameter: edge`로 공개 FilterEdge 입력에 연결한다. UI 값 조회와 편집, defaults는 `sdkParameter || parameter`를 사용한다. Mask View의 `previewMode`는 원문 설명대로 다섯 DiagnosticFilters 함수 중 하나를 선택하는 UI 상태이며 SDK parameter에 포함하지 않는다.

행 모델은 다음과 같다.

- type: `field`; 역할: slider, number, text, toggle의 값 편집; 주요 속성: `control`, `parameter`, `initial`, `min`, `max`, `step`, `unit`
- type: `choices`; 역할: enum 선택과 채널/collection member 탐색; 주요 속성: `options`, `selectedIndex`, `initial`, `uiOnly`
- type: `section`; 역할: title, caption, nested options; 주요 속성: `label`, `rows`, `height`, `style`
- type: `gallery`; 역할: 카테고리와 필터 선택; 주요 속성: `options[].label`, `target`, `icon`
- type: `action`; 역할: Preview/Apply와 실제 입력 편집; 주요 속성: `options`, `parameter`, `editor`, collection defaults
- type: `curve`; 역할: tone curve preview; 주요 속성: `points`, `icon`, `height`; SDK parameter 없음

View ID, 활성 채널/탭, collection member 선택, UI 진행 상태는 문서 parameters와 분리한다. `uiOnly` selector는 SDK 옵션을 만들지 않는다. `sourceArgument`는 host가 실제 ImageView, sample 등을 제공해야 하는 입력이며 문자열을 SDK 입력으로 간주하지 않는다. `optional: true, initial: null`은 설정되지 않은 옵션을 뜻한다. 숫자 0으로 변환하여 문서에 커밋해서는 안 된다.

`hostColorPicker`와 `hostImagePicker` action의 초기 값은 `#FFFFFF`, `Choose image`, `None` 같은 표시 문구를 그대로 유지하되 `defaultsFor()`와 `operationDefaults()`의 문서 설정에서 제외한다. `imageInput`의 문자열 placeholder도 제외한다. 색상 Reset은 실제 numeric channel 또는 부모의 RGB/RGBA 배열을 사용한다. nullable 실제 이미지 옵션과 `None` 같은 정식 enum 값은 각각 원래 null과 enum 값으로 유지한다.

Collection의 실제 원본 배열은 action row의 `initial`에 보존한다. `[]` wildcard 행은 현재 member의 편집 템플릿이며 기본 배열을 생성하는 문서 parameters로 넣지 않는다. `collection.path`, `collection.index`, `collection.existingItem`은 원본의 선택 상태를 보존한다. `index: null`은 새 member 입력 뷰이다. 생성된 curve preview 자체에도 SDK parameter를 부여하지 않는다.

Color Range mask의 `samples` 초기 배열은 원본대로 비어 있다. 실행하려면 host가 RGBA 1..8개를 입력해야 하며 모든 채널은 0..1이고 alpha는 0보다 커야 한다. `minItems`, `maxItems`, `requires`에 이 조건을 보존한다. SDK의 기본 range 50과 exposure 0은 유효하며 samples가 없는 실패를 해결하기 위해 임의 색상이나 다른 단위를 기본값에 넣지 않는다.

`defaultsFor(viewIdOrTool)`은 현재 뷰의 typed 문서 초기 값을 flat dotted map으로 제공한다. `operationDefaults(operation)`은 같은 operation의 뷰들을 합쳐 옵션 초기 값을 제공하며 operation별 최초 계산 결과를 library cache에 보관한다. 이후 field 렌더링에서는 같은 객체를 재사용하고 실제 편집 parameters를 만드는 `State.nested()`가 부모 배열까지 복사한다. Reset의 `defaultsFor()`는 현재 뷰만 조회한다. 두 API 모두 UI 선택, source argument, wildcard template, preview curve는 제외한다. 부모 collection 배열과 실제 indexed fields는 SDK adapter가 선택된 member와 함께 nested arguments로 조합한다.

`State.nested(defaults, drafts)`는 초기 값을 먼저 nested 구조로 구성한 뒤 초안을 별도로 적용한다. 초안의 부모 배열·객체는 초기 구조를 완전히 대체하며, 그 다음 초안에 실제 존재하는 indexed child만 다시 적용한다. 예를 들어 2개 endpoint 기본 곡선에 3개 point 배열을 추가한 경우 기본 `points[1]` endpoint가 새 중간 point를 덮어쓰지 않는다. Curve Add는 input이 증가하는 순서를 유지하도록 가장 넓은 구간의 중간에 새 point를 삽입한다. initial defaults와 draft 입력 객체는 모두 복사되어 원본을 유지한다.

## 입력과 실제 처리

행 값은 `graphicDrafts[operation]`에 보관한다. 뷰를 전환해도 같은 공개 API의 설정을 유지하며 field 입력과 slider 이동은 이 초안을 갱신한다. 수치 입력은 해당 단위, 최소·최대 및 exclusive 경계, 정수 조건을 검사한다. 올바르지 않은 입력은 커밋하지 않고 현재 값의 표시로 되돌린다. 선택 사항인 `Default` 입력은 null을 유지한다. Reset은 현재 뷰의 초기 값을 초안에 복원한다.

Color, Adjust, Mask, Effects의 전용 패널이 활성인 동안 데스크톱의 공통 `EditorToolPanel`은 생성하지 않는다. 표시하지 않는 공통 패널에 같은 도구의 초기 값을 바인딩하여 입력 확정이 발생하는 경로를 허용하지 않는다. 숫자·색상·크기 입력의 초기 값 바인딩이나 편집 없는 포커스 이동은 `edited` 신호를 보내지 않는다. 포커스 손실은 사용자의 `textEdited` 이후에만 입력을 확정하며 `accepted` 또는 명시적 `commit()`도 입력 확정 경로이다.

도구 선택, 패널 닫기·재열기, 세부 뷰 탐색은 문서 픽셀과 revision, Undo 기록, 기존 Redo 분기를 보존한다. Graphic 초안의 저장·조합은 문서 적용과 분리한다. field 입력과 Preview는 초안 또는 별도 미리보기만 갱신하며 이미지 연산의 실제 픽셀 변경은 사용자가 Apply를 실행한 뒤에 수행한다. 표시 기본값은 도구를 선택하였다는 이유만으로 적용하지 않는다.

Color로 전환할 때 나가는 Elements와 Text 패널도 편집 없는 포커스 손실을 확정으로 취급하지 않는다. 숫자의 반올림 표시는 원래 크기나 행간을 대체하지 않으며, `24.5×16.5 px` 형상과 13 px 글꼴의 `120%` 행간 `15.6 px` 같은 실제 소수 설정을 그대로 보존한다.

Collection 편집 뷰의 header에서 `Manage items`를 열면 `Previous`, `Next`, `Add`, `Remove`로 member를 선택·추가·삭제한다. 선택 인덱스는 `collectionIndices`에 보관하며 SDK parameters와 분리한다. 배열의 초기 값 및 허용 개수는 원본 action metadata에서 가져온다. 편집 전 부모 배열을 복사하고 선택된 member의 실제 경로로 `[]`를 해석하므로 다른 member와 catalog 초기 배열을 변경하지 않는다. Curve는 현재 초안에 들어 있는 point 배열로 표시하며 graph 자체를 SDK 옵션으로 넣지 않는다.

RGB/RGBA 하위 입력은 `LV.Sheet` 안의 `LV.ColorPicker`로 편집한다. Accept는 선택된 채널 값을 원래 parameter 경로에 반영하고 Cancel은 picker를 닫는다. Pick color와 Pick neutral처럼 SDK helper를 사용하는 입력은 선택된 normalized sample을 실제 helper API로 전달하고 반환된 설정을 현재 초안에 반영한다. Auto Light, Auto White Balance, Auto Black and White 같은 helper action도 실제 SDK 반환 parameters를 대응하는 개발 설정에 반영한다.

Displace의 map, Lens Blur의 depthMap, Vanishing Point paste의 image 입력은 로컬 `FileDialog`로 선택한다. 선택한 파일 URL을 현재 operation의 원래 parameter 경로에 저장하고 SDK adapter가 실제 image input으로 읽는다. `Choose image`와 `None`은 표시 문구이며 실제 이미지 데이터가 아니다.

Preview는 현재 초안으로 `previewGraphicOperation()`을 호출하고 SDK가 성공하여 반환한 이미지를 별도 Preview sheet에 표시한다. 이 경로는 선택된 layer pixels를 교체하지 않는다. Apply는 `applyGraphicOperation()`의 실제 처리 결과에 따라 성공 또는 오류를 표시한다. 이미지 연산은 선택된 bitmap layer에 결과를 반영하며 기존 mask가 있으면 해당 mask로 혼합한다. mask 생성 연산은 coverage를 layer transform에 맞춰 현재 artboard의 selection mask로 적용한다. Mask View의 다섯 DiagnosticFilters는 preview로 확인하며 layer pixels를 대체하지 않는다. 적용 가능한 layer, pixel lock, 필수 입력, SDK 오류 조건은 실제 EditorCanvas와 adapter에서 검사한다. 실행 중에는 중복 처리를 막고 수치·선택 컨트롤을 비활성화한다.

## 탐색과 결과

`panelsFor(tool)`은 해당 family의 요청된 상세 뷰만 반환한다. `byId(idOrName)`는 상세 뷰와 Overview를 모두 찾는다. `overviewFor(tool)`은 원본 Main을 반환하며 Mask는 Adjust의 Overview로 돌아가는 원본 링크를 사용한다. 원본 Adjust header의 Masks 링크는 Mask family로 이동하므로 도구 간 navigation을 금지하지 않는다.

모든 366개 편집/카테고리 뷰는 기본 뷰와 Overview의 header, gallery, choices, Edit 링크에서 접근할 수 있다. 15개 empty/processing/applied/error/preview view는 `statusViews`에 별도로 등록된다. Figma의 Processing→Applied 시뮬레이션은 실제 SDK 처리 완료 증거가 아니다. 런타임에서는 실제 처리 성공/실패 결과에 따라 상태를 선택해야 한다.

Color, Adjust, Effects의 Empty와 Processing 6개 상태의 Apply 버튼은 `enabled: false`이다. 원본 `render-panels.js`의 disabled 계약과 저장된 `readback-15.json`, `readback-16.json`, `readback-71.json`의 실제 `kind: disabled` 및 node ID를 대조하였다. 원래 버튼 표시와 geometry는 유지한다.

원본의 한 가지 불일치가 있다. Color Point Color의 typed source에는 `Manage samples` action과 `Color_PointColor_EditPoints` 대상이 있으나 saved ledger와 이번 high fidelity 응답에는 해당 행이 없다. 생성기는 그 행을 원본에 존재한 것처럼 추가하지 않으며 `availableEditors`와 기존 Sample selector의 `editorTarget`으로 기능을 보존한다. 같은 요청에 포함된 실제 child view를 이 metadata에서 열 수 있다.

## 검증 범위

`tests/test_graphic_panels.py`는 supplied inventory의 독립 fixture와 381개 ID/치수/개수를 비교한다. 또한 384개 view/Overview의 계산된 높이, numeric range, target 존재 여부, 모든 편집 뷰 접근, status registry, 원본 ledger의 모든 parameter/label/range/choice, collection 초기 값, UI-only 분리, SDK binding 예외와 필수 host 입력, 생성된 JS의 JSON 일치, 증거 개수를 검증한다. 상세 뷰의 재귀 field는 1,197개이며 slider 1,161개와 toggle 36개이다. 원본 Design 디렉터리가 없는 checkout에서는 authoring-source 비교 항목만 skip하며 나머지 manifest 계약 검사는 계속 실행된다.

`tests/test_graphic_state.js`는 QML pragma만 제외하고 실제 `EditorGraphicState.js`와 `EditorGraphicDefinitions.js`를 Node에서 평가한다. 부모 배열의 원본 보존, 배열 내부 중첩 배열, 실제 선택 인덱스가 반영된 nested wildcard, null과 누락 값, flatten/nested 왕복, 단위·exclusive 경계·optional Default·정수 및 int32 입력 경계, operation cache 재사용, 실제 defaults를 초안으로 변환한 뒤 cache와 catalog 불변성, picker의 표시 문자열 제외와 실제 채널·nullable/enum 유지 조건, edited 부모 collection이 indexed defaults를 대체하는 우선순위를 21개 테스트로 검증한다. 이 실행은 JavaScript 상태 변환 계약의 증거이며 LVRS 컨트롤의 실제 입력 이벤트 증거와 구분한다.

이 문서의 데이터 검증은 QML 렌더링, 실제 컨트롤 입력, 픽셀 편집, 네이티브 저장/재열기, 설치본 실행을 대신하지 않는다. 해당 동작은 GUI 테스트와 SDK adapter 테스트에서 별도로 확인해야 한다. macOS 결과는 물리 iOS/Android 및 Windows 실행의 증거가 아니다.

GUI 테스트는 원본 Figma의 독립 fixture로 상세 뷰, field 의미와 범위, 실제 컨트롤 경계 및 클릭 탐색을 확인한다. Cocoa 입력에서는 현재 시스템의 `mouseDoubleClickInterval()`보다 50ms 긴 값을 `QTest::mouseClick()`의 delay 인자로 전달한다. QWindow용 QtTest의 delay는 합성 이벤트 timestamp를 증가시키므로, 시스템의 긴 더블클릭 간격에서도 일반 클릭을 실제 `clicked` 이벤트로 검증할 수 있다. 시스템 설정이나 제품의 클릭 handler는 변경하지 않는다. 실제 `doubleClicked`/`MouseButtonDblClick` 신호와 일반 클릭의 비교 진단은 build 로그에 보존한다.

수동 적용 경계의 회귀 테스트는 `editorColorToolSelectionDoesNotEditDocument`이다. `color-selection-desktop`과 `color-selection-mobile`은 실제 48×32 bitmap과 편집하지 않은 Canvas PPI 입력을 사용한다. `color-fractional-elements-desktop`과 `color-fractional-elements-mobile`은 실제 backend가 생성한 `24.5×16.5 px` vector의 크기 입력을, `color-fractional-text-desktop`과 `color-fractional-text-mobile`은 실제 두 줄 native text의 `120%` 행간 입력을 편집하지 않은 채 Color로 전환한다. 각각 `25 px`와 `16 px`로 반올림해 표시되어도 실제 형상 수치와 `15.6 px` 행간·프리셋이 유지되는지 검사한다. 여섯 행 모두 불투명도 편집과 Undo로 Redo 분기를 만든 뒤 Color 진입·재선택·세부 뷰 이동·Brush 왕복에서 전체 문서 바이트, 렌더링 픽셀, revision, 선택 레이어와 Undo·Redo 가능 상태가 같은지 확인한다. bitmap의 원본 픽셀과 문서·history 변경 신호도 검사하고 마지막 실제 Redo로 기존 편집을 복원한다. 이 호스트 회귀는 물리 모바일 기기 검증과 구분한다. 실행 명령은 다음과 같으며 통과 여부는 실행 로그로 확인한다.

```sh
ctest --test-dir build -R '^Dreamscapes.EditorColorPassiveSelection$' --output-on-failure
```

Undo restores document pixels while retaining `graphicDrafts`, the selected
operation and its assembled parameters as editor UI input. Legacy tool settings
continue to restore from document history. The graphic GUI test checks the actual
Preview and Apply buttons, pixel restoration and the retained exposure value.
The history handler explicitly terminates its assignment before the graphic tool
array expression, so JavaScript statement continuation cannot interrupt Undo.

An empty Camera Raw point curve remains the SDK's identity default. Its collection
editor displays the two identity endpoints without writing a draft; the first Add
inserts an ordered midpoint, and editing writes the complete valid point array.
Collection buttons and Preview/status rows follow the sheet viewport width,
including a 320-pixel window. The GUI collection test starts from the empty SDK
default and exercises Add, edit, Preview, Apply, Remove and narrow popup bounds.
