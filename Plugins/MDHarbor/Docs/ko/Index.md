# MDHarbor 문서

[English](../en/Index.md) · [日本語](../ja/Index.md) · [简体中文](../zh-Hans/Index.md) · **한국어** · [Français](../fr/Index.md) · [Deutsch](../de/Index.md) · [Español](../es/Index.md) · [Português (Brasil)](../pt-BR/Index.md) · [변경 기록](../../CHANGELOG.md)

Unreal 에셋과 Markdown 명세서를 오가며 편집하세요. 문서 하나를 여러 시트로 나눌 수 있고 각 시트는 외부 편집기에서도 열리는 텍스트 파일입니다.

## 첫 문서 만들기

1. Unreal Engine 5.9 C++ 프로젝트의 `Plugins/MDHarbor/`에 플러그인을 넣으세요. 활성화한 후 **Development Editor**를 빌드합니다. 창 메뉴에서 MDHarbor를 열거나 콘솔에서 `MDHarbor.Open`을 실행하세요.
2. 왼쪽 위의 **+**로 문서를 만듭니다. 편집 모드에서 빈 줄에 `/table`을 입력하고 확인합니다. `B2`를 클릭해 글을 쓴 뒤 **셀 선택**을 누릅니다. 주소 옆의 **행**, **열**, **셀** 메뉴에서 작업을 고르세요. `Ctrl+S`로 저장하고 읽기 화면으로 돌아갑니다. `Ctrl+P`로 검색하고 `F5`로 다시 불러옵니다.
3. 톱니바퀴로 환경 설정을 열면 Mermaid를 켜고 검증된 렌더러를 설치할 수 있습니다. 설치 전에도 원문을 편집하고 내보낼 수 있습니다.

## 작업별 안내

- [시트 정리, 목록 중첩, 셀 병합 및 채우기 핸들 사용](Guide.md)
- [지원하는 Markdown, HTML, 미디어, 정렬 및 참조 링크 확인](Markdown.md)
- [JSON과 Markdown을 관리하고 무시 규칙 구성 및 시트 업데이트](SourceControl.md)
- [Codex 및 Claude Code 프로젝트 스킬 설치](Skills.md)
- [Unreal MCP로 파일 가져오기, 참조 확인 및 입력 재현](UnrealMcp.md)
- [명령, 미리 보기 및 설정을 제공하는 편집기 확장 개발](Extending.md)
- [번역 편집 및 현지화 리소스 다시 빌드](Localization.md)
- [편집기 자동화 테스트 및 오프라인 검사 실행](Testing.md)
- [런타임 파일 및 타사 고지 확인](ThirdParty.md)

[MDHarbor](../../README.md) · [자체 제작 자료의 라이선스 (MIT)](../../LICENSE)
