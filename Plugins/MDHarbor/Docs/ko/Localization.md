# MDHarbor 번역하기

[MDHarbor](../../README.md) · [편집기 사용법](Guide.md) · [기능 확장](Extending.md) · [테스트](Testing.md)

> 개발 스크립트는 MDHarbor 저장소 루트에 있습니다. 저장소 전체를 받은 후 `Plugins/MDHarbor`에서 예제를 실행하세요. [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

편집기에서 플러그인의 `MDHarbor` 현지화 대상을 불러옵니다. 영어가 원문이며 알맞은 번역이 없을 때도 영어로 표시합니다. 제공되는 언어 코드는 다음과 같습니다.

`en` · `ja` · `zh-Hans` · `ko` · `fr` · `de` · `es` · `pt-BR`

## 기존 번역 수정하기

1. [MDHarbor.tsv](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Localization/MDHarbor.tsv)에서 **네임스페이스와 키**로 행을 찾고 메시지가 표시되는 위치를 확인합니다. 예를 들어 `MDHarborReferences/Owner`는 멤버를 선언한 타입이나 에셋의 ‘소유자’를, `SMDHarborWindow/OwnerHint`는 문서 ‘담당자’를 뜻합니다.
2. UTF-8로 대상 언어 열을 수정합니다. 항목마다 한 줄을 사용하고 구분 탭과 열 순서를 유지합니다. 모든 언어 칸을 채워 주세요.
3. 플러그인 루트에서 Windows PowerShell 5.1 또는 PowerShell 7로 [오프라인 컴파일러](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1)를 실행합니다. 언리얼 에디터를 실행할 필요는 없습니다.

내려받은 스크립트를 실행하기 전에 출처를 확인하고 파일 속성에서 서명과 차단 상태를 확인하세요. `RemoteSigned`는 실행한 자식 프로세스에만 적용됩니다. 시스템 실행 정책을 변경하지 마세요.

```powershell
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1 -Check
```

첫 번째 명령은 `Content/Localization/MDHarbor/` 아래에서 변경된 리소스를 다시 생성합니다. 두 번째 명령은 C++ 키, 영어 원문, 번역, 자리표시자, 리소스의 실제 바이트를 확인하며 파일을 쓰지 않습니다. 새 체크아웃에서 `-Check`만 실행해도 됩니다. TSV, 변경한 C++ 소스, 갱신된 `MDHarbor.locmeta` 및 `<culture>/MDHarbor.locres` 파일을 함께 커밋하세요.

## 영어 메시지 추가하기

의미별로 고유하고 안정적인 키를 사용합니다. 표시할 때까지 `FText`를 유지합니다. 파일 이름, 개수, 사용자 입력을 인수로 전달하면 언어마다 자연스럽게 순서를 바꿀 수 있습니다.

```cpp
#define LOCTEXT_NAMESPACE "MDHarborReferences"

const FText Hint = FText::Format(
    LOCTEXT("ResultLimit", "First {0} results. Refine your search."),
    FText::AsNumber(Limit));

#undef LOCTEXT_NAMESPACE
```

컴파일러는 `Source/MDHarbor/`, `Source/Mermaid/MDHarborMermaid/`, `Source/MDHarborMcp/` 아래의 `.cpp`, `.h`, `.inl` 파일을 검사합니다. `LOCTEXT`를 사용할 때는 `LOCTEXT_NAMESPACE`를 설정합니다. `NSLOCTEXT`로 네임스페이스를 직접 지정할 수도 있습니다. 각 인수는 큰따옴표로 묶은 단일 문자열 리터럴이어야 합니다. 스캐너는 소스 텍스트를 직접 읽으므로 매크로로 인수를 감싸거나 C++ 주석에 호출 예제를 넣지 마세요.

영어 리터럴의 내용을 `en` 열에 정확히 복사합니다. 언리얼은 번역을 불러올 때 원문 해시를 확인합니다. 표현만 수정할 때에는 키를 유지하고 모든 번역을 검토합니다. 같은 네임스페이스와 키 조합에는 영어 원문과 카탈로그 행이 각각 하나씩 있어야 합니다. 마지막 호출을 삭제하면 해당 행도 삭제하세요.

## 서식 유지하기

| 카탈로그 표기 | 규칙 |
| --- | --- |
| `{0}`, `{Name}` | 대소문자, 철자, 사용 횟수를 유지합니다. 순서는 변경할 수 있습니다. |
| `\n` / `\r` / `\t` | 필드 안의 줄 바꿈, 캐리지 리턴, 탭을 나타냅니다. |
| `\"` / `\\` | 큰따옴표와 역슬래시 자체를 나타냅니다. |
| `\x20` | 번역 끝에 의도적으로 넣은 공백을 유지합니다. |

식별자, Markdown 구문, 링크 대상, 슬래시 명령 토큰, MCP 필드, 작성자가 입력한 내용은 유지하고 주변 인터페이스를 번역합니다. 언어를 추가하려면 헤더에 고유한 언어 코드를 넣고 모든 행을 번역한 다음 리소스를 다시 생성합니다. 해당 가이드와 배포 검사도 갱신하세요.

## 편집기에서 확인하기

C++를 변경했다면 다시 빌드하고 대상 언어로 편집기를 실행합니다. 톱니바퀴 메뉴, 표 도구, 참조 검색, 충돌 경고, 실제 값이 포함된 메시지를 확인합니다. 패널 폭을 줄여 레이블이 잘리거나 글자가 누락되는지, 단축키를 쉽게 읽을 수 있는지도 확인하세요.

Unreal MCP가 실행 중일 때 [상호작용 검사](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1)를 실행할 수 있습니다. `-Language en` 또는 `-Language ja`는 테스트용 문구만 선택합니다. 편집기 언어는 별도로 변경하세요.
