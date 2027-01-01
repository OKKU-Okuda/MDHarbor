# Codex 및 Claude Code 프로젝트 스킬

[MDHarbor](../../README.md) · [Markdown 지원 형식](Markdown.md) · [Unreal MCP](UnrealMcp.md)

## 스킬 선택

| 스킬 | 용도 |
| --- | --- |
| [`mdharbor-import`](../../.agents/skills/mdharbor-import/SKILL.md) | Markdown을 준비하고 가져오기 전에 새 문서나 시트를 미리 봅니다. |
| [`mdharbor-export`](../../.agents/skills/mdharbor-export/SKILL.md) | 게시된 Markdown을 내보내고 포함할 첨부 파일을 확인합니다. |
| [`mdharbor-mcp`](../../.agents/skills/mdharbor-mcp/SKILL.md) | Unreal MCP에 연결하여 격리된 세션에서 편집을 시험합니다. |
| [`mdharbor-references`](../../.agents/skills/mdharbor-references/SKILL.md) | 에셋, C++ 멤버, 블루프린트 핀을 찾아 양방향 링크를 확인합니다. |

## 현재 프로젝트에 설치하기

1. `.uproject` 파일이 하나 있는 프로젝트 루트의 `Plugins/MDHarbor/`에 플러그인을 배치합니다. 숨김 폴더인 `.agents`와 `.claude`도 포함합니다.
2. MDHarbor의 톱니바퀴에서 **환경 설정 → AI 스킬 → 상태 확인**을 선택합니다. 파일을 수정하지 않고 프로젝트의 파일별 변경 예정 사항을 표시합니다.
3. 카드 하나가 스킬 하나에 해당합니다. **파일**을 펼쳐 대상 경로를 확인하고 Codex, Claude Code 또는 둘 다 선택하세요. 한쪽에 로컬 편집이 있어도 다른 쪽만 업데이트할 수 있습니다. 적용 후 프로젝트 루트에서 새 도우미 세션을 여세요.

설치 시 프로젝트 파일만 복사합니다. 편집 전에 UE 5.9에서 대상 프로젝트를 열고 MDHarbor와 Unreal MCP를 활성화하세요. 본문을 보내기 전에 프로젝트를 확인하세요. MCP 내보내기는 Markdown과 첨부 파일 이름을 반환합니다. 미디어가 포함된 폴더는 에디터에서 저장한 버전을 내보내세요.

## 에디터 시작 시 업데이트 확인

시작 시 확인은 기본으로 켜져 있습니다. 수동으로 확인하려면 AI 스킬 페이지에서 끄세요. 이 설정은 현재 사용자와 프로젝트에만 적용됩니다. 로컬 파일만 비교하며 자동 다운로드나 설치는 하지 않습니다.

설치된 스킬이 지원되는 이전 배포본과 일치하여 업데이트할 수 있으면 UE 오른쪽 아래에 알림이 나타납니다. **AI 스킬 검토**를 선택하면 다시 확인합니다. 설치하지 않은 스킬은 알림을 표시하지 않습니다. CRLF를 LF로 맞춘 UTF-8의 SHA-256을 검증합니다. 원본 패키지 변경, 로컬 편집, 차단된 경로 또는 오래된 미리 보기가 있으면 해당 업데이트가 중지됩니다. 파일을 비교하여 필요한 변경을 직접 병합하세요.

## 수동 설치 및 비교

플러그인에서 필요한 스킬 폴더를 프로젝트 루트의 동일한 상대 경로로 복사하세요. Codex 메타데이터, 도우미 스크립트와 하위 폴더를 모두 유지합니다. 개인 스킬 폴더는 변경하지 않습니다. 예제는 플러그인의 PowerShell 스크립트를 사용하므로 숨김 폴더도 남겨 두세요.

- [Codex](../../.agents/skills/mdharbor-import/agents/openai.yaml) · `.agents/skills/<skill>/`
- [Claude Code](../../.claude/skills/mdharbor-import/SKILL.md) · `.claude/skills/<skill>/`

프로젝트 루트에서 예제 경로를 카드에 표시된 경로로 바꿔 차이를 확인하세요. Git 종료 코드 1은 차이가 있다는 뜻입니다.

```powershell
$file = '.agents/skills/mdharbor-import/SKILL.md'
git diff --no-index -- $file "./Plugins/MDHarbor/$file"
```

## 새 세션에서 시도하기

> `$mdharbor-import` `Incoming/Building.md` 가져오기를 미리 보고 문서 ID와 첨부 목록을 보여 줘. 적용 전 멈춰 줘.

> `/mdharbor-export` 게시된 문서를 내보낼 때 필요한 이미지를 알려 줘. 초안은 유지해 줘.
