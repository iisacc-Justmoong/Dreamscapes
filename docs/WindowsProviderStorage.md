# Windows 저장소 경계 검증

실패 진단 보고서의 부모 경로는 iiFileProvider Native `File::write`가 준비하며, 게시·결과
검토 내보내기 폴더는 `createDirectories`와 `createDirectory`로 생성한다. 파일 생성 소유권을 지키며
기존 디렉터리 충돌의 실패 처리, 오류 보고와 원자적 보고서 게시는 유지한다.
실패 보고서의 완성된 JSON은 Native `File::write`로 게시한다. Windows에서 미리보기나
읽기 스냅샷이 열린 동안에도 기존 보고서를 원자적으로 교체하는 저장 계약을 사용한다.

`Dreamscapes.ReviewExport`는 내보내기 성공·부분 실패·잘못된 부모 경로와 기존 사용자
파일 보존을 검사한다. `iiFileProvider.workspace_creation`은 이 제품을 포함한 실제
Workspace 소스에서 provider를 우회하는 런타임 파일 생성이 남아 있는지 검사한다.
두 검사를 실제 Windows 실행과 소스 경계 검사로 구분하여 기록한다.

`tests/provider-storage`는 설치된 SDK로 수정된 실패 보고서 저장과 결과 내보내기를
독립 빌드·실행하며, 게시 검토 어댑터의 실제 번역 단위도 컴파일한다. 보고서 검사는
중첩 Unicode 경로, 원자적 교체, 저장 실패 시 원래 오류와 기존 사용자 바이트 보존을
확인한다. 이 소비자 검증은 전체 GUI 앱의 빌드·실행 결과와 구분한다.
보고서는 이전 읽기 스냅샷을 열린 채로 유지하면서 32회 연속 교체한다. 새로 연 파일은
새 revision 전체를 반환하고, 기존 스냅샷은 이전 바이트를 계속 반환해야 한다.
