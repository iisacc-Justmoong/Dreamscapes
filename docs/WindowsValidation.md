# Windows 실행 검증

## 현재 Windows x64 빌드 진입점

`resources/iiSDKBuilder/windows-x64.json`은 MSVC x64와 Ninja로 LVUI 네이티브 앱을 구성한다. Workspace 루트에서 Windows x64 개발 환경과 대상용 SDK를 준비한 후 다음 명령을 사용한다.

```powershell
. ./SDK/Windows/Enter-DevEnvironment.ps1
python ./SDK/Windows/BuildApplication.py ./Product/Dreamscapes/resources/iiSDKBuilder/windows-x64.json
```

Visual Studio C++ 도구, CMake 3.31 이상, Ninja, Python, iiSDKBuilder, 일치하는 Windows x64 iiSDK 패키지와 외부 의존성이 필요하다. 특히 `iiSharedCanvasNative`, `iiLocalDiffusion`, `iiAccountManagerNative`, `iiLicenseManagerPresentation` 및 `iiVisualCodec`의 Image·Video 구성 요소가 필요하다. 영상 기능의 FFmpeg 개발 패키지는 같은 Windows 대상이어야 하며 pkg-config 경로를 제공한다. `CMAKE_PREFIX_PATH`에 대상 설치 경로를 두고 필요한 경우 네이티브 패키지의 별도 prefix도 추가한다. 공통 스크립트는 이 경로들과 `PKG_CONFIG_PATH`·`PKG_CONFIG_LIBDIR`을 iiSDKBuilder 키트로 전달한다. `VCPKG_ROOT`의 도구체인이 존재하면 `x64-windows`를 사용한다.

Windows에서는 Workspace에 남은 다른 플랫폼용 codec·계정·라이선스 스테이지를 우선 선택하지 않는다. 빌드 산출물과 로그는 프로젝트 `build/iiSDKBuilder/` 아래에 둔다. 빌드 결과를 개발 환경에서 직접 실행할 때에는 빌더가 생성한 `build/iiSDKBuilder/kits/windows-x64/Release/prefix/iiSDKCore/bin`과 선택한 SDK 런타임 디렉터리가 PATH에 있어야 한다. 이 구성은 CTest 시험 모음, 앱 실행, 패키지 생성과 설치를 요청하지 않는다. 기존 Windows MCP listener는 구현되어 있지 않다.

2026-12-13에는 MSVC x64 네이티브 제품 대상을 빌드하고 명령행과 실제 창의
시작·종료를 확인했다. 네 번째 Windows 미리보기 설치기의 156개 파일을 관리 추출해
대조했으며, 추출한 실행 파일로 격리된 환경에서 Hello World 시험 창을 열고 정상
종료했다. 설치기 자체는 설치하지 않았고 전체 제품 화면·기능이나 모델 추론이
검증되었다는 뜻은 아니다.

`BUILD_TESTING=ON`인 제품 구성에서 `Dreamscapes.NativeLicensePolicy`는 서명된 시험
토큰과 가짜 라이선스 공급자를 사용해 체험·유료 상태 및 만료 시점을 확인한다.
기본 검증 시각과 같은 값을 명시한 검증도 비교한다. 이 시각은 MSVC가 기본 인수로
사용할 수 있도록 네임스페이스 범위의 상수로 둔다. 2026-12-13 Windows MSVC에서
수정 전 컴파일 오류를 확인했고 수정 후 해당 테스트를 빌드하여 1/1 통과했다.
이는 실제 계정, 활성화 서비스 또는 설치본 검증이 아니다. Release 테스트의
단언문을 켜는 설정과 선택된 SDK DLL 경로는 시험 환경에서 별도로 확인해야 한다.

`Dreamscapes.NativeShapeTool`, `Dreamscapes.NativeTextTool`과
`Dreamscapes.NativeElementsPanel`은 벡터 경로와 문서 동작을 검증한다. 시험의
`iiSharedCanvas::LineTo`는 같은 이름의 Windows API와 구분한다.
`Dreamscapes.NativeSocietyModels`는 뷰 라이브러리 없이 모델 목록과 저장소 소스를
직접 빌드하므로 사용하는 `iiJson::CoreValue`를 시험 대상에 명시적으로 연결한다.
이러한 단위 시험은 실제 편집 화면이나 모델 추론의 대체 검증이 아니다.

이미지와 영상 생성 결과를 저장하기 전에 Society 루트와 컨테이너 식별자를 다시
검증한다. Windows에서 같은 경로의 슬래시 표기가 달라 저장을 거부하던 문제를
해결하기 위해 모델 선택과 결과 저장에 같은 일반 UTF-8 경로 표현을 사용한다.
경로 또는 식별자가 실제로 바뀐 경우는 계속 거부하며, 생성 시험은 가짜 워커와
격리된 파일을 사용하므로 실제 모델 추론을 검증하지 않는다.

