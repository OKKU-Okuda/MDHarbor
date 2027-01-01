# Markdown 작성 및 표시 규칙

[MDHarbor](../../README.md) · [사용 설명서](Guide.md) · [Unreal MCP로 가져오기](UnrealMcp.md) · [프로젝트 스킬](Skills.md)

외부에서 명세를 작성하거나 AI에 작성을 요청할 때 아래의 지원 형식을 참고하세요. 다른 Markdown 뷰어에서는 사용자 정의 블록의 원문이 보이거나 HTML이 숨겨질 수 있습니다.

이전 형식의 문서 링크와 카드, 단락 및 표 설정, 이미지 크기, 병합된 셀 정보도 계속 읽고 편집하고 저장할 수 있습니다. 새 내용을 작성할 때는 아래 예시를 따르세요. 코드 예제나 일반 텍스트를 일괄 치환할 필요가 없습니다.

## 파일과 첨부

- **에디터**　로컬 `.md` 또는 `.markdown` 파일을 한 번에 하나씩 엽니다. UTF-8은 BOM이 없어도 되며 UTF-16은 BOM이 필요합니다. 본문의 널 문자를 제거하세요. 8 MiB를 초과하면 확인 메시지가 표시됩니다.
- **Windows PowerShell 5.1 또는 PowerShell 7 및 MCP**　UTF-8을 사용합니다. 한 번에 UTF-16 코드 단위 1,048,576개까지, 이미지는 최대 32개에 총 4 MiB까지 허용됩니다. PNG, JPG, JPEG, WebP를 지원합니다. 이미지를 포함할 때는 첨부 목록을 확인한 뒤 적용 시 `-IncludeAttachments`를 지정합니다.
- 가져올 문서 옆의 `Attachments/` 폴더 바로 아래에 파일을 둡니다. 링크에는 슬래시를 사용하고 공백은 `%20`, 파일명의 `#`은 `%23`으로 적습니다. 실제 파일명은 유지합니다. `Sheets/`에 저장된 시트에서는 `../Attachments/`를 사용하고 내보낼 때는 `Attachments/`로 조정됩니다. 절대 경로, 네트워크 공유, 심볼릭 링크 및 임의의 상위 경로는 피하세요.

## 텍스트와 목록

```markdown
# Conveyor
**Input** · *Output* · ~~Legacy~~ · `Rate` · <span style="color:#2277CC">A</span>

1. Feed
    - [x] A
    - [ ] B
2. Transfer[^rate]
    1. Inspect
    2. Move
    3. Verify

> 20 / min

---

[^rate]: 1 × 20
```

- 제목은 `#` 1~6개와 공백으로 시작합니다. 문단은 빈 줄로 구분하고 인용하는 각 줄 앞에 `>`를 붙입니다. 구분선은 `-`, `*`, `_` 중 한 가지를 3개 이상 나열합니다.
- 굵게는 `__text__`, 기울임은 `_text_`도 지원합니다. 기호 안쪽에 공백을 넣지 않습니다. 문장 부호를 그대로 표시하려면 앞에 역슬래시를 붙입니다. 인라인 코드는 양쪽에 백틱을 하나씩 씁니다. 각주 참조와 정의에는 같은 ID를 씁니다.
- 글머리 기호는 `-`, `+`, `*`를 사용하고 순서가 있는 목록은 9자리 이하의 숫자와 마침표 뒤에 공백을 둡니다. 글머리 기호 뒤에 `[ ]`, `[x]`, `[X]`를 붙이면 체크 항목이 됩니다. 연속된 항목을 공백 2개나 4개 또는 탭으로 들여씁니다. 에디터에서는 `Tab`으로 들여쓰고 `Shift+Tab`으로 내어씁니다. 편집 후 번호와 들여쓰기가 조정될 수 있습니다.
- 모든 단계에서 숫자 표기를 사용합니다. 위 예시의 `Transfer` 아래 세 항목은 시각적 편집기에서 A., B., C.로 보입니다. 더 깊은 단계에서는 숫자와 문자가 번갈아 표시되며 Z 다음은 AA입니다.

## 정렬과 인라인 HTML

```html
<p align="left">A</p>
<h2 style="text-align:center">A + B</h2>
<p align="right"><strong>20</strong><br>kg</p>
<ol style="text-align:center" start="3"><li>A</li><li>B</li></ol>
```

