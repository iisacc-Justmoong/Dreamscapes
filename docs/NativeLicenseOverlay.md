# 라이선스 잠금 화면의 네이티브 연결

## 현재 제품 경로

현재 소스의 앱은 `DREAMSCAPES_ENABLE_LICENSE_VERIFICATION=ON`으로 빌드하면
실행 시 라이선스 검사를 시작한다. 기본값은 `OFF`이다. 검증을 켠 경우 Society의 서명된 SOC-4
유료 판정과 계정에 기록된 30일 체험을 확인하며, 확인 대기와 만료·거부 시
화면을 유지한 채 열람 전용 권한을 적용한다. 체험 기간 또는 유효한 유료 권한이 있으면
쓰기를 허용하고, 실행 중 만료되면 제한하며 유효한 갱신 판정이 오면 복구한다.

서버는 계정·제품·메이저 버전별로 같은 만료 시각을 제공하고, 종전 로컬 체험 이력이
더 이르면 이를 병합한다. 처음 오프라인인 새 기기에는 서명된 계정 증명이 없어 열람
전용이 적용된다. 기존 증명의 최장 7일 유예는 체험 만료를 늘리지 않는다. 과거 로컬
기록이 늦게 이관되면 다른 오프라인 기기에는 다음 검증 또는 기존 증명 만료 시 반영된다.
iOS·Android에는 제품 계정 검증 중개가 아직 없어 모든 플랫폼 경로가 완성된 것은 아니다.
Windows Store판은 실제 패키지 패밀리 이름이 미정이므로 Society 허용 목록 구성이 남았다.
현재 버전은 0.3.3이어서 1.x 유료 라이선스의 범위에 포함되지 않는다. 이 소스 변경은
설치본이나 운영 서비스를 갱신하지 않는다. 아래 내용은 명시적 전체 차단 모드와 과거
검사 기록이다.

## 현재 계정·체험·구매 안내

열람 전용으로 제한되면 작업물과 현재 편집 내용은 유지하고, 알림의 `Open account`로
계정 설정을 연다. 알림은 닫을 수 있으며, 유효한 권한이 복구되거나 라이선스 세션이
교체되면 오래된 제한 알림을 제거하되 다른 오류 알림은 보존한다. 계정 화면에서는 제한 상태, Society 연결 및
확인된 계정을 표시한다. `Open Society`는 Society 계정 확인을 시작하고, `View plans
and pricing`은 공식 제품의 가격 구역을 연다. 주소는
`resources/native/license-links.json`에서 공급하며 플랫폼 URL 열기는 앱 호스트가
주입한다. 열기에 실패하면 계정 화면에 오류를 표시한다. 가격이나 판매 개시 여부를
앱에 별도로 복제하지 않으며, 웹페이지를 여는 것만으로 구매나 라이선스 승인을
가정하지 않는다.

유효한 계정 체험에는 서명된 체험 종료 시각까지 남은 일수를 표시한다. 24시간 미만의
양수 시간은 1일로 올림하며, 실행 중 날짜 경계와 체험 만료에 맞춰 갱신한다. 검증
증명의 유효기간은 체험 종료보다 짧을 수 있어 체험 중에도 재검증이 필요할 수 있다.
신뢰할 수 있는 체험 종료 시각이 없으면 일수를 추측하지 않는다.