2026-12-13 Windows MSVC 제품 구성의 CTest는 112/112 성공했다.
`Dreamscapes.NativeViewAppBinary`는 MSVC 링커의 PE 검사로 앱 실행 파일의 직접
정적·지연 로딩 DLL 의존성을 읽고 Qt·LVRS와 제거된 iiSocialIntegration DLL을
거부한다. 이번 실행에서는 직접 의존성 42개를 검사했다. 링커를 사용할 수 없는
Windows 구성에서는 이 검사를 명시적으로 생략한다. 이 검사는 간접 의존성,
실행 중 동적 로딩이나 실제 기능 동작을 검증하지 않는다. 별도로 기존 공개 MSI를
추출하여 도달 가능한 PE 파일 57개의 정적·지연 의존성을 검사했다.
금지 DLL을 정적 및 지연 방식으로 연결한 별도 시험 실행 파일 두 개가 모두
거부되는 것도 확인했다. 네 렌더러 경계 시험의 Mach-O 의존성 하위 검사는
macOS 전용으로 생략되었다. 모델 목록은 일시적인 스냅샷 변경, 지속 변경,
취소, 저장소 전환과 제공자 오류를 검사했고 동일 시험을 10회 연속 실행했다.
이 결과는 실모델·GPU 추론이나 전체 제품 GUI 흐름의 성공을 뜻하지 않는다.

아래 내용은 이전 Windows 구성에 대한 기록으로, 새 MSVC/LVUI 빌드의 완료 근거가 아니다.

Windows 빌드는 C++23, Qt 6.8.3 MinGW와 현재 iiSharedCanvas 0.28을 사용한다. 존재하지 않는 0.26 요구를 실제 SDK 버전으로 정정하였다. 정적 래스터/벡터 편집은 StaticBitmapLayer와 StaticVectorLayer를 사용하며 layerSource의 값 반환을 지역 변수에 보관하여 유효한 참조로 접근한다. 편집기 회귀 테스트와 실제 GUI 실행으로 확인한다.

FFmpeg는 https://ffmpeg.org/download.html 에 연결된 gyan.dev Windows 9.0.2 essentials를 사용한다. 배포 checksum과 SHA-256을 대조하였다. ffmpeg.exe와 ffprobe.exe 경로를 CMake와 실행 PATH 모두에 둔다.

HomeCanvas의 소멸자는 라이브러리에서 한 번 정의한다. MinGW LTO에서 GUI 테스트와 moc 가상 함수 테이블의 중복 약한 심볼이 제거되는 링크 오류를 방지하며 HomeCanvas 및 GUI 런타임 테스트로 확인한다.

리다이렉트·캐시 마이그레이션 회귀는 Windows .lnk 바로가기 대신 CreateSymbolicLinkW로 실제 NTFS 링크를 생성한다. 디렉터리 링크는 RemoveDirectoryW로 링크 자체만 제거한다.

Windows에서는 CMake 파일에 삽입하는 경로를 슬래시 형식으로 정규화하여 역슬래시의 CMake 이스케이프 해석을 방지한다. GUI 회귀 테스트는 실제 Windows QPA로 실행한다.

생성 통합 테스트는 네이티브 경로 구분자를 정규화하여 격리 작업 디렉터리를 검사한다. 여러 실제 Python worker를 실행하는 Generation 집계 테스트에는 Windows 초기 실행 시간을 반영한 300초 상한을 사용하며, 개별 작업 완료 제한은 유지한다.

이미지·영상 worker의 Windows 실행 가능 여부는 Python 스크립트와 실제 인터프리터를 함께 확인한다. 드라이브 문자로 시작하는 LoRA 및 참조 이미지 경로는 URL 스킴 판정 이전에 로컬 절대 경로로 해석한다. 구버전 작업 파일 정리는 NTFS 디렉터리 링크 자체를 RemoveDirectoryW로 제거하며 링크가 가리키는 Models를 순회하지 않는다. Generation의 영상 worker·LoRA·출력 경로·구버전 정리 회귀로 검증한다.

Windows에서 네이티브 checkpoint 엔진이 제공되면 기본 이미지 생성 경로로 사용한다. IILD_GENERATOR_EXECUTABLE로 지정한 사용자 worker는 우선하며, 모델 파일이 없는 환경에서는 실제 유료·다운로드 모델 추론을 성공으로 간주하지 않는다.

---

## 작성·변경 기록

- 변경: Codex | 2026-12-12T17:40:10+09:00 | 현재 Windows x64 빌드 진입점, 의존성과 검증 범위를 기록함.
- 변경: Codex | 2026-12-13T13:38:45+09:00 | MSVC 실행 및 라이선스 회귀 검증 범위를 기록함.
