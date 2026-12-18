<a id="single-app-build-contract"></a>

# 단일 앱 빌드 계약

## 2026-12-18 Dreamscapes 0.3.4 macOS 업데이트

운영 카탈로그는 0.3.3에서 0.3.4로 가는 `iiapp1` 증분을 제공한다. 서명·공증된 전체 이미지 SHA-256은 `8792b66b5a3b5527b341183885510cfb42bbed527ba510645438a9d8be04678a`이며 기존 이미지에서 증분 복원과 공개 HTTPS 다운로드를 검증했다. macOS arm64 전체 빌드와 관련 자동 시험 25개가 통과했다. 사용자 설치본의 교체, 앱 실행과 모델 추론은 수행하지 않았다. 이 배포의 라이선스 검증 옵션은 기존 공개 빌드와 같이 `OFF`이고 첫 실행 보고는 비활성화했다.

## 설치 이름

macOS 직접 배포 빌드에 `DREAMSCAPES_MACOS_RUNTIME_SNAPSHOT`을 지정하면, 선택한 동적 라이브러리와 SHA-256을 기록한 스냅샷에서 실행 파일의 의존 관계를 수집한다. 누락되었거나 변경된 입력, 스냅샷 밖에서만 찾을 수 있는 라이브러리는 빌드를 중단한다. 필요한 라이브러리를 앱 내부에 복사하고 로드 경로를 앱 내부로 바꾸며, 빌드 호스트의 절대 런타임 검색 경로를 제거한 다음 번들을 서명한다. `Dreamscapes.NativeViewAppBinary` 검사는 시스템 라이브러리를 제외한 의존 관계가 번들 내부에서 해결되는지와 외부 절대 검색 경로가 남지 않았는지를 확인한다. 이 정적 검사는 앱 실행이나 모델 추론 검증을 의미하지 않는다.

스냅샷은 `schema`가 `1`인 JSON이며, `libraries` 배열의 각 항목에 파일명 `name`, 바이트 크기 `size`, 16진수 SHA-256 `sha256`을 기록한다. 실제 파일은 JSON과 같은 디렉터리의 `runtime/<name>`에 두고 심볼릭 링크를 사용하지 않는다. 소비하는 SDK와 이들이 다시 내보내는 동적 라이브러리는 함께 빌드된 호환 조합으로 선택해야 한다. 크기와 해시의 일치는 바이너리 간 심볼 호환성을 대신하지 않으므로 `Dreamscapes.NativeSymbolBindings`가 재내보내기 관계를 포함한 번들 라이브러리의 가져오기·내보내기 심볼을 대조한다.

스냅샷을 지정한 빌드의 자동 시험 실행 파일은 배포 번들의 `Frameworks`를 명시적 검색 경로로 추가하고 해당 번들의 빌드에 의존한다. 관련 시험과 심볼 검사는 개발기에 별도로 설치된 호환되지 않는 SDK가 실행 경로에 섞이지 않았는지 함께 확인한다.

새 macOS 설치 앱은 `iisacc Dreamscapes.app`이며 번들 식별자와 내부 실행 파일명은 유지한다. `install.py`의 기본 입력은 정식 `build/Dreamscapes.app`, 기본 설치 대상은 `/Applications/iisacc Dreamscapes.app`이다. 같은 위치에 이전 `Dreamscapes.app`이 있으면 자동으로 중복 설치하거나 이전 파일을 바꾸지 않고 중단한다. iiSDKBuilder의 macOS 제품 패키징도 새 이름을 사용한다. Linux 데스크톱 항목과 Android 앱 표시 이름에도 접두사를 반영했으나 해당 플랫폼에서의 실제 설치는 검증하지 않았다.

macOS Release는 [성능 및 런타임 구성](Performance.md)의 Apple 추론 프로필과 compact 배포를 사용한다. `python3 scripts/build-macos-runtime.py --jobs 8`로 제품 전용 iiLocalDiffusion을 준비한 뒤 앱을 빌드한다. 미사용 Qt 모듈·스타일·디버그 자료 및 중복 LVRS 자산을 제외하고, 실제 실행 파일과 플러그인·헬퍼의 의존 관계에 필요한 런타임을 포함한다. 아키텍처 축소와 로컬 심볼 제거 후 전체 번들을 다시 서명한다.

제품 전용 추론 패키지는 ONNX를 포함하지 않는다. 자동 Pose와 그 모델 선택은
제거하였다. 설치 갱신은 구형 ONNX 런타임을 정리하고, Python 비디오 엔진은
외부 `DYLD_*` 검색 경로 없이 직접 로딩되어야 한다. 네이티브 로딩 검사와 모델
추론 완료 검증은 구분한다. 공통 배포 정책은 폐기된 런타임의 재포함을 거부한다.

