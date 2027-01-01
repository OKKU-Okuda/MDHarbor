# MDHarbor 검증

[사용 안내](Guide.md) · [Unreal MCP](UnrealMcp.md) · [버전 관리](SourceControl.md) · [언어 목록](../../README.md)

> 개발 스크립트는 MDHarbor 저장소 루트에 있습니다. 저장소 전체를 받은 후 `Plugins/MDHarbor`에서 예제를 실행하세요. [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

## 에디터 자동화 테스트

UE 5.9 프로젝트의 **Development Editor** 타깃을 빌드합니다. [MDHarborTests](../../Source/MDHarborTests/Private)는 `PostEngineInit` 단계에서 등록됩니다. Session Frontend를 사용하거나 에디터 콘솔에 다음 명령을 입력합니다.

```text
Automation RunTests MDHarbor.
```

별도의 무인 실행은 `Plugins/MDHarbor/`에 플러그인을 설치하고 `UE_ROOT`에 `Engine`을 포함하는 UE 설치 폴더를 지정합니다. 해당 프로젝트의 작업을 저장하고 대화형 에디터를 닫습니다. 아래 명령은 같은 PowerShell 세션에서 실행합니다.

```powershell
$projects = @(Get-ChildItem -LiteralPath '../..' -Filter '*.uproject' -File)
if ($projects.Count -ne 1) { throw 'Expected one Unreal project in the project root.' }
$editor = Join-Path $env:UE_ROOT 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$common = @($projects[0].FullName, '-NoSplash', '-Unattended', '-NoSound', '-NoP4',
    '-NoLiveCoding', '-stdout', '-FullStdOutLogOutput', '-TestExit=Automation Test Queue Empty',
    '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False')
& $editor @common -NullRHI -culture=en '-ExecCmds=Automation RunTests MDHarbor.'
```

필터가 테스트를 하나 이상 찾고 모두 성공했는지 확인합니다. `-culture=ja`로 반복합니다. UE 자체 시작 검사는 별도로 표시됩니다. 일본어 시작 검사가 실패하면 임시 프로젝트에서 플러그인을 비활성화한 결과와 비교한 뒤 원인을 판단합니다.

| 필터 | 확인 범위 |
| --- | --- |
| `MDHarbor.Storage.Loading.` | 원자적 교체, 취소, 초안 리비전, 일관된 읽기, 위치 정규화 |
| `MDHarbor.Storage.SourceControl.` | C++에서 JSON 서식, 리비전 캐시, 무시 파일 이름과 Subversion(SVN) 및 Mercurial(Hg) 제외 규칙을 검증 |
| `MDHarbor.Workspace.Loading.` | 키보드 탐색, 마지막 선택, 선택 복원, 초안 비교와 종료 |
| `MDHarbor.Workspace.Updates.` | 파일 변경 알림, 새로고침과 충돌 처리, 단일 파일 동기화 |
| `MDHarbor.Workspace.Inspector.` | 관련 섹션을 열 때만 비용이 큰 검사 실행 |
| `MDHarbor.Markdown.WebLinks` / `MDHarbor.Slate.WebCards` | URL을 검증하고 카드와 인라인 링크를 전환해도 Markdown의 가독성이 유지되는지 확인 |
| `MDHarbor.Slate.IndependentPreviews` | 빠른 미리보기 두 개를 따로 탐색하고 초안을 변경하지 않고 게시된 시트를 다시 로드 |
| `MDHarbor.Workspace.Preferences.Appearance` | 색상표 대비, 색상 입력, 테마 적용 확인 |
| `MDHarbor.Slate.Shortcuts.` | 단축키 충돌 감지, IME 조합 중 입력 보호, 확장 변경 시 도움말 갱신 확인 |
| `MDHarbor.Document.StyledTyping` / `MDHarbor.Document.TypingBoundaries` | 서식이 있는 연속 입력을 서식 변경이나 이미지 크기 변경과 따로 취소할 수 있는지 확인 |
| `MDHarbor.Slate.TextLayout` | 서식이 있는 텍스트, 링크, 제목을 다시 열어 줄 높이와 간격을 확인하고 서식을 지운 뒤에도 내용이 유지되는지 확인 |
| `MDHarbor.Markdown.ListBranchMoves` / `MDHarbor.Slate.ListItem` | 목록 항목 버튼과 상위 항목을 이동 및 복제할 때 하위 항목이 따라오는지 확인 |
| `MDHarbor.Slate.BlockMove` | 삽입선 위치에만 놓을 수 있는지 확인하고 길이가 같고 겹치지 않는 두 범위를 맞바꾸기 |
| `MDHarbor.Slate.ImagePlacement` / `MDHarbor.Slate.ImageSettings` | 크기 변경을 미리 보고 취소한 다음 경로, 설명, 너비, 맞춤을 한꺼번에 적용하고 한 번에 실행 취소 |
| `MDHarbor.Slate.ImageCache` / `MDHarbor.Slate.ImageLimits` | 이미지 제한, 비동기 로드 및 파일 변경 후 캐시 처리 확인 |
| `MDHarbor.Assets.ContentBrowserPanels` / `MDHarbor.Assets.CurrentSheetGuard` / `MDHarbor.Assets.ReferenceLabel` | 에셋 작업 메뉴, 다른 시트로 전환한 뒤 잘못된 변경 방지, 링크 표시 이름 편집 확인 |
| `MDHarbor.Tables.` | 창을 열지 않고 행과 열 변경, 겹치는 범위의 교환 및 복원, 빈 셀과 따옴표 안의 줄바꿈이 있는 TSV 데이터의 읽기와 쓰기 확인 |
| `MDHarbor.Slate.Table` | 셀 범위 교환, 내용 삽입, 행과 열 크기 조정, 병합과 채우기 확인 |
| `MDHarbor.Slate.TableSortHistory` | 정렬 기준을 편집하면서 표시 순서대로 복사하고 실행 취소와 다시 실행 후의 행 순서와 선택 범위 확인 |
| `MDHarbor.Slate.ShellDrop` | Windows에서 셸 데이터 개체(`CF_HDROP`)로부터 테스트용 PNG를 받아 셀에 삽입합니다. 임시 문서만 사용하며 마우스, 클립보드, 탐색기 창은 건드리지 않습니다. |
| `MDHarbor.Extensions.` | 기능별 등록과 해제, 충돌 감지, 가져오기 또는 내보내기 실패 시 복구 확인 |
| `MDHarbor.References.Parameter` | Blueprint와 C++에 노출된 입력, 출력, 반환값을 찾고 관련 링크 유지 |
| `MDHarbor.Workspace.Skills.` | 프로젝트 파일을 검사하고 클라이언트를 선택할 때까지 쓰기 차단 |
| `MDHarbor.Markdown.Mermaid` / `MDHarbor.Slate.Mermaid` | 설치 이상, 원문 편집, 브라우저가 없을 때 원문 표시 |
| `MDHarbor.Renderer.Mermaid.` | 렌더링 프로토콜, 미리보기 상태, 화면 밖 브라우저 해제 |

## 선택적 에디터 검사 실행하기

위에서 설정한 `$editor`와 `$common`을 사용하여 각 명령을 따로 실행합니다. 지정한 테스트가 실제로 실행되고 통과했는지 확인합니다. 시작 인수를 추가하라는 안내가 나오면 해당 검사는 건너뛴 것입니다.


```powershell
& $editor @common -NullRHI -NoCEF -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Workspace.Skills.'
```

**Windows 일본어 입력 테스트**는 Microsoft IME로 정해진 짧은 문구를 변환하고 표 셀과 동일한 텍스트 입력 컨텍스트에 일치하는 후보를 전달합니다. 일본어 IME가 없거나 첫 번째 후보가 모두 예상과 다르면 실패합니다. 키보드나 후보 창은 조작하지 않습니다.

```powershell
& $editor @common -NullRHI -NoCEF -MDHarborTestJapaneseIme -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Slate.TextComposition'
```

**오프스크린 렌더링 검사**에는 그래픽 백엔드가 필요합니다. `-NullRHI`를 빼고 [창 테스트](../../Source/MDHarborTests/Private/Workspace/MDHarborRenderTests.cpp)에 필요한 `-RenderOffscreen`과 `-MDHarborTestRendering`을 모두 지정하세요. 샘플 시트와 환경 설정을 그리고 빠른 미리보기 두 개를 연 상태에서 테마를 변경해도 초안이 유지되는지 확인합니다.

[아이콘 테스트](../../Source/MDHarborTests/Private/Workspace/MDHarborGlyphRenderTests.cpp)는 모든 아이콘의 픽셀을 확인합니다. 더하기 기호의 가로선과 세로선이 모두 보이고 메뉴와 끌기 핸들의 점이 구분되는지도 검사합니다.

[아이콘 모음 검사](../../Source/MDHarborTests/Private/Workspace/MDHarborIconGalleryTests.cpp)는 밝은 배경과 어두운 배경에서 굵게, 책, 사이드바 아이콘의 세부 모양을 75%, 100%, 125%, 150%, 200%로 확인합니다. [편집 화면 검사](../../Source/MDHarborTests/Private/Workspace/MDHarborEditingGalleryTests.cpp)는 서식, 목록, 이미지, 이동 메뉴를 열고 좁은 창의 배치도 확인합니다. [본문 메뉴 검사](../../Source/MDHarborTests/Private/Editing/MDHarborMenuTests.cpp)는 `Shift+F10`으로 메뉴를 열어 선택 변경 시 보호, 링크 붙여넣기, 시각적 편집과 원문 모드 사이의 실행 취소 및 다시 실행을 확인합니다. [팝업 테스트](../../Source/MDHarborTests/Private/Editing/MDHarborMenuSurfaceTests.cpp)는 네 모서리의 픽셀을 배경과 비교하고 마우스 오른쪽 버튼이나 `Shift+F10`으로 연 메뉴의 위치와 입력란의 포커스 유지를 확인합니다. 아래 필터 세 개를 모두 사용하세요.

```powershell
& $editor @common -RenderOffscreen -AllowCommandletRendering -MDHarborTestRendering -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Slate.Offscreen+MDHarbor.Slate.DocumentMenus+MDHarbor.Slate.PopupSurfaces'
```

기본적으로 이미지는 저장하지 않습니다. 레이아웃을 확인하려면 렌더링 명령의 `-culture=en` 앞에 `-MDHarborCaptureFixtures`를 추가합니다. 출력에서 `MDH fixture set <id>`, `MDH edit gallery <id>`, `MDH icon gallery <id>`, `MDH menu gallery <id>`, `MDH popup gallery <id>`를 찾고 사용자 임시 폴더 아래의 `MDHarborFixtures/<id>/`를 엽니다. PNG에는 테스트 창만 포함됩니다. 로컬에서 확인한 후 해당 실행의 폴더를 삭제하세요.

## 선택 사항인 Mermaid 모듈 확인

환경 설정에서 [Mermaid를 활성화하고 설치](Guide.md)합니다. `mermaid` 블록을 열어 미리보기를 기다립니다. 활성화 후 별도 [MDHarborMermaidTests 모듈](../../Source/Mermaid/MDHarborMermaidTests)이 등록됩니다. 무인 실행에는 위 변수와 실제 렌더링 백엔드를 사용합니다. 테스트 옵션은 검증과 활성화만 요청합니다.

```powershell
./Install-Mermaid.bat -Check -NoPause
if ($LASTEXITCODE -ne 0) { throw 'Verify Mermaid before running the renderer tests.' }
& $editor @common -RenderOffscreen -AllowCommandletRendering -MDHarborTestMermaid -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Renderer.Mermaid.'
```

렌더러 테스트가 0개면 활성화 여부를 확인합니다. `-NullRHI`, `-NoCEF`, `-NoMDHarborMermaid`는 활성화를 막습니다. 임시 복사본에서 아래 경우를 확인합니다.

| 초기 상태 | 조작 | 예상 결과 |
| --- | --- | --- |
| 미설치 | `mermaid`와 `mmd` 블록 열기 | 읽을 수 있는 원문과 설정 링크 표시. 자동 설치 없음 |
| 로컬 캐시 있음 | 캐시에서 설치하고 확인 중에 시트 다시 열기 | 두 미리보기가 한 번의 설치를 공유. 본문과 실행 취소 기록 유지 |
| 원본 압축 파일 있음 | 파일 선택을 취소한 뒤 올바른 `.tgz` 선택 | 취소 시 변경 없음. 검증 후 렌더링 시작 |
| 캐시 없음 | 다운로드 요청 거절 | 다운로드 없이 원문 편집 가능 |
| 배치 파일로 설치함 | 환경 설정에서 다시 확인 | UE 재시작 없이 미리보기 시작 |
| 한 파일 누락 | 설치 다시 실행 | 누락된 파일만 복원 |
| 파일이 다르거나 경로가 막힘 | 환경 설정 확인 | 충돌하는 항목을 표시하고 기존 항목 보존 |
| 확장 기능 꺼짐 | 편집, 저장, 내보내기 | 두 언어 이름 모두 일반 Markdown 코드 블록으로 유지 |

## Unreal MCP로 에디터 작업 재현

원하는 에디터를 실행하고 [루프백 연결 안내](UnrealMcp.md)를 따릅니다. 프롬프트에 에디터 프로세스 ID를 입력합니다. 저장소 전체를 받은 뒤 `Plugins/MDHarbor`로 돌아가 실행합니다. 스크립트는 일본어와 영어 편집을 차례로 검증한 다음 라이브러리, 구조, 검토 절차를 각각 한 번씩 확인합니다. 세션 사이에 기존 백그라운드 제한을 유지하려면 `-StandardPacing`을 추가합니다.

```powershell
$editorId = [int](Read-Host 'Unreal Editor PID')
if ($editorId -le 0) { throw 'A positive PID is required.' }
$live = '../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLiveChecks.ps1'
$run = & $live -ExpectedProcessId $editorId -Suite Full -Language Both
$run | Select-Object passed, connectMs, totalMs
$run.stages | Select-Object name, elapsedMs
($run.stages | Where-Object name -eq 'Workflow').result | Select-Object passed, released
```

[검토 절차](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Workflows/Invoke-MDHarborReviewWorkflow.ps1)는 [일본어 사양서](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Fixtures/受け渡し台.md)와 [검토 기록](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Fixtures/確認記録.md)을 임시 라이브러리에 가져옵니다. 검토된 수정, 오래된 승인 거절, 참조, 작업, 다이어그램을 검사합니다. 두 버전 모두 내보낸 Markdown의 링크 문법, 표시 이름, 표 구조를 확인합니다. PowerShell 7에서 `ConvertFrom-Markdown`을 사용할 수 있으면 렌더링 결과도 확인합니다. `passed`와 `released`가 모두 true인지 확인합니다. 프로젝트의 기존 문서는 변경하지 않습니다.

조작 테스트는 실제 에디터 처리기를 호출해 시스템 키보드, 마우스, 클립보드에 입력하지 않고 IME 조합과 파일 드롭을 모의 재현합니다. 실제 CEF 렌더링 검사 시 기본 화면에 포커스를 가져가지 않는 창을 표시합니다.

```powershell
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1 -ExpectedProcessId $editorId -Language en -Visible -RequireMermaid
```

`mermaid.rendering`이 `passed`인지 확인합니다. `-RequireMermaid`를 생략하면 렌더러가 없을 때 정상적으로 검증된 원문 표시도 성공으로 처리합니다.
