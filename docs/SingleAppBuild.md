<a id="single-app-build-contract"></a>

# 단일 앱 빌드 계약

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

---
수정: Codex (OpenAI Codex) · 2026-12-09 16:01 KST · 0.2.1 빌드·배포와 검증 범위 기록

## 작성·변경 기록

- 변경: Codex | 2026-12-09T16:01:48+09:00 | 0.2.1 빌드·배포와 검증 범위 기록