OpenSSL은 CMake가 선택한 Crypto/SSL 동적 라이브러리를 배포 인벤토리에 명시한다.
FindOpenSSL의 UNKNOWN_LIBRARY 대상이 공유 라이브러리 목록에서 누락되더라도,
SDK가 보존한 공급자의 설치 이름을 현재 설정의 런타임으로 해석해야 한다.
실제 의존 관계에 필요한 라이브러리만 포함하며, 이전 앱 번들의 Frameworks나
이미 제거된 Homebrew 설치 경로에 의존하지 않는다. 배포 회귀 검사는 이전 번들이
없는 상태에서 없어진 설치 이름을 재현하고 선택된 런타임으로 해결되는지 확인한다.

Qt 미디어 플러그인의 FFmpeg 등 네이티브 의존 파일은 compact 정리보다 먼저
수집한다. 파일이 없는 상태에서 의존 관계를 검사하여 배포가 중단되거나, 이전
번들에 우연히 남아 있던 파일에 기대지 않아야 한다. 공통 배포 정책의 미디어
회귀 검사가 새 번들에서 이 순서와 플러그인 중복 복사 방지를 검사한다.

에디터 빌드는 iiSharedCanvas 0.31.2, iiPaintEngine 0.5.1 및 iiSocietyHelper 0.9.5 패키지를 사용한다. 앱과 Helper가 동일한 캔버스 헤더·라이브러리를 사용해야 한다. iiSharedCanvas 0.29.0의 iiPaintEngine 0.1 계열 의존 계약과 iiPaintEngine 0.4 계열 설치본을 혼용하지 않는다. 기존 macOS platform 설치 경로를 사용하는 소비자도 같은 iiPaintEngine 버전으로 갱신해야 한다. SDK 릴리스 검증 중에는 `build/runtime-sdk/<SDK>`에 설치한 패키지를 `iiSharedCanvas_DIR`와 `iiSocietyHelper_DIR`로 명시할 수 있다. 앱 번들은 선택된 패키지의 런타임을 함께 포함한다.

제품은 [워크스페이스 단일 앱 정책](../../build-policy/README.md)를 사용합니다. `build/` 아래에 오직 정통 애플리케이션 번들이 생성됩니다. 테스트와 헬퍼는 일반 실행 파일이며, 런타임 배포 및 패키징은 원위치로 작동합니다. 정통 경로, 플랫폼 전환 및 검증 명령에 대한 정책을 참조하십시오.

macOS의 `cmake/single-app/deploy_macos.py`는 앱의 canonical 경로를 기준으로 배포 전체를 프로세스 간 `fcntl.flock`으로 직렬화한다. 예를 들어 `build/bin/Dreamscapes.app`의 잠금 파일은 번들 밖의 `build/bin/.Dreamscapes.app.deploy.lock`이다. 다른 이름의 symlink가 같은 앱을 가리켜도 같은 잠금을 사용한다. 같은 앱을 대상으로 하는 배포는 dylib relocation, QML 삭제·복사, framework·plugin 갱신, 전체 서명과 최종 서명 검증이 끝날 때까지 기다린다. 다른 앱 경로의 배포는 병렬로 실행할 수 있다.

잠금 파일은 종료나 실패 후에도 삭제하지 않는다. 이미 기다리는 프로세스와 이후 프로세스가 같은 inode를 사용해야 하기 때문이다. 배포 본문이 예외를 발생시켜도 잠금은 해제되며 다음 프로세스가 다시 획득할 수 있다. 이 잠금은 갱신된 배포 스크립트를 통해 진입한 bundle writer에 적용된다. 이미 구버전 스크립트로 실행 중인 배포와 별도 컴파일러·외부 번들 writer의 변경은 이 잠금에 참여하지 않는다.

잠금 계약은 다음 명령으로 검증한다. 임시 앱, marker, log는 모두 `build/` 아래에 생성하고 테스트가 정리한다. 테스트는 실제 subprocess와 파일 잠금을 사용하지만 `macdeployqt`, `install_name_tool`, `codesign`을 실행하지 않는다. 따라서 실제 배포·서명 완료 증거와 구분한다.

```sh
python3 -B -m unittest discover -s tests -p test_deploy_macos_lock.py -v
```

