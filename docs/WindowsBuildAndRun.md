# Dreamscapes: Windows 빌드 및 실행

> 이 문서는 2026-10-19의 이전 Qt/LVRS 제품에 대한 역사적 기록이다.
> 아래 명령과 의존성은 현재 LVUI 네이티브 앱의 빌드 지침이나 검증 결과가 아니다.
> 현재 제품의 진입점과 의존성은 [README](../README.md)를 따른다.

canvas 편집과 로컬·Society 이미지 생성 흐름을 결합하는 LVRS/Qt Quick 제품이다.

검증 기록 갱신: `2026-10-19T22:13:55+09:00`. 소스 기준 commit: `eee8d5d22a62ab8c9f42445ce40bf761c5f1a147`.

## 현재 검증 상태

실행 미완료이다. 선행 의존성 `iiSocietySync`, `iiSocietyHelper`, `iiSocietyGeneration`, `iiLocalLLM`, `LVRS`, `iiSocietyContainer`, `iiPhotoLibrary`의 검증된 Windows 설치가 준비되지 않아 이번 작업에서는 제품/SDK 구성·빌드·실행을 진행하지 않았다.

## 이 프로젝트의 의존성과 실행 범위

선행 workspace SDK는 다음과 같다. 각각의 Windows 지침에 따라 실행 검증과 설치를 완료한 뒤 진행한다.

- [LVRS](../../../SDK/LVRS/docs/WindowsBuildAndRun.md)
- [iiColorManager](../../../SDK/iiColorManager/docs/WindowsBuildAndRun.md)
- [iiFileProvider](../../../SDK/iiFileProvider/docs/WindowsBuildAndRun.md)
- [iiGraphicAdjust](../../../SDK/iiGraphicAdjust/docs/WindowsBuildAndRun.md)
- [iiLocalDiffusion](../../../SDK/iiLocalDiffusion/docs/WindowsBuildAndRun.md)
- [iiLocalLLM](../../../SDK/iiLocalLLM/docs/WindowsBuildAndRun.md)
- [iiPaintEngine](../../../SDK/iiPaintEngine/docs/WindowsBuildAndRun.md)
- [iiPhotoLibrary](../../../SDK/iiPhotoLibrary/docs/WindowsBuildAndRun.md)
- [iiSharedCanvas](../../../SDK/iiSharedCanvas/docs/WindowsBuildAndRun.md)
- [iiSocietyContainer](../../../SDK/iiSocietyContainer/docs/WindowsBuildAndRun.md)
- [iiSocietyGeneration](../../../SDK/iiSocietyGeneration/docs/WindowsBuildAndRun.md)
- [iiSocietyHelper](../../../SDK/iiSocietyHelper/docs/WindowsBuildAndRun.md)
- [iiSocietySync](../../../SDK/iiSocietySync/docs/WindowsBuildAndRun.md)

- Qt 6.8.3 EXACT의 Quick/QuickControls2/QuickDialogs2/Multimedia 등과 아래 SDK들이 필요하다.
- CMake는 iiSharedCanvas 0.31.0, iiGraphicAdjust 0.4.0, iiColorManager 0.1.0을 EXACT로 요구한다. 현재 설치 버전과 다를 수 있으며 이번 실행에서는 의존성 게이트로 configure를 실행하지 않았다.
- ffmpeg·ffprobe 및 설치된 `iild-generate`의 Windows launcher가 필요하다. 실제 생성은 Python 패키지와 모델의 별도 준비가 필요하다.

프로젝트별 Windows 조건은 다음과 같다.

- 제품 CMake는 iild-generate의 `--help`와 `--backend local --help`를 실행하여 필수 옵션을 확인한다. 런처가 실행되지 않으면 configure도 실패한다.
- 생성 가중치와 사진·카메라 권한을 포함한 실제 제품 기능은 주 앱의 시작 여부와 별도로 확인해야 한다.

## 환경 준비

PowerShell에서 이 프로젝트 루트로 이동한 뒤 순서대로 실행한다. workspace 배치는 `Workspace/SDK/<이름>` 또는 `Workspace/Product/<이름>`을 전제로 한다.

검증 도구는 MSVC 19.51 x64, Windows SDK 10.0.28000, CMake 4.4.4, Ninja 1.13.2이다. 개발 shell은 빌드 재현을 위해 Python 3.14.8을 선택하며 시스템 기본 Python 3.15.0과 구분한다.

```powershell
$ErrorActionPreference = 'Stop'
$project = (Get-Location).Path
$workspace = (Resolve-Path -LiteralPath '../..').Path
. (Join-Path $workspace 'Tools/Enter-DevEnvironment.ps1')
Set-Location -LiteralPath $project
$python = (Join-Path $workspace 'Tools/Python314/tools/python.exe').Replace('\', '/')
$toolchain = (Join-Path $workspace 'Tools/vcpkg/scripts/buildsystems/vcpkg.cmake').Replace('\', '/')
$msvcInclude = (Join-Path $workspace 'Tools/WindowsMsvcPrefix.cmake').Replace('\', '/')
$prefix = (Join-Path $env:USERPROFILE '.local/Product/Dreamscapes').Replace('\', '/')
```

`Enter-DevEnvironment.ps1`은 Qt MSVC kit, vcpkg, 설치된 SDK의 검색 경로와 UTF-8 설정을 준비한다. `CMAKE_PREFIX_PATH`의 디렉터리 존재만으로 의존성 검증을 대신하지 않는다. 선행 SDK의 실행 검사와 설치를 먼저 완료해야 한다.

