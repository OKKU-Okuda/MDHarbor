# Unreal MCP로 MDHarbor 사용하기

Unreal Editor 5.9의 Development Editor 빌드에서 대상 프로젝트를 열고 MDHarbor, 내장 Unreal MCP 서버와 도구 세트 레지스트리를 활성화합니다. 서버는 루프백 주소에서만 사용합니다. 예제는 프로젝트 루트에서 Windows PowerShell 5.1 또는 PowerShell 7으로 실행합니다. 새 문서를 만들기 전에는 [Markdown 지원 형식](Markdown.md)을 확인하세요.

> 개발 스크립트는 MDHarbor 저장소 루트에 있습니다. 저장소 전체를 받은 후 `MDHarborSample.uproject` (./)에서 예제를 실행하세요. [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

## 외부 Markdown 파일 미리 보기와 가져오기

UTF-8로 저장한 `.md` 또는 `.markdown` 파일을 하나 준비합니다. UTF-8 BOM이 있어도 됩니다. PNG, JPEG, WebP 이미지는 문서 옆의 `Attachments` 폴더에 둡니다. `Factory floor.png`는 `![Factory floor](Attachments/Factory%20floor.png)`로, `Café #1.png`는 `![Map](Attachments/Caf%C3%A9%20%231.png)`로 표시합니다. 실제 파일명은 유지합니다. 내보낼 때 링크 표기가 보존되며 참조되지 않은 파일은 손대지 않습니다.

```powershell
$plugin = (Resolve-Path -LiteralPath './Plugins/MDHarbor').Path
$import = Join-Path $plugin '.agents/skills/mdharbor-mcp/scripts/Import-MDHarborMarkdown.ps1'
$projects = @(Get-ChildItem -LiteralPath . -File -Filter '*.uproject')
if ($projects.Count -ne 1) { throw 'Choose the intended Unreal project first.' }
$options = @{
    Path = './Incoming/Building.md'
    Folder = 'Systems'
    ExpectedProject = $projects[0].BaseName
    ExpectedProcessId = 0
}
$plan = & $import @options
$plan | Select-Object project, scope, operation, documentId, sheetId, ownerCount
$plan.attachments | ForEach-Object { Write-Output $_ }
```

실제 파일과 폴더로 바꾸세요. 라이브러리 루트에 추가하려면 `Folder`를 생략합니다. 파일명 대신 쓸 제목은 `Title`로 지정합니다. 에디터가 여러 개면 `ExpectedProcessId`에 대상 PID를 넣습니다. 미리 보기에서는 문서를 만들거나 미디어를 임시 복사하지 않습니다. 이름이 중복되면 폴더를 포함하는 새 ID가 생성됩니다.

대상 위치와 모든 이미지 이름을 확인하고 다음 명령을 **한 번만** 실행합니다. 텍스트만 있으면 `-IncludeAttachments`를 생략합니다. 프로젝트 세션에서 게시 직후 열려면 `-Open`을 추가합니다.

```powershell
$result = & $import @options -Plan $plan -IncludeAttachments -Apply
$result | Select-Object applied, opened, documentId, sheets, attachments
```

클라이언트는 JSON 텍스트와 명시적으로 승인한 이미지 바이트만 보냅니다. 이 작업에서 서버는 임의의 시스템 경로를 받지 않습니다. 원본은 그대로 남습니다. 시간이 초과되면 먼저 `GetDocument`로 검토한 ID를 확인합니다. 가져오기에 성공해도 에디터가 문서를 전환하지 못하면 `opened = false`가 반환될 수 있습니다.

### 기존 문서에 시트 추가하기

`ListDocuments`에서 게시된 문서 ID를 고르고 `Folder` 대신 `AppendTo`를 사용합니다. 예제에서는 방금 만든 문서에 텍스트만 있는 시트를 추가합니다.

```powershell
$more = @{
    Path = './Incoming/Notes.md'
    AppendTo = $result.documentId
    Title = 'Implementation notes'
    ExpectedProject = $options.ExpectedProject
    ExpectedProcessId = $options.ExpectedProcessId
}
$proposal = & $import @more
$proposal | Select-Object project, scope, documentId, sheetId
$proposal.attachments | ForEach-Object { Write-Output $_ }
```

새 시트 이름과 첨부 목록을 검토한 뒤 같은 계획을 한 번만 적용합니다. 이미지 링크가 있으면 다음 명령에 `-IncludeAttachments`를 붙입니다.

```powershell
$added = & $import @more -Plan $proposal -Apply
$added | Select-Object applied, documentId, sheetId
```

기존 시트의 ID, 순서, 내용은 그대로 유지됩니다. 편집 중이거나 초안이 있거나 같은 이름의 첨부가 있거나 외부에서 매니페스트를 변경했다면 추가할 수 없습니다. 중복된 새 미디어의 이름과 연결된 원문 링크를 바꾸세요. 검토한 Markdown이나 이미지 이름 목록이 바뀌면 다시 미리 봅니다. 미리 보기에서는 참조된 이미지 이름만 검사하고 실제 이미지는 적용할 때 읽습니다.

### 제한 사항

- 텍스트는 UTF-16 코드 단위 1,048,576개까지, 이미지는 Base64 인코딩 전에 최대 32개와 총 4 MiB까지 허용됩니다. 대용량 미디어나 동영상은 에디터의 파일 선택기를 사용합니다.
- 파일명은 `Attachments/` 바로 아래의 실제 이름입니다. 클라이언트는 한 번 적용한 UTF-8 퍼센트 인코딩을 해석합니다. `+`는 그대로 두고 퍼센트 기호, 경로 구분자, 제어 문자는 인코딩해서 넣지 마세요. 심볼릭 링크, 드라이브 경로, 상위 폴더 탐색, 네트워크 공유를 피하세요. HTTP 및 HTTPS 대상은 링크로 남습니다.
- 코드 블록, 인라인 코드, 주석에 있는 예시 링크는 의존 파일로 계산하지 않습니다. 실제 미디어 링크는 가져올 때 시트 위치를 기준으로, 내보낼 때 첨부 폴더 옆의 Markdown 파일을 기준으로 조정합니다.

## 연결하고 결과 확인하기

```powershell
Import-Module (Join-Path $plugin '.agents/skills/mdharbor-mcp/scripts/MDHarbor.Mcp.psm1')
$client = Connect-MDHarbor -ExpectedProcessId $options.ExpectedProcessId
$library = @{ Client = $client; Toolset = 'Library' }
$references = @{ Client = $client; Toolset = 'References' }
$document = @{ session = 'project'; documentId = $result.documentId }
$page = $document + @{ sheetId = $result.sheetId; offset = 0 }
$body = [Text.StringBuilder]::new()
do {
    $read = Invoke-MDHarborTool @library -Name ReadSheet -Arguments $page
    if (-not $read.ok) { throw $read.error }
    $null = $body.Append($read.markdown)
    $page.offset = $read.nextOffset
} while ($page.offset -ge 0)
$check = $document + @{ offset = 0 }
do {
    $issues = Invoke-MDHarborTool @library -Name ValidateLinks -Arguments $check
    if (-not $issues.ok) { throw $issues.error }
    $issues.items | Select-Object sheetId, line, label, reason
    $check.offset = $issues.nextOffset
} while ($check.offset -ge 0)
```

페이지로 나뉜 목록의 `offset`은 0부터 시작하는 검색 결과 인덱스이며 `limit`은 1~100입니다. 텍스트 위치와 길이는 UTF-16 코드 단위입니다. `nextOffset`이 `-1`이 될 때까지 반환된 값을 그대로 사용합니다. 서로게이트 쌍이 갈리지 않도록 페이지가 짧아질 수 있습니다. 줄 번호는 1부터 시작합니다.

### 사용 가능한 슬래시 명령 찾기

`Library.ListEditorCommands`로 현재 편집 영역에 활성화된 명령을 조회합니다. `items[]`의 각 항목에는 `command`, `aliases`, `label`, `description`, `owner`가 들어 있습니다. 제공자는 `MDHarbor` 또는 확장 기능 ID입니다. 명령 목록을 조회해도 블록 생성 함수는 실행되지 않습니다.

```powershell
$catalog = @{ session = 'project'; surface = 'cell'; query = ''; offset = 0; limit = 50 }
do {
    $commands = Invoke-MDHarborTool @library -Name ListEditorCommands -Arguments $catalog
    if (-not $commands.ok) { throw $commands.error }
    $commands.items | Select-Object command, aliases, label, description, owner
    $catalog.offset = $commands.nextOffset
} while ($catalog.offset -ge 0)
```

## 네이티브 타입, Blueprint 멤버, 데이터 에셋 연결하기

```powershell
$selection = @{ query = '/Script/Engine.Actor'; bNative = $true; bAssets = $false; limit = 1 }
$owners = Invoke-MDHarborTool @references -Name FindOwners -Arguments $selection
if (-not $owners.ok -or -not $owners.items.Count) { throw 'No matching owner.' }
$filter = @{ owner = $owners.items[0].owner; kind = 'property'; query = ''; limit = 10 }
$fields = Invoke-MDHarborTool @references -Name ListMembers -Arguments $filter
if (-not $fields.ok -or -not $fields.items.Count) { throw 'No exposed property.' }
$target = @{ target = $fields.items[0].target }
$link = Invoke-MDHarborTool @references -Name ResolveReference -Arguments $target
if (-not $link.ok) { throw $link.error }
$link | Select-Object markdown, target, kind, declaredBy, signature
$hits = Invoke-MDHarborTool @references -Name FindBacklinks -Arguments ($document + $target)
if (-not $hits.ok) { throw $hits.error }
$hits | Select-Object total, items

$pinFilter = @{ owner = 'ueasset:/Script/Engine.Actor#function/K2_GetActorLocation'; kind = 'parameter'; query = '' }
$pins = Invoke-MDHarborTool @references -Name ListMembers -Arguments $pinFilter
if (-not $pins.ok) { throw $pins.error }
$pins.items | Select-Object parameter, direction, functionTarget, markdown
```

반환된 `markdown`을 본문이나 표 셀에 넣습니다. 네이티브 타입은 `/Script/Module.Class`를, Blueprint와 데이터 에셋은 `/Game/Example/BP_Bench.BP_Bench` 같은 오브젝트 경로를 사용합니다. `#property/Name` 또는 `#function/Name`으로 멤버를 나타내며 예약 문자는 퍼센트 인코딩됩니다. 표시 텍스트는 별도로 번역하거나 변경할 수 있습니다.

```markdown
[Actor](ueasset:/Script/Engine.Actor)
[Location getter](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation)
[Location result](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation/parameter/ReturnValue)
[Overlap event](ueasset:/Script/Engine.Actor#property/OnActorBeginOverlap)
[Bench cost](ueasset:/Game/Example/BP_Bench.BP_Bench#property/Build%20Cost)
```

공개 이벤트 디스패처는 `event`가 설정된 프로퍼티입니다. 네이티브 인터페이스 함수는 구현 클래스에서 찾을 수 있습니다. 선택한 클래스는 `owner`가 되고 클래스에서 함수를 직접 선언하지 않았다면 `declaredBy`에 인터페이스가 기록됩니다. `editable`은 선택한 클래스나 인스턴스를 반영합니다. 구두점까지 포함한 공개 이름을 레이블로 사용하세요. Blueprint 함수 `Is Ready?`의 주소 끝은 `#function/Is%20Ready%3F`입니다. 이 부분을 직접 입력하지 않는 것이 좋습니다.

작업대 경로는 예시입니다. 에디터가 반환한 리플렉션 이름을 사용하세요. `ueasset:`을 열 수 없는 Markdown 뷰어에서도 레이블은 읽을 수 있습니다. 도구는 메타데이터만 검사하고 Blueprint 로직이나 함수를 실행하거나 인스턴스 값을 표시하지 않습니다.

## 도구 세트

UE 5.9는 다른 작업을 처리하는 동안 요청을 **실행하기 전에** 명시적으로 거부할 수 있습니다. `list_toolsets`와 `call_tool`에서 정확히 그 응답이 온 경우에만 작업당 최대 45초간 기다리며 재시도합니다. 즉시 실패하려면 `Connect-MDHarborProject` 또는 `Connect-MDHarbor`에 `-SlowTaskTimeoutSeconds 0`을 전달합니다. 대기 횟수는 `$client.SlowTaskWaits`로 확인합니다. 시간 초과, 응답 손실, 도구 오류는 자동 재시도하지 않습니다. 다시 쓰기 전에 대상 문서와 현재 리비전을 확인합니다.

[로컬 PowerShell 클라이언트](../../.agents/skills/mdharbor-mcp/scripts/MDHarbor.Mcp.psm1)는 `http://127.0.0.1:18590/mcp`에서 세션을 초기화하고 서버 식별 정보를 확인합니다. `tools/list`와 `list_toolsets`를 호출한 다음 `call_tool`로 요청을 전달합니다. 에디터의 MCP 액세스 설정을 따르세요. 아래는 약칭과 등록 이름입니다.

| 약칭 | 등록 이름 | 용도 |
| --- | --- | --- |
| Library | `MDHarborMcp.MDHarborLibraryToolset` | Markdown 읽기, 검증, 내보내기 및 게시 |
| References | `MDHarborMcp.MDHarborReferenceToolset` | 메타데이터 검사와 양방향 링크 추적 |
| Structure | `MDHarborMcp.MDHarborStructureToolset` | 한 원문에서 제목, 작업, 표, 다이어그램, Unreal 링크 찾기 |
| Verification | `MDHarborMcp.MDHarborToolset` | 임시 작업 공간에서 실제 에디터 동작 확인 |

직접 연결하는 MCP 클라이언트는 초기화 후 `tools/call`에 다음 매개변수를 보낼 수 있습니다.

```json
{
  "name": "call_tool",
  "arguments": {
    "toolset_name": "MDHarborMcp.MDHarborLibraryToolset",
    "tool_name": "DescribeLibrary",
    "arguments": { "session": "project" }
  }
}
```

프로토콜 오류와 `isError`를 확인한 뒤 응답의 텍스트를 분석하고 `returnValue`의 JSON 문자열을 디코딩합니다. PowerShell 클라이언트는 두 단계를 모두 처리합니다. 데이터를 사용하기 전에 `ok`와 `error`를 확인합니다.

### Library

모든 라이브러리 요청에서 `session`을 명시합니다. 에디터 라이브러리는 `project`를, 임시 문서는 현재 검증 세션 토큰을 사용합니다. 알 수 없거나 만료된 토큰은 거부됩니다.

| 도구 | 주요 인수와 동작 |
| --- | --- |
| `DescribeLibrary` | 제출 전에 프로젝트, 범위, 텍스트 및 미디어 한도를 확인합니다. `extensions[]`의 각 항목은 `id`, `enabled`, `registered`, `languages`를 반환합니다. 브라우저 준비 상태는 별도로 확인합니다. |
| `ListEditorCommands` | `surface`를 `document`, `inline` 또는 `cell`로 설정합니다. `query`를 비워 두거나 이름, `/alias`, 번역된 표시 이름 또는 키워드로 검색합니다. `offset`과 `limit`은 `ListDocuments`와 동일하게 사용합니다. |
| `ListDocuments` | `query`에 검색어나 빈 문자열을 보냅니다. 게시된 메타데이터와 ID를 반환합니다. |
| `GetDocument` | `documentId`로 순서가 있는 시트 ID, 첨부, 초안 여부를 확인합니다. |
| `ReadSheet` | `documentId`, `sheetId`와 선택적 페이지 매개변수를 보냅니다. 한 번에 전체를 읽으면 리비전이 포함됩니다. |
| `SearchText` | `query`와 `documentId`를 보냅니다. ID가 비어 있으면 게시된 모든 시트에서 코드 예제를 포함한 원문을 검색합니다. |
| `ValidateLinks` | `documentId`로 잘못된 링크의 시트, 레이블, 줄, 원인을 확인합니다. |
| `ExportMarkdown` | `documentId`로 내보내기 훅을 거친 합본 Markdown과 첨부 이름을 파일 작성 없이 가져옵니다. |
| `ImportMarkdown` | `title`, `folder`, `markdown`을 포함한 `submission`으로 미리 봅니다. 적용할 때 반환된 `documentId`를 `expectedId`로 지정하고 `revision`, `bApply: true`와 필요한 경우 실제 `name` 및 Base64 `data`를 포함한 `media`를 보냅니다. |
| `ImportSheet` | `documentId`와 같은 형식의 `submission`을 사용하고 `folder`는 생략합니다. 반환된 `sheetId`를 `expectedId`로 설정하고 검토한 `revision`으로 적용합니다. |
| `PatchSheet` | `documentId`, `sheetId`, `revision`, 비어 있지 않은 원문 `before`와 대체할 `after`를 보냅니다. `line`, `offset`, `changed` 및 길이를 검토하고 `bApply: true`로 적용합니다. |
| `PatchRanges` | `documentId`, `sheetId`와 함께 `revision` 및 소스 위치 오름차순의 편집 1~32개를 담은 `patch`를 보냅니다. 미리 본 뒤 같은 패치에 `previewId`와 `bApply: true`를 추가하여 한 번만 게시합니다. |
| `UpdateSheet` | `documentId`, `sheetId`, 대체할 전체 `markdown`과 `revision`을 보냅니다. 미리 보기 후 `bApply: true`로 제출합니다. |
| `OpenDocument`, `OpenSheet` | 문서 ID와 선택적 시트 지정으로 프로젝트 화면에서 이동합니다. 편집 중에는 이동이 제한될 수 있습니다. |

작은 수정이나 한 구절을 `ResolveReference.markdown`으로 바꾸는 데는 `PatchSheet`를 사용합니다. 대소문자, 공백, 줄바꿈까지 정확히 일치해야 합니다. 코드 블록에도 같은 글이 있을 수 있으므로 한 곳만 찾도록 주변 문맥을 포함합니다. 일치 항목이 없거나 중복되거나 겹치면 실패합니다. `after`가 비어 있으면 일치한 부분만 삭제합니다.

업데이트마다 시트 전체를 **한 번의 호출로** 읽습니다. 기본 한도는 65,536이며 필요하면 안내된 최댓값까지 늘릴 수 있습니다. 수정하지 않을 글, 줄바꿈, 링크 레이블은 보존합니다. 오래된 리비전, 편집 상태, 로컬 초안 또는 새로 생긴 끊어진 링크가 있으면 게시할 수 없습니다. 다른 사람이 수정했다면 문서를 다시 읽고 비교한 뒤 진행합니다.

### References

| 도구 | 주요 인수와 동작 |
| --- | --- |
| `FindOwners` | `query`와 선택적 `bNative`, `bAssets`를 보냅니다. 결과가 잘리면 검색 범위를 좁힙니다. |
| `ListMembers` | `owner`, `query` 및 `kind`에 `all`, `property`, `function` 중 하나를 지정합니다. 직접 선언한 멤버만 보려면 `bIncludeInherited`를 false로 설정합니다. `kind = 'parameter'`이면 `owner`에 함수 링크의 전체 대상을 전달하세요. 결과에 `parameter`, `functionTarget`, `direction`(`input`, `output` 또는 `return`)이 포함됩니다. |
| `ResolveReference` | `target`에 오브젝트 경로나 `ueasset:` 주소를 전달하고 표준 링크와 공개 메타데이터를 받습니다. |
| `InspectMarkdown` | `markdown`의 원문 위치를 게시하지 않고 검사합니다. 메타데이터에는 `bResolve`를 추가합니다. |
| `ListReferences` | `session`과 `documentId`로 외부로 나가는 링크를 봅니다. 현재 페이지의 상세 정보는 `bResolve`를 사용합니다. |
| `FindBacklinks` | `session`, `target`, `documentId`를 보냅니다. ID가 비어 있으면 라이브러리 전체를 검색합니다. 소유자는 멤버도 포함하며 특정 멤버를 지정하면 해당 대상만 찾습니다. |

편집 전 `InspectMarkdown`으로 변경 전 문자열을 검사합니다. `bResolve`가 false여도 `syntax`, `owner`, `kind`, 선택적 `member`와 읽기 쉬운 `caption`을 제공합니다. 범위는 0부터 세는 UTF-16 단위이고 끝 위치를 제외합니다. `start…end`는 링크 전체, `labelStart…labelEnd`는 원래 레이블, `targetStart…targetEnd`는 `ueasset:`을 포함하고 꺾쇠괄호, 따옴표, 제목을 제외한 주소입니다. 정규화한 경로와 표기가 다를 수 있으므로 대체 전에 원문을 읽습니다. 위치는 같은 리비전에서만 사용합니다.

`ListReferences`와 `FindBacklinks`는 같은 줄의 같은 대상을 하나로 묶습니다. 0번 줄은 수동 연결입니다. `bIncludeDrafts`를 명시적으로 켜야 개인 초안이 포함됩니다.

### Structure

`source = @{ session = 'text'; markdown = $body }`로 파일을 읽지 않고 전달한 문자열을 검사합니다. 게시된 시트는 `source = @{ session = 'project'; documentId = $id; sheetId = $sheetId }`를 쓰거나 유효한 검증 토큰으로 바꿉니다. 인라인 텍스트와 시트 ID를 섞으면 실패합니다. 열린 문서, 개인 초안, 에셋 레지스트리는 변경하지 않습니다.

각 결과에는 본문 식별자 `sourceId`가 있습니다. 다음 `source`에 포함해 오래된 블록 ID 및 위치 사용을 막습니다. 식별자 없이 개요를 다시 요청하면 새 검토가 시작됩니다. 편집용 리비전은 `Library.ReadSheet`로 전체를 한 번에 읽어야 얻을 수 있습니다.

| 도구 | 주요 인수와 동작 |
| --- | --- |
| `Outline` | `source`와 `filter`에 `all`, `headings`, `lists`, `tables`, `diagrams` 중 하나를 보냅니다. 각 행에는 원본 `block`, 1부터 시작하는 `line`, 절대 위치 `start`와 범위에서 제외되는 `end`가 있습니다. `parentHeading`은 가장 가까운 상위 제목이나 `-1`입니다. |
| `ReadSection` | `source`와 `block`을 보냅니다. 제목은 하위 내용과 같은 수준 또는 상위의 다음 제목 직전 공백을 포함합니다. `bBlockOnly`로 제목 표시와 제목만 읽습니다. 그 외의 블록은 원문 그대로 반환합니다. `offset`과 `nextOffset`은 결과의 `start` 기준입니다. |
| `ReadTableRange` | `source`, 표의 `block`, `B3`, `A1:C4`, `A:B` 등의 `address`를 지정합니다. 원문 순서대로 최대 100개 좌표를 봅니다. 병합된 영역 내부를 지정해도 `cells`에는 각 병합의 시작 셀이 한 번만 포함됩니다. |
| `ListTasks` | `source`와 선택적 `bOpenOnly`를 보냅니다. 항목 인덱스, 중첩 깊이, 체크 상태, 텍스트를 반환합니다. Markdown 체크박스에는 `checkOffset` 및 대괄호 안의 문자 `checkText`도 나옵니다. |
| `ListSectionReferences` | `source`와 선택적 `block`을 보냅니다. 기본값 `-1`은 시트 전체를 검색합니다. 각 출현마다 소유자와 멤버, 원문 범위, 블록, 상위 제목 및 표의 `address`를 반환합니다. 대상을 `References.ResolveReference`에 전달하면 에디터 메타데이터를 얻습니다. |

`diagrams`는 에디터의 언어 분석기로 `mermaid`와 `mmd`를 식별합니다. `previewAllowed`는 코드 길이와 설정 정책을 확인합니다. true여도 다이어그램 문법이나 렌더러 설치 여부가 검증되지는 않습니다.

`ReadTableRange`는 디코딩한 `text`를 반환합니다. 이스케이프 문자와 HTML은 `start`와 `end` 사이의 원문과 다를 수 있으니 편집 전에 원문을 읽습니다. 열이 부족한 Markdown 행처럼 실제 소스 셀을 식별하지 못하면 범위가 없을 수 있습니다.

한 번에 UTF-16 코드 단위 65,536개와 실제 4,096줄까지 처리합니다. 세로줄 기호를 포함한 연속 행 수 × (행별 최대 세로줄 기호 수 + 1)는 32,768셀 이하여야 합니다. 게시 문서의 구조 조회와 `PatchRanges`는 최대 128시트, 512 KiB 매니페스트를 허용합니다. 지정한 시트의 본문만 요청합니다. 더 긴 원문은 `Library.ReadSheet`로 읽은 뒤 독립적으로 해석 가능한 부분을 `text` 모드로 검사합니다. 이때 위치는 발췌한 부분 기준입니다.

#### 표에서 리플렉션 프로퍼티 찾기

문자열을 직접 전달하는 예제입니다. 에디터 창을 열거나 리플렉션 타입을 로드하지 않습니다.

```powershell
$structure = @{ Client = $client; Toolset = 'Structure' }
$example = @(
    '# Assembly', '', '- [ ] Confirm the overlap event', '',
    '| Step | Event |', '| --- | --- |',
    '| Enter | [Overlap](ueasset:/Script/Engine.Actor#property/OnActorBeginOverlap) |'
) -join [Environment]::NewLine
$source = @{ session = 'text'; markdown = $example }
$outline = Invoke-MDHarborTool @structure -Name Outline -Arguments @{ source = $source; filter = 'headings' }
if (-not $outline.ok -or -not $outline.items.Count) { throw 'The example needs a heading.' }
$source.sourceId = $outline.sourceId
$query = @{ source = $source; block = $outline.items[0].block }
$links = Invoke-MDHarborTool @structure -Name ListSectionReferences -Arguments $query
if (-not $links.ok -or -not $links.items.Count) { throw 'No Unreal link in the selected section.' }
$hit = $links.items[0]
$hit | Select-Object line, block, address, owner, kind, member
$cell = @{ source = $source; block = $hit.block; address = $hit.address }
$grid = Invoke-MDHarborTool @structure -Name ReadTableRange -Arguments $cell
if (-not $grid.ok) { throw $grid.error }
$grid.cells | Select-Object address, range, text, start, end
```

#### 여러 원문 위치의 변경 검토하기

여러 작업이나 레이블에 같은 문구가 있으면 `PatchRanges`를 사용합니다. 각 `offset`은 원문 기준입니다. 대소문자를 구분하는 비어 있지 않은 `before`와 비어 있지 않은 `after` 또는 `bDelete: true`를 보냅니다. 범위는 맞닿아도 되지만 겹치거나 CRLF, Unicode 문자를 나눌 수 없습니다. 이 예제는 앞에서 선택한 시트의 첫 두 미완료 Markdown 체크박스 수정을 미리 봅니다.

```powershell
$sheet = $document + @{ sheetId = $result.sheetId }
$read = Invoke-MDHarborTool @library -Name ReadSheet -Arguments $sheet
if (-not $read.ok -or -not $read.complete) { throw 'Review a complete sheet first.' }
$tasks = Invoke-MDHarborTool @structure -Name ListTasks -Arguments @{
    source = @{ session = 'text'; markdown = $read.markdown }
    bOpenOnly = $true
    limit = 2
}
if (-not $tasks.ok -or $tasks.items.Count -ne 2) { throw 'Choose a sheet with two open tasks.' }
$edits = @(foreach ($task in $tasks.items) {
    if (-not $task.PSObject.Properties['checkOffset']) { throw 'No literal checkbox marker.' }
    @{ offset = $task.checkOffset; before = $task.checkText; after = 'x' }
})
$patch = @{ revision = $read.revision; edits = $edits }
$plan = Invoke-MDHarborTool @library -Name PatchRanges -Arguments ($sheet + @{ patch = $patch })
if (-not $plan.ok) { throw $plan.error }
$tasks.items | Select-Object line, text
$plan.edits | Select-Object line, offset, afterOffset, changed
```

선택된 작업과 위치를 확인합니다. `$patch.previewId = $plan.previewId`와 `$patch.bApply = $true`를 추가한 뒤 같은 인수로 `PatchRanges`를 한 번 호출합니다. 편집 내용이나 순서, 에디터 프로세스, 범위 또는 리비전이 바뀌면 계획은 무효가 됩니다. 하나라도 일치하지 않으면 전체 요청이 거부됩니다. 다음 편집 전에 게시된 시트를 다시 읽습니다.

## 데스크톱 조작 없이 검증하기

[검토 워크플로](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Workflows/Invoke-MDHarborReviewWorkflow.ps1)는 임시 라이브러리에 일본어 시트 두 개를 가져오고 검토 토큰으로 선택한 글을 편집한 다음 내보낸 Markdown을 검사합니다. 해당 절차와 오프라인 요청 전달 검사는 [검증 가이드](Testing.md)를 참고하세요.

단일 일괄 검증에는 `RunScenario`를 사용합니다. 숨겨진 환경에서 동작 1~64개를 실행한 뒤 성공이나 실패에 관계없이 작업 공간을 해제합니다. 검증에 실패하면 `failedAt`을 반환하고 멈춥니다. 기존 세션은 인수할 수 없습니다.

```powershell
$fixture = @{ Client = $client; Toolset = 'Verification' }
$scenario = @{ fixture = 'blank'; actions = @(
    @{ op = 'type'; text = 'Ready to review' },
    @{ op = 'save' },
    @{ op = 'expect'; target = 'editing'; text = 'false' }
) }
$check = Invoke-MDHarborTool @fixture -Name RunScenario -Arguments $scenario
if (-not $check.ok) { throw $check.error }
$check | Select-Object closed, performed, actionsMs, peakMs
```

[구조 검사](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborStructureChecks.ps1)는 직접 전달한 문서와 임시 라이브러리로 위 예제를 검증합니다. 세션을 쓰는 다른 검사와는 따로 실행합니다.

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborStructureChecks.ps1"
```

`Describe`는 현재 테스트 데이터, 동작 이름과 매개변수를 나열합니다. `BeginSession`은 독립된 에디터 하나를 열고 `Perform`은 동작 1~64개를 순서대로 실행해 첫 오류에서 멈춥니다. `Inspect`는 상태를 반환하며 `EndSession`은 작업 공간을 해제합니다. 한 번에 하나의 세션만 사용할 수 있습니다. 검증 중에는 모든 라이브러리 작업에 반환된 토큰을 사용합니다.

```powershell
$fixture = @{ Client = $client; Toolset = 'Verification' }
$start = Invoke-MDHarborTool @fixture -Name BeginSession -Arguments @{ fixture = 'blank'; bShowWindow = $false }
if (-not $start.ok) { throw $start.error }
$scope = @{ session = $start.session }
try {
    $preview = & $import @options -Session $start.session
    $trial = & $import @options -Session $start.session -Apply -IncludeAttachments -Plan $preview
    $trialDoc = $scope + @{ documentId = $trial.documentId }
    $trialPage = $trialDoc + @{ sheetId = $trial.sheetId }
    $trialRead = Invoke-MDHarborTool @library -Name ReadSheet -Arguments $trialPage
    if (-not $trialRead.ok) { throw $trialRead.error }
    $trialIssues = Invoke-MDHarborTool @library -Name ValidateLinks -Arguments $trialDoc
    if (-not $trialIssues.ok) { throw $trialIssues.error }
    $trialRead | Select-Object documentId, sheetId, length
    $trialIssues | Select-Object total, items
}
finally {
    Invoke-MDHarborTool @fixture -Name EndSession -Arguments $scope
}
```

### 시각적 편집기 검증하기

같은 임시 라이브러리에 가져온 시트를 검사할 수 있습니다. 먼저 `preview`로 초기 편집을 마칩니다. `openSheet`는 해당 세션의 문서와 시트 ID만 받습니다. 검증 문서는 최대 12시트이며 시트마다 65,536 UTF-16 코드 단위까지 허용합니다.

`reference`의 `text`에는 확인 가능한 소유자 또는 공개 멤버가 필요합니다. 선택기에서 하나를 선택한 결과를 실제 편집 콜백에 전달합니다. 빈 문단에 `target = 'card'`를 지정하면 해당 슬래시 명령을 검증합니다. `target = 'inline'`과 위치 및 길이를 지정하면 선택한 글이 링크 레이블로 유지됩니다. 표에서는 `range`로 셀 하나를 선택하고 `target = 'cell'`을 사용합니다. 기존 글이 레이블이 되며 빈 셀에는 기본 레이블이 들어갑니다. 여러 셀이나 그림 또는 여러 줄이 든 셀은 거부됩니다.

다음 독립 실행 예제는 위에서 만든 연결과 도구 세트를 사용합니다. 임시 문서를 만들어 검증 에디터로 열고 처음 다섯 글자를 연결한 뒤 저장하면 읽기 모드로 돌아가는지 확인합니다. 다음으로 같은 시트의 한 구절을 고칩니다.

```powershell
$start = Invoke-MDHarborTool @fixture -Name BeginSession -Arguments @{ fixture = 'blank' }
if (-not $start.ok) { throw $start.error }
$scope = @{ session = $start.session }
try {
    $submission = @{ title = 'Navigation'; markdown = 'Actor location in world space.' }
    $request = $scope + @{ submission = $submission }
    $preview = Invoke-MDHarborTool @library -Name ImportMarkdown -Arguments $request
    if (-not $preview.ok) { throw $preview.error }
    $submission.expectedId = $preview.documentId
    $submission.revision = $preview.revision
    $submission.bApply = $true
    $demo = Invoke-MDHarborTool @library -Name ImportMarkdown -Arguments $request
    if (-not $demo.ok) { throw $demo.error }
    $steps = @(
        @{ op = 'preview' },
        @{ op = 'openSheet'; target = $demo.documentId; text = $demo.sheets[0].sheetId },
        @{ op = 'edit' },
        @{ op = 'reference'; target = 'inline'; text = 'ueasset:/Script/Engine.Actor'; index = 0; offset = 0; length = 5 },
        @{ op = 'expect'; target = 'contains'; text = '[Actor](ueasset:/Script/Engine.Actor)' },
        @{ op = 'save' },
        @{ op = 'expect'; target = 'editing'; text = 'false' }
    )
    $verified = Invoke-MDHarborTool @fixture -Name Perform -Arguments ($scope + @{ actions = $steps })
    if (-not $verified.ok) { throw $verified.error }
    $verified | Select-Object performed, actionsMs, peakMs, inspectMs, documentId, sheetId

    # A new read after saving supplies the current published revision.
    $sheet = $scope + @{ documentId = $verified.documentId; sheetId = $verified.sheetId }
    $old = Invoke-MDHarborTool @library -Name ReadSheet -Arguments $sheet
    if (-not $old.ok -or -not $old.complete) { throw 'Expected one complete sheet.' }
    $edit = $sheet + @{ revision = $old.revision; before = 'world space'; after = 'world coordinates' }
    $plan = Invoke-MDHarborTool @library -Name PatchSheet -Arguments $edit
    if (-not $plan.ok -or $plan.line -ne 1 -or $plan.applied) { throw 'Unexpected preview.' }
    $published = Invoke-MDHarborTool @library -Name PatchSheet -Arguments ($edit + @{ bApply = $true })
    if (-not $published.ok -or -not $published.applied) { throw 'The edit failed.' }
    $new = Invoke-MDHarborTool @library -Name ReadSheet -Arguments $sheet
    if (-not $new.ok -or $new.markdown -cne $old.markdown.Replace($edit.before, $edit.after)) { throw 'Unexpected content.' }
    $new | Select-Object sheetId, markdown
}
finally {
    Invoke-MDHarborTool @fixture -Name EndSession -Arguments $scope
}
```

성공 시 `actionsMs`는 에디터 동기 작업 시간, `peakMs`와 `peakIndex`는 가장 느린 동작, `inspectMs`는 상태 수집 시간입니다. HTTP 스케줄링, 직렬화, 대기 중인 브라우저 렌더링은 제외합니다. 실패 시 즉시 중지하고 앞서 실행한 동작은 검사를 위해 남겨 둡니다.

[상호작용 검사](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1)와 [라이브러리 검사](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLibraryChecks.ps1)를 순차적으로 실행합니다. 테스트 텍스트는 `-Language ja`로 일본어를, `en`으로 영어를 선택합니다. 내보낸 Markdown의 레이블과 표를 확인합니다. PowerShell 7에서는 URL을 열지 않고 `ConvertFrom-Markdown`으로 렌더링 결과도 확인합니다. 상호작용 검사는 Slate 텍스트 입력, 조합 및 파일 드롭 처리기를 호출하며 OS 입력기나 Explorer를 직접 제어하지 않습니다.

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1" -Language en
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLibraryChecks.ps1"
```

### 창을 열지 않고 표 편집 검증하기

`RunScenario`에 `table` 테스트 데이터를 지정합니다. `range`로 원본을 선택하고 `exchange`에 대상의 왼쪽 위 셀을 전달합니다. `A2:B2`를 `B2`로 옮기면 `A2`에 `Board`가 들어가고 `B2:C2`에는 `Box`와 `Cut`이 들어갑니다.

```powershell
$fixture = @{ Client = $client; Toolset = 'Verification' }
$scenario = @{ fixture = 'table'; actions = @(
    @{ op = 'range'; target = 'A2:B2' },
    @{ op = 'exchange'; target = 'B2' },
    @{ op = 'expect'; target = 'range'; text = 'B2:C2' },
    @{ op = 'range'; target = 'A2' },
    @{ op = 'expect'; target = 'selection'; text = 'Board' },
    @{ op = 'size'; target = 'column'; text = '176' }
) }
$check = Invoke-MDHarborTool @fixture -Name RunScenario -Arguments $scenario
if (-not $check.ok) { throw $check.error }
$check | Select-Object closed, performed, actionsMs
```

- `row` 또는 `column`의 `target`에 `beforegroup` 또는 `aftergroup`을 지정하면 선택한 수만큼 빈 행이나 열이 앞뒤에 삽입됩니다.
- `range`로 범위를 선택한 뒤 `row` 또는 `column`에 `target = 'select'`를 지정하면 범위에 걸친 행 또는 열 전체를 선택합니다. 단일 셀이나 병합 셀은 `cellMode`의 `edit`와 `select`로 편집과 선택을 전환합니다. 입력 전 `cellEditing`을 확인하세요.
- `sort`는 선택이 끝난 열을 기준으로 정렬합니다. `target`에는 `ascending`(오름차순), `descending`(내림차순), `clear`(원래 순서), `apply`(화면 순서를 표에 반영)를 지정합니다. 반영한 순서는 한 번에 실행 취소할 수 있습니다. `Inspect`와 `expect`에서 `sortColumn`과 `sortDirection`을 확인하세요. 임시 정렬이 없으면 두 값은 빈 문자열입니다.
- `fill`과 `repeat`에는 `target`으로 끝 셀을 지정합니다. `text = 'blanks'`를 추가하면 기존 표의 빈 셀만 채웁니다.
- `size`의 `target`은 `row`(최소 높이 32–812 px), `column`(여백 포함 너비 72–1216 px) 또는 `percent`(표 너비 20–100%)입니다. `text`에는 정수 문자열이나 `auto`를 입력합니다. `fit`에서 `column`은 선택한 열로 남은 폭을 채우며 `fixed`는 현재 너비를 픽셀로 고정합니다.
- 셀 하나를 선택한 후 `cellBlock`에 `target = '/h2'`를 전달하면 제목이 추가됩니다. 검증에서는 셀에 허용된 로컬 기본 명령만 사용할 수 있습니다. 선택 창, 확장 콜백과 중첩 표는 지원하지 않습니다.
- `web`에 블록 `index`와 `target = 'card'` 또는 `'inline'`을 지정합니다. `text`에 HTTP(S) 주소를 입력하고 필요한 경우 `offset`과 `length`로 텍스트를 선택합니다. 링크 전체의 표시 방식을 바꾸려면 `text`를 생략합니다. 기존 카드의 `target`에 `title`, `description` 또는 `address`를 지정하면 해당 필드를 편집합니다. 네트워크나 클립보드는 사용하지 않습니다.
- 세션 중 `Inspect`에서 `fillColumn`(미설정 시 빈 문자열), `widthPercent`, `columnPixels`, `rowPixels`를 확인합니다. 픽셀 값이 0이면 공통 크기를 구할 수 없다는 뜻입니다.

### Mermaid 원문과 렌더링 개별 확인하기

상호작용 검사는 `/mermaid`를 삽입하고 원문을 편집한 뒤 저장하고 다시 엽니다. 결과는 `mermaid.source`와 `mermaid.rendering`으로 나뉩니다. 기본 숨김 환경에서 렌더링은 `skipped`이고 이유는 `hidden`입니다.

`-Visible`을 추가하면 주 모니터에 포커스를 가져가지 않는 검증 창이 열립니다. 미리 보기 로딩을 기다린 뒤 `unavailable` 또는 `installing`이면 원문 상태에서도 저장되는지 검사하고 렌더링 생략 사유를 기록합니다. 렌더링 중 예기치 않은 오류, 시간 초과, 렌더러 손실은 실패입니다. `-Visible -RequireMermaid`로 문법 오류 복구, 테마 변경, 리비전 추적, 편집 및 읽기 모드의 다시 그리기를 필수로 지정할 수 있습니다.

```powershell
& "$plugin/../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1" -Visible -RequireMermaid
```

실제 렌더링이 필요하면 먼저 [사용 설명서](Guide.md)에 따라 Mermaid 확장을 설치하고 활성화합니다. `Install-Mermaid.bat -Check -NoPause`로 로컬 실행 환경을 확인합니다. 렌더러가 활성화되면 `theme`과 `refresh`는 읽기 및 편집 모드에서 모두 사용 가능합니다. `code`는 편집 전용입니다. 검증 도구로 소프트웨어를 설치할 수 없습니다.

[AI skills](Skills.md)