선택적 `DREAMSCAPES_LOCAL_RUNTIME_PROBE` 빌드는 Documents/society-models-verification.json 에 실행 중인 생성 컨트롤러의 모델 메타데이터 및 저장 상태를 기록하기 위해 `--inspect-society-models` 를 허용합니다. 이 읽기 전용 검사 모드는 절대 생성을 대기열에 추가하거나 모델을 선택하거나 모델 다운로드를 요청하지 않습니다. observedAt 를 확인하여 구식 장치 보고서를 거부합니다.

`DreamscapesPackagedApplicationTests packagedApplicationStarts`는 `resources/` 아래에 실제 `.societycontainer` 임시 fixture를 생성하고 그 패키지의 `.society-runtime` 안에 Helper 관찰 디렉터리와 소유자만 접근할 수 있는 앱 endpoint 디렉터리를 준비한다. 자식 프로세스에는 `SOCIETY_CONTAINER_PATH`, `SOCIETY_HELPER_DIRECTORY`, `IILOCALLLM_APP_ENDPOINTS`와 `--society-container`를 같은 fixture 기준으로 전달한다. Helper의 디렉터리 override는 선택된 패키지의 runtime 안에 있어야 하므로 bare 임시 디렉터리는 사용하지 않는다. 관찰자도 실제 선택된 저장소를 검색하지 않도록 지연 초기화하며 QML과 그래픽스 파이프라인 디스크 캐시는 끈다. 이 검증은 QML 로딩, 단일 창, 두 프로세스의 Helper 발견을 확인하며 fixture는 종료 후 정리한다. `DREAMSCAPES_TEST_APP_PATH`에 설치된 실행 파일을 지정하면 같은 계약으로 설치본을 검증한다. macOS에서 `DREAMSCAPES_TEST_NATIVE_QUIT=1`을 추가하면 네이티브 창을 띄우고 대상 자식 PID에 일반 종료 요청을 보내 시작과 정상 종료 시간을 측정하고, Helper와 앱 endpoint가 정리되었는지도 확인한다. 이 옵션은 실제 창 서버가 있는 세션에서 실행한다.

같은 환경 변수로 `DreamscapesMcpTests nativeQuitReapsActiveGeneration`을 실행하면 격리된 테스트 모델과 대기 중인 생성 프로세스를 사용한다. 실제 추론을 실행하지 않으며, 생성 중 일반 종료가 요청된 뒤 자식 프로세스와 로컬 endpoint가 정리되는지 확인한다. 생성에 필요한 Society 라이선스 세션이 없으면 생성 중 종료 검사는 건너뛰고 그 사실을 보고한다. 설치본 대상 지정도 위와 동일하다.

File 패널 빌드 검증은 iiSharedCanvas 0.30.2와 이를 정확히 참조하는 iiSocietyHelper 0.8.2를 `build/runtime-sdk`에 설치해 사용한다. iiGraphicAdjust는 앱의 기존 0.4.0 계약에 맞는 `SDK/iiGraphicAdjust/build/stage` 패키지를 사용한다. 별도 설치본의 더 최신 패키지로 자동 교체하지 않는다.
# Inference SDK header precedence

The desktop MCP integration receives iiLocalDiffusion types through the
iiMultimodalAgent image-type interface. Both interfaces must use the explicitly
selected iiLocalDiffusion package as a normal include directory. Otherwise an
older header in the environment's `CPATH` can precede the selected package's
system include directory and make the headers disagree with the linked SDK.
When compile commands are exported, `Dreamscapes.SelectedInferenceHeaders`
checks the real product compile command with a conflicting temporary `CPATH`
header. It performs syntax checking only and does not launch the application.

## 2026-12-09 Dreamscapes 0.2.1 macOS 설치기

프로젝트 버전을 0.1.1에서 0.2.1로 올리고 iiSDKBuilder로 macOS arm64 앱을 빌드했다.
서명 전 별도의 배포 복사본에 누락된 FFmpeg 의존성을 포함하고 런타임 경로를 번들
내부로 정리했다. 38개 Mach-O 이미지의 의존 경로와 아키텍처, Developer ID 서명을
검사했다. 설치기에서 복원한 앱의 123개 파일·심볼릭 링크가 서명된 복사본과 일치한다.
Apple 공증과 스테이플 및 Gatekeeper 설치 평가를 통과한 패키지는 64,786,186바이트이고
SHA-256은 `ad45258f0e20edaf6e5caa02a017d31581fcbcc818d501426bdd8d43e3923edd`이다.
공개 설치기와 버전 관리된 비공개 보관본의 배포 결과는
[iisacc.com 설치기 아카이브](../../../Service/iisacc.com/docs/INSTALLER_ARCHIVE.md)를 따른다.