기본값은 왼쪽 정렬입니다. `align` 또는 CSS의 `text-align`에 `left`, `center`, `right`를 지정합니다. `p`, `h1`~`h6`, `ul`, `ol`은 시작 태그부터 끝 태그까지 각각 한 줄에 적습니다. 왼쪽 정렬된 글은 일반 Markdown으로 저장될 수 있습니다.

정렬된 블록과 HTML 표 셀에서는 `br`, `strong`/`b`, `em`/`i`, `del`/`s`/`strike`, `code`, `u`, `mark`, 색상과 크기를 지정하는 `span`, `a href`, `img src`를 지원합니다. 미지원 속성 및 중첩 구조는 편집 후 바뀔 수 있습니다. 일반 HTML, 스크립트, iframe은 실행하지 않고 원문으로 보여 줍니다.

### 글자 스타일과 단락 간격

```markdown
<!-- mdharbor-text:line=150;after=8 -->
Feed <u>Line A</u> at <mark>20/min</mark> with <span style="color:#2277CC;font-size:130%">2 belts</span>.

<!-- mdharbor-text:line=0;after=0;align=right -->
> 20 / min
```

- 밑줄은 `<u>`와 `</u>`, 형광펜은 `<mark>`와 `</mark>`로 감쌉니다. `span`에서 `color`는 `#RRGGBB` 형식으로, `font-size`는 `70%`에서 `250%` 사이의 정수 백분율로 설정합니다. 둘 중 하나만 지정하거나 함께 사용할 수 있습니다. 글자 크기는 해당 단락이나 제목이 기준입니다. 다른 뷰어에서는 서식이 생략될 수 있습니다.
- 간격을 지정하려면 단락, 제목, 목록, 인용문, 알림 또는 접이식 섹션 바로 윗줄에 `mdharbor-text` 주석을 씁니다. 예시의 공백과 필드 순서를 유지하세요. `line`은 100~240 사이의 정수로, 150은 줄 높이 1.5배, 0은 기본값입니다. `after`는 블록 아래에 0~48 px 여백을 추가합니다. 목록은 첫 항목 앞에 한 번만 씁니다.
- 인용문, 알림, 접이식 섹션에는 맨 끝에 `;align=center` 또는 `;align=right`를 붙일 수 있습니다. 왼쪽 맞춤은 생략합니다. 다른 텍스트 블록의 정렬은 위의 HTML 형식을 사용합니다. 두 숫자가 모두 0이고 정렬 필드가 없으면 주석 전체를 생략합니다.

## 이미지와 동영상

```markdown
![A](Attachments/Line%20A.png "Layout")

![B](Attachments/B.jpg){width=60% align=right}

![A](Attachments/Line%20A.png){width=fill}

![A](Attachments/Line%20A.png){width=auto}

![A](Attachments/Line%20A.png){width=420px align=center}

<img src="Attachments/Line%20A.png" alt="A" width="50%" align="center" />

<img src="Attachments/Line%20A.png" alt="A" width="100%" data-mdharbor-size="fill" />

<img src="Attachments/Line%20A.png" alt="A" data-mdharbor-size="original" />

<img src="Attachments/Line%20A.png" alt="A" width="420" align="center" />

<img src="Attachments/Line%20A.png" alt="Line A&#10;20/min" />
```

한 줄에 미디어만 적으면 독립 블록으로 표시됩니다. 첫 번째 형식은 다른 뷰어와 호환성이 좋습니다. 문장 중간의 Markdown 이미지는 레이블로 표시됩니다. 표 셀에도 이미지를 넣을 수 있습니다. 설명은 `alt`에, 선택 사항인 제목은 `title`에 입력합니다.

`src`는 한 줄로 씁니다. `alt`와 `title`에서 줄을 바꾸려면 `&#10;`을, 문자열 `&#10;`을 그대로 표시하려면 `&amp;#10;`을 씁니다. 표 셀에서도 설명의 줄바꿈은 LF로 통일하고 태그는 한 줄로 저장합니다.

이미지의 `width=fill`은 본문이나 셀의 가용 너비를 따릅니다. `width=auto`는 원본 크기를 사용하고 `width=420px`는 너비를 420픽셀로 고정합니다. HTML의 `width="420"`처럼 단위 없는 수는 픽셀(1–16384)입니다. 다른 뷰어에서도 전체 너비로 표시하려면 `width="100%"`와 `data-mdharbor-size="fill"`을 함께 적습니다.

