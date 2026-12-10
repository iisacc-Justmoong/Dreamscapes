# Dreamscapes 에이전트 진입점

- 프로젝트와 Workspace의 적용 지침은 [AGENTS.md](AGENTS.md)에서 확인한다.
- 실제 애플리케이션 소스는 `App/Dreamscapes/`에 있으며, 네이티브 화면은 LVUI와 iiGUI를 사용한다. 기존 사용자 변경과 진행 중인 작업을 보존한다.
- 현재 메인 홈의 구성, Society 데이터 연결, 설정 복원과 검증 범위는 [네이티브 홈 문서](docs/NativeHomeWorkspace.md)를 따른다. 관련 문서와 에이전트용 JSON은 [문서 색인](docs/agent-index.json)에서 찾는다.
- 빌드와 자동 검사는 프로젝트의 `build/`를 사용한다. 실제 앱 실행, 수동 GUI 조작과 서비스 환경 검증은 사용자 요청이 있을 때만 수행한다.

---
작성: Codex (GPT-6) · 2026-12-10 21:42 KST

## 작성·변경 기록

- 작성: Codex | 2026-12-10T21:42:06+09:00 | 프로젝트 지침과 현재 홈 문서를 연결하는 에이전트 진입점 추가