전체 CTest 173개 중 최초 실행은 171개 통과, 2개 실패였다.
`Dreamscapes.NativeSocietyDaemon`은 단독 재실행 세 번 모두 통과했다.
`Dreamscapes.NativeHomeSidebarWidget`은 프로그래밍 방식의 포커스를 키보드 포커스로
가정하는 기존 검사에서 실패했다. Tab·Shift-Tab 입력을 사용하는 별도 진단은 통과했지만
원래 실패를 통과로 바꾸지 않는다. 테스트에는 빌드가 선택한 iiSharedCanvas 런타임을
`DYLD_LIBRARY_PATH`로 명시했다. 기존 설치 앱을 교체하거나 실제 설치·앱 실행을
수행하지 않았으며, 패키지 검증은 기능 전체 검증을 뜻하지 않는다.

## Society 직접 관리 릴리스 준비

macOS arm64의 서명된 0.2.1 앱 이미지를 최초 설치 기준으로 보존하고, 0.2.2 앱
트리와 그 기준에만 적용되는 `iiapp1` 증분을 준비한다. Society가 앱을 직접 검증·적용하며
설치 패키지를 실행하지 않는다. 이 항목은 준비 중인 계약이며 실제 배포와 적용 성공은
별도의 확인 결과로 기록한다.

0.2.1의 서명된 기준본 사본에 0.2.2 변경분을 준비하고, 실행 잠금에 의한 교체 차단과
해제 후 Society 트랜잭션 적용을 확인했다. 적용 사본의 이미지 SHA-256은
`9403b9ad99b7e705c32dc3eda3677bcbc6f2c86b16d4d5eed9c1bc5b7115b4f4`이고,
서명과 Gatekeeper 평가가 통과했다. 독립 작업자와 실제 설치된 앱은 이 시험에 사용하지
않았으며, 실제 제거·재설치와 운영 업데이트 목록 등록은 미완료이다.

공개 HTTPS의 0.2.1 `iiapp1` 전체 해시를 확인하고 Society의 직접 설치 함수를 이용해
격리된 비공개 디렉터리에 배치했다. 배치 전후 서명, 설치 결과 해시·Gatekeeper 평가,
실행 잠금 생성과 기존 대상 덮어쓰기 거부가 통과했다. 다운로드는 별도 검증 도구가
수행했으며 실제 Society 창과 사용자 설치 경로는 이 시험에 사용하지 않았다.

## 2026-12-11 Dreamscapes 0.3.2 macOS 배포

운영 중이던 0.2.2에서 0.1.0을 더해 0.3.2로 올렸다. Apple Silicon과
macOS 27.2 이상을 대상으로 하며, `resources/iiSDKBuilder/macos-release.json`은
현재 제품이 사용하는 정적 SDK 연결을 명시적으로 허용한다. 실제 선택된 LVUI와
연쇄 의존성을 분리된 앱 복사본에 모으고 호스트 전용 경로를 제거한 다음,
iiSDKBuilder의 앱 빌드·패키지·설치기 생성이 통과했다. 빌더의 애드혹 결과와
별도로 최종 배포 앱 및 설치기를 Developer ID로 서명하고 Apple 공증을 받았다.