표의 셀 안에서 이미지 크기를 지정하려면 HTML 형식을 사용합니다. 독립된 Markdown 이미지에는 백분율과 구별할 수 있도록 픽셀 값 뒤에 `px`를 붙이세요.

백분율에는 `%`를 붙입니다(10–300%, 기본 100%). 본문에 단독으로 배치한 이미지는 원본을 최대 420 × 260 px 안에 맞춘 미리 보기가 기준입니다. 기준 너비가 420 px라면 60%는 252 px입니다. 원본이 작거나 세로로 길면 기준 너비가 더 작을 수 있습니다. 백분율 모드의 최소 너비는 24 px이며, 화면이 더 좁으면 가로세로 비율을 유지하면서 줄어듭니다. 동영상도 백분율로 지정합니다.

PNG와 JPEG 이미지는 미리 보기가 표시됩니다. WebP와 GIF는 첨부 링크가 유지되며 파일 이름으로 표시됩니다. 이미지 미리 보기는 가로와 세로 모두 16384 px 이하여야 합니다. 파일 크기와 디코딩한 픽셀 데이터 크기는 각각 256 MiB 이하여야 합니다. MCP로 가져올 때는 위의 가져오기 제한도 적용됩니다.

배치에는 `align`을 사용합니다. `style`에서 `margin-left:auto`는 오른쪽 정렬이고 `margin-right:auto`도 함께 쓰면 가운데 정렬입니다. 태그 뒤의 `{width=60% align=right}`가 태그 속성보다 우선합니다. 크기나 정렬을 변경하면 Markdown 이미지가 HTML로 바뀔 수 있습니다.

```html
<video controls src="Attachments/Demo.mp4" title="Demo" width="75%" align="left"></video>
```

에디터에서는 GIF 이미지와 MP4, WebM, MOV, M4V 동영상도 지원합니다. 재생 가능 여부는 코덱에 따라 달라집니다. 이 파일들은 에디터에서 가져오세요. 외부 URL만으로 로컬 첨부가 만들어지지는 않습니다.

## 표

```markdown
<!-- mdharbor-table: width=100 fill=2 columns=120,240,90 heights=32,48 cell-align=A2:center -->
| ID | Route | Qty |
| :--- | :---: | ---: |
| A | IN \| OUT<br>OK | 20 |
```

머리글과 구분선의 열 수를 맞춥니다. `:---`는 왼쪽, `:---:`는 가운데, `---:`는 오른쪽 정렬입니다. 셀 안의 세로줄은 `\|`로, 줄바꿈은 `<br>`로 적습니다. 표 다음에는 빈 줄을 둡니다.

`mdharbor-table` 주석은 선택 사항으로 표 바로 위에 적습니다. `width` 범위는 20~100%입니다. `fill=2`는 남는 너비를 두 번째 열에 할당합니다. 에디터 단위로 `columns`는 56~1200, `heights`는 20~800이며 0은 자동 조정입니다. `cell-align`은 `A2:center,B3:right`처럼 쉼표로 구분합니다. `first-row-header`와 `first-column-header`에 `true` 또는 `false`를 지정합니다.

```html
<table>
<tr><th rowspan="2">ID</th><th colspan="2">Qty</th></tr>
<tr><th>IN</th><th>OUT</th></tr>
<tr><td>A</td><td align="right">20</td><td bgcolor="#336699">18</td></tr>
</table>
```

셀 병합에는 HTML의 `rowspan`과 `colspan`을 사용합니다. 병합 영역이 겹치지 않게 하고 덮인 셀은 생략합니다. 마지막 병합을 해제하면 가능한 경우 원래의 Markdown 표로 돌아갑니다. 구조가 잘못되었거나 겹치거나 빈칸이 지나치게 많은 표는 원문으로 표시될 수 있습니다. 외부에서 편집할 때는 생성된 레이아웃 주석을 유지하세요.

## 링크와 Unreal 참조

```markdown
[Guide](https://example.org/guide "Guide")
[Factory](mdharbor-spec:Systems/Factory)
[Rates](mdharbor-sheet:Systems/Factory/Rates)
[Valve](ueasset:/Game/Factory/BP_Valve.BP_Valve)
[Tags](ueasset:/Script/Engine.Actor#property/Tags)
[Scale](ueasset:/Script/Engine.Actor#function/GetActorScale3D)
[Location result](ueasset:/Script/Engine.Actor#function/K2_GetActorLocation/parameter/ReturnValue)
```