## 구성과 빌드

다음은 선행 의존성을 복구한 뒤 실행할 절차이다. 현재 이 프로젝트에서 성공한 명령이라는 의미는 아니다. 버전 EXACT 요구도 함께 확인한다.

```powershell
$configure = @(
    '-S', '.', '-B', 'build', '-G', 'Ninja'
    '-DCMAKE_BUILD_TYPE=Release'
    '-DCMAKE_C_COMPILER=cl.exe'
    '-DCMAKE_CXX_COMPILER=cl.exe'
    "-DCMAKE_INSTALL_PREFIX=$prefix"
    "-DCMAKE_PREFIX_PATH=$env:CMAKE_PREFIX_PATH"
    "-DCMAKE_TOOLCHAIN_FILE=$toolchain"
    '-DVCPKG_TARGET_TRIPLET=x64-windows'
    "-DCMAKE_PROJECT_INCLUDE=$msvcInclude"
    "-DPython3_EXECUTABLE=$python"
    "-DPython_EXECUTABLE=$python"
    '-DQt6_DIR=C:/Qt/6.8.3/msvc2022_64/lib/cmake/Qt6'
    '-DBUILD_TESTING=ON'
    "-DDREAMSCAPES_DIFFUSION_PYTHON_EXECUTABLE=$python"
)
& cmake @configure
if ($LASTEXITCODE -ne 0) { throw 'CMake 구성 실패' }
& $python (Join-Path $workspace 'Tools/Configure-WindowsNinja.py') (Join-Path $project 'build')
if ($LASTEXITCODE -ne 0) { throw 'Ninja MSVC 의존성 설정 실패' }
cmake --build build --config Release --parallel 4
if ($LASTEXITCODE -ne 0) { throw '빌드 실패' }
```

모든 생성 파일은 이 프로젝트의 `build/` 아래에 둔다. 기존 캐시가 다른 compiler 또는 generator를 사용한다면 같은 구성 인수에 `--fresh`를 추가하여 다시 구성한다. MSVC 키트와 MinGW 또는 Debug/Release 라이브러리를 혼합하지 않는다.

`WindowsMsvcPrefix.cmake`와 `Configure-WindowsNinja.py`는 MSVC include 출력 언어를 Ninja에 맞추고 UTF-8 실행 manifest를 적용한다. 빌드 병렬도는 4로 제한하며 실행 검사는 직렬로 수행한다.

## 실행과 확인

canvas·editor·생성 요청·이미지 export·모델 launcher와 주 앱 시작을 검증하도록 구성한다.

```powershell
$dllDirectories = @(Get-ChildItem -LiteralPath build -Recurse -Filter '*.dll' -File |
    Select-Object -ExpandProperty DirectoryName | Sort-Object -Unique)
$env:PATH = (@($dllDirectories) + @($env:PATH)) -join ';'
$env:QSG_RENDER_LOOP = 'basic'
ctest --test-dir build -C Release --output-on-failure --parallel 1 --no-tests=error
if ($LASTEXITCODE -ne 0) { throw '전체 실행 검사 실패' }
```

현재 선행 의존성이 해결되지 않아 이 빌드의 CTest 목록은 생성되지 않았다. 성공적으로 구성한 뒤 `ctest --test-dir build -N`으로 테스트 등록을 확인한다. 테스트 0개는 실행 성공으로 처리하지 않는다.

전체 테스트가 성공하면 Windows 데스크톱에서 주 앱을 실행한다. offscreen 환경을 앱에 강제로 적용하지 않는다.

```powershell
Remove-Item Env:QT_QPA_PLATFORM -ErrorAction SilentlyContinue
& .\build\bin\Dreamscapes.exe
```

주 창 표시·종료뿐 아니라 제품의 핵심 기능도 실제 데이터와 장치로 확인해야 한다. 현재 문서의 미검증 상태는 이 명령만 제시하여 해소되지 않는다.

## 설치와 배포 범위

현재 제품 CMake에는 Windows 제품 install rule이 없다. 위 `build/bin` 실행은 개발 환경의 Qt·SDK DLL 검색 경로를 사용하는 절차이다. `cmake --install`의 종료 코드만으로 제품 설치 성공을 판정할 수 없다.

독립 배포본을 만들 때는 주 실행 파일, daemon·보조 실행 파일, Qt QML module/plugin, workspace SDK 및 제3자 DLL의 전체 의존성을 수집하고 개발 PATH 없이 설치 위치에서 다시 실행해야 한다. 현재는 선행 SDK 실행이 막혀 해당 배포·설치 검증을 완료하지 않았다.

## 검증 근거

- 빌드 정의: [CMakeLists.txt](../CMakeLists.txt)와 프로젝트 테스트 등록이다.
- 이번 실행 결과: [runtime-verification.json](../../../build/maintenance/20261019-215501-windows-guides/runtime-verification.json)이다.
- 프로젝트별 실행 로그와 JUnit은 같은 검증 디렉터리에 보관한다. 로그의 종료 코드, 실패·skip 목록과 실제 실행 범위를 함께 확인한다.

---
수정: Codex (GPT-6) · 2026-12-13 22:28 KST · 이전 Windows 지침의 역사적 범위를 명시

## 작성·변경 기록

- 변경: Codex | 2026-12-13T22:28:38+09:00 | 현행 네이티브 제품과 이전 Qt/LVRS 기록을 구분한다.