- 앱 이미지: [Dreamscapes 0.3.2 iiapp1](https://downloads.iisacc.com/archive/dreamscapes/macos-arm64/0.3.2/Dreamscapes-0.3.2.iiapp), 236,878,675바이트, SHA-256 `9cdd88bbb64f717124fc85139377bc3165f33fa24c6cd955fc2553905470cb53`.
- 설치기: [Dreamscapes 0.3.2 pkg](https://downloads.iisacc.com/archive/dreamscapes/macos-arm64/0.3.2/iisacc-Dreamscapes-0.3.2-macos-arm64.pkg), 54,013,412바이트, SHA-256 `92691b90c0b9c27e557b0594a61f28afd3c584c05b17a2c02deca76736e1e42f`.
- 0.2.1 및 0.2.2의 서명된 기준 앱 각각에 대한 `iiapp1` 변경분을 만들고, 복원한 앱의 대상 해시·서명·공증·Gatekeeper 평가를 확인했다.
- 전체 공개 다운로드의 크기와 해시는 원본과 일치했다. 운영 업데이트 카탈로그와 공개 제품 목록은 0.3.2를 가리킨다.

GUI 창과 실제 애플리케이션 실행이 필요한 4개 검사를 제외한 자동 검사 171개가
통과했다. 실제 사용자 설치본의 업데이트, 앱 실행 및 모델 생성은 수행하지 않았다.

## 2026-12-12 Dreamscapes 0.3.3 macOS 배포

Dreamscapes 버전을 0.3.2에서 0.3.3으로 높여 Apple Silicon과 macOS 27.2 이상을 대상으로 게시했다. 앱과 설치기는 Developer ID로 서명하고 Apple 공증 및 Gatekeeper 검사를 통과했다. 배포 앱의 연쇄 라이브러리를 정리한 복사본으로 iiSDKBuilder 앱 빌드·패키징·설치기 생성도 통과했다.

- [Society용 앱 이미지](https://downloads.iisacc.com/archive/dreamscapes/macos-arm64/0.3.3/Dreamscapes-0.3.3.iiapp): 248,314,995바이트, SHA-256 `f4856c8fb83dcf61b032f0454a92525c07846acb5c1b56886ac1eb9b57fa8892`.
- [설치기](https://downloads.iisacc.com/archive/dreamscapes/macos-arm64/0.3.3/iisacc-Dreamscapes-0.3.3-macos-arm64.pkg): 55,497,427바이트, SHA-256 `25197cf966391f0d4c6d78b4bfb07efc0c937db4091b67aa1f40821f8314958d`.
- 0.2.1·0.2.2·0.3.2 기준 `iiapp1` 변경분을 각각 복원해 대상 이미지 식별자와 서명, 공증, Gatekeeper 평가를 확인했다. 공개 HTTPS 다운로드의 전체 크기와 해시도 일치했다.
- 창 실행이 필요한 세 검사를 제외한 Dreamscapes 자동 검사 174개와 Society의 설치·업데이트 관련 검사 7개가 통과했다. 실제 사용자의 설치본 교체와 앱 GUI 실행은 수행하지 않았다.

이 빌드의 `DREAMSCAPES_ENABLE_LICENSE_VERIFICATION`은 `OFF`이며 라이선스 검증을 활성화한 배포본이 아니다.

---
수정: Codex (OpenAI Codex) · 2026-12-09 16:01 KST · 0.2.1 빌드·배포와 검증 범위 기록
수정: Codex (OpenAI Codex) · 2026-12-11 00:55 KST · Society 증분 대상 릴리스의 준비 범위 명시
수정: Codex (OpenAI Codex) · 2026-12-11 03:17 KST · 서명 사본의 증분 트랜잭션 결과와 실제 설치 검증 한계 기록
수정: Codex (OpenAI Codex) · 2026-12-11 03:25 KST · 공개 기준 이미지의 격리 직접 설치 결과 기록
수정: Codex (OpenAI Codex) · 2026-12-11 21:42 KST · Dreamscapes 0.3.2 유통과 검증 결과 기록

수정: Codex (OpenAI Codex) · 2026-12-12 03:16 KST · Dreamscapes 0.3.3 배포와 검증 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-09T16:01:48+09:00 | 0.2.1 빌드·배포와 검증 범위 기록
- 변경: Codex | 2026-12-11T00:55:00+09:00 | 0.2.1 기준과 0.2.2 증분 대상의 준비 계약 기록
- 변경: Codex | 2026-12-11T03:17:18+09:00 | 격리된 0.2.1 → 0.2.2 서명 앱 트랜잭션 검증 결과 기록
- 변경: Codex | 2026-12-11T03:25:28+09:00 | 공개 0.2.1 이미지의 격리 직접 설치와 검증 한계 기록
- 변경: Codex | 2026-12-11T21:42:45+09:00 | Dreamscapes 0.3.2 유통과 검증 결과 기록
- 변경: Codex | 2026-12-12T03:16:26+09:00 | Dreamscapes 0.3.3 배포와 검증 결과 기록

---
수정: Codex (OpenAI Codex) · 2026-12-12 07:55 KST · 설치 이름과 기존 설치 보호, 빌드 입력 경로를 기록한다.

- 변경: Codex | 2026-12-12T07:55:52+09:00 | 설치 이름과 기존 설치 보호, 빌드 입력 경로를 기록한다.

---
수정: Codex (GPT-6) · 2026-12-18 18:02 KST · macOS 직접 배포의 명시적 런타임 스냅샷과 번들 내부 의존성 검증 기록
수정: Codex (GPT-6) · 2026-12-18 18:43 KST · Dreamscapes 0.3.4 운영 업데이트와 검증 범위 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-18T18:02:30+09:00 | macOS 배포 번들의 동적 라이브러리 고정과 호스트 경로 배제 계약을 기록한다.
- 변경: Codex | 2026-12-18T18:34:00+09:00 | 번들 심볼과 시험용 런타임 검색 경로의 검증 계약을 추가한다.
- 변경: Codex | 2026-12-18T18:43:47+09:00 | 0.3.4 운영 업데이트와 정적·자동 검증의 범위를 기록한다.