핀 형식은 `#function/함수명/parameter/핀명`입니다. 두 리플렉션 이름을 각각 퍼센트 인코딩합니다. 표시 이름은 일반 Markdown으로 읽을 수 있습니다. 링크에는 메타데이터만 담기며 숨겨진 핀과 내부용 핀은 제외됩니다.

각 링크는 한 줄에 적습니다. 공백이나 괄호가 있는 대상은 `[개요](<mdharbor-spec:Design (v2)>)`처럼 꺾쇠괄호로 감싸세요. HTTP 또는 HTTPS 주소만 있는 줄도 인라인 링크로 표시되며 원문은 그대로 유지됩니다. 문서, 시트, 에셋 예시를 실제 ID로 바꾸세요. 공개된 프로퍼티 및 호출 가능한 함수는 선택기 또는 MCP의 `ResolveReference`로 참조를 가져옵니다. 반환된 대상과 퍼센트 인코딩을 그대로 사용합니다. 다른 뷰어에서 Unreal 링크를 열 수 없어도 레이블은 읽을 수 있습니다.

웹, 문서, 시트 또는 언리얼 링크를 카드로 표시하려면 한 줄에 링크 하나만 쓰고 끝에 `<!-- mdharbor:card -->`를 붙이세요. 이 표시가 없으면 별도 줄에서도 문장 안의 링크처럼 사슬 아이콘과 이름이 보입니다. 대괄호 안의 텍스트는 표시 이름이고 선택 사항인 Markdown 제목은 설명입니다. 문장이나 표 안의 셀에는 표시를 붙이지 마세요. 카드를 표시할 때 외부 사이트에 접속하지 않습니다.

```markdown
[Label](<https://example.org/a> "Description")

[Label](<https://example.org/a> "Description") <!-- mdharbor:card -->
[Factory](mdharbor-spec:Systems/Factory) <!-- mdharbor:card -->
[Rates](mdharbor-sheet:Systems/Factory/Rates) <!-- mdharbor:card -->
[Tags](ueasset:/Script/Engine.Actor#property/Tags) <!-- mdharbor:card -->
```

## 알림과 접이식 섹션

```markdown
:::note warn
A > B
:::

<details open>
<summary>A + B</summary>

A → B
</details>
```

`:::note`에 `info`, `warn`, `alert`를 지정하고 `:::`만 있는 줄로 닫습니다. 기본적으로 접어 두려면 `open`을 생략합니다. 요약을 본문보다 먼저 둡니다.

## 코드와 다이어그램

```markdown
~~~cpp:Rates.cpp
int32 Rate = 20;
~~~

~~~mermaid
flowchart LR
    A --> B
~~~
```

백틱 또는 물결표를 3개 이상 사용하고 앞쪽 공백은 최대 3개까지 둡니다. 닫는 줄에는 같은 문자를 시작할 때와 같거나 더 많이 씁니다. 언어명 뒤에 콜론과 파일명을 추가할 수 있습니다. 기본 구문 강조를 지원하는 언어 ID는 다음과 같습니다.

`cpp` · `csharp` · `java` · `javascript` · `typescript` · `python` · `json` · `yaml` · `toml` · `ini` · `html` · `css` · `sql` · `shell` · `powershell` · `ruby` · `php` · `lua` · `rust` · `go` · `kotlin` · `swift` · `shader` · `markdown`

`mermaid`와 `mmd`는 선택적 미리 보기 확장을 설치하고 켜면 다이어그램으로 표시됩니다. 꺼져 있어도 코드를 편집할 수 있습니다. [확장 기능](Extending.md)을 통해 렌더러를 추가하고 가져오기와 내보내기를 조정할 수 있습니다.

## 저장과 다시 가져오기

시각적 편집에서는 건드리지 않은 원문을 가능한 한 보존합니다. 편집한 블록의 표기, 공백 또는 HTML은 바뀔 수 있으므로 정확한 형식이 중요하다면 원문 보기에서 확인하세요. 묶음으로 내보내면 게시된 시트를 문서 정보와 시트 제목을 포함한 한 파일로 합치고 참조된 첨부를 복사합니다. 개인 초안은 제외됩니다. 다시 가져오면 시트 하나가 생성되고 원래 시트 구분은 복원되지 않습니다.