화면 참조는 [열람 전용 계정](https://www.figma.com/design/bn8O4AHKr1X9DWnhR1TgEy/Dreamscapes?node-id=2043-6206),
[체험 중 계정](https://www.figma.com/design/bn8O4AHKr1X9DWnhR1TgEy/Dreamscapes?node-id=2043-6237),
[열람 전용 알림](https://www.figma.com/design/bn8O4AHKr1X9DWnhR1TgEy/Dreamscapes?node-id=2046-6531)이다.
시안의 체험 일수는 설명용 예시이며 실제 계정 값이 아니다.

2026-12-13 macOS arm64에서는 iiSDKBuilder로 앱과 관련 시험 타깃의 컴파일·링크가
통과했다. `Dreamscapes.ErrorNotificationQueue`, `Dreamscapes.NativeLaunchLicense`,
`Dreamscapes.NativeLicensePolicy`, `Dreamscapes.NativeLicenseShell`,
`Dreamscapes.NativePreferencesWorkspace`, `Dreamscapes.NativeViewApp`의 여섯 검사가
통과했다. 가짜 시계·계정 판정·URL 열기와 창 없는 위젯 트리를 사용했으며 실제 앱,
운영 계정, 가격 페이지 또는 결제는 실행하지 않았다. 빌드 캐시의 검증 설정은 `OFF`이며
검증 `ON`의 실제 운영 환경을 확인한 결과는 아니다.

기본 앱 패키징은 서명 정규화 후 서로 다른 `libLVUINative.dylib` 사본이 감지되어
실패했다. 위 최종 빌드는 패키징을 요청하지 않는 구성으로 통과한 것이며 설치 또는
배포 가능한 패키지의 성공을 뜻하지 않는다.

## 이전 전체 차단 표면

Dreamscapes는 iiLicenseManager 프레젠테이션 패키지의 `SocietyLicenseGate.lvui`를
C++23으로 AOT 생성해 iiGUI 앱 창에 올린다. 확인 상태와 결과 코드는
`LaunchLicense`가 소유한다. 실제 진입 권한은 이 판정이 통제하며, 토큰과 자격
증명의 전달 범위는 검증 서비스까지이다. 시트에는 Society 열기와 재시작 안내를 표시한다.

## 상태와 수명

런치 판정으로 잠금이 필요하면 시트 전용 콘텐츠 호스트를 채운다. 기존 작업 화면과
제목 표시줄의 위젯과 문서는 유지되고, 검정 48%의 LVUI 암막 위에서 시트가 입력을
받는다. 작업 화면으로 포인터·키보드·접근성 입력이 전달되는 것을 iiGUI가 차단한다.
편집 도구, 재생, 게시 작업의 허용 여부에는 기존 라이선스 조건을 사용한다.
잠금이 해제되면 시트의 콘텐츠와 모델 구독을 해제한다.

## 빌드와 검사

제품은 iiLicenseManager의 LVUI 선언과 모델, LVUI 컴파일러, iiGUI 및 iiSDKCore를
조합한다. SDK 모듈 사이에 새로운 직접 의존성을 추가하지 않는다. 빌드 시 선택한
패키지들의 Core ABI가 일치해야 한다. 같은 Core 버전 번호만으로는 이를 보장하지
못한다. 오래된 전역 `CPATH`가 다른 SDK 헤더를 앞세우는 환경에서는 명시적으로
선택한 패키지의 헤더가 사용되도록 전역 경로를 제외해야 한다.

`Dreamscapes.NativeViewApp`은 판정 전후에 편집기 위젯과 문서가 유지되는지, 창
전체에 암막이 한 번 그려지는지, 입력 차단과 복원이 작동하는지 검사한다.

이전 외부 표면의 `tests/native-license-bridge`는 상태 투영, 버튼 동작, 확인 중 중복 요청 차단,
오류와 재진입·수명 종료를 검사한다. `tests/native-license-presenter`는 실제
LVUI 생성 코드와 계정 연결을 빌드하며, 표시하지 않는 offscreen 창에서 진입·종료를
검사한다. 별도의 `PaintView` 검사에서는 생성된 뷰의 버튼과 상태를 모델·가짜 페인트
장치에 연결한다. 이들은 앱 창이나 실제 GPU 렌더링을 실행하는 검사가 아니다.

각 디렉터리를 호환되는 SDK 패키지 경로로 CMake 구성한 뒤 다음과 같이 다시 실행한다.

```sh
cmake --build build/native-license-bridge
ctest --test-dir build/native-license-bridge --output-on-failure
cmake --build build/native-license-presenter
ctest --test-dir build/native-license-presenter --output-on-failure
```

2026-11-14의 제품 검사는 동일한 Core를 사용하는 계정·네트워크 패키지와 제품의
iiJson 타입을 조합해 빌드한 iiLicenseManager를 `build/` 아래에 별도 스테이징했다.
다른 iiJson 값 타입으로 빌드된 동적 네트워크 패키지를 제품의 기존 JSON API와
섞지 않았다. 이 스테이징은 시스템 설치를 갱신하지 않는다.
같은 날 Dreamscapes 앱 빌드와 번들 패키징이 통과했고, 번들의 라이선스 모듈과
Core UUID가 이 스테이징과 일치했다. 실제 앱 창은 띄우지 않았다.

---
수정: Codex (GPT-6) · 2026-12-11 12:48 KST · 현재 열람 전용 경로와 과거 전체 차단 표면 구분
수정: Codex (GPT-6) · 2026-12-12 10:14 KST · Dreamscapes 체험·만료 판정과 검증 범위 반영

수정: Codex (GPT-6) · 2026-12-12 11:16 KST · 계정별 체험 이력 동기화와 검증 범위 반영
수정: Codex (GPT-6) · 2026-12-13 10:02 KST · 열람 전용 계정 이동, 체험 일수와 구매 안내 및 검증 결과 반영
수정: Codex (GPT-6) · 2026-12-13 10:07 KST · 권한 복구 시 오래된 제한 알림 제거 계약 추가

## 작성·변경 기록

- 변경: Codex | 2026-12-11T12:48:26+09:00 | 제품의 열람 전용 경로와 미완료 라이선스 연동 명시
- 변경: Codex | 2026-12-12T10:14:50+09:00 | Dreamscapes 체험·만료 판정과 검증 범위 반영
- 변경: Codex | 2026-12-12T11:16:41+09:00 | 계정별 체험 이력 동기화와 검증 범위 반영
- 변경: Codex | 2026-12-13T10:02:32+09:00 | 열람 전용 계정 이동, 체험 일수와 구매 안내 및 검증 결과 반영
- 변경: Codex | 2026-12-13T10:07:14+09:00 | 권한 복구 시 오래된 제한 알림 제거와 다른 알림 보존
