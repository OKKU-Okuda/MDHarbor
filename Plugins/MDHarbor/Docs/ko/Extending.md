# MDHarbor 확장하기

[MDHarbor](../../README.md) · [편집기 안내](Guide.md) · [Markdown](Markdown.md) · [현지화](Localization.md) · [테스트](Testing.md)

[공개 API](../../Source/MDHarbor/Public/Extensions/MDHarborExtensions.h)로 명령, 미리 보기, 환경 설정 버튼, 가져오기 및 내보내기 규칙을 등록합니다. 필요한 기능만 선택할 수 있습니다. 아래 예제에서는 체크리스트와 편집 가능한 검토 상태를 추가합니다. 확장 기능이 없어도 다른 Markdown 편집기에서 작업 목록과 언어 이름이 지정된 코드 블록의 원문을 읽을 수 있습니다.

## 설치 위치 선택

- **별도 플러그인** — 아래 세 파일을 `Plugins/DocReview/`에 저장합니다. 플러그인을 활성화하고 에디터 타깃을 빌드한 다음 에디터를 다시 엽니다. 이 방식은 버전과 배포 주기를 따로 관리할 수 있습니다.
- **프로젝트 모듈** — 프로젝트 루트에 `Source/DocReview/`만 둡니다. `.uproject`의 `Modules` 배열에 아래의 `DocReview` 항목을 추가하고 `Plugins`에서 `MDHarbor`를 활성화합니다. `ExtraModuleNames.Add("DocReview");`는 에디터 타깃 생성자에만 추가합니다.
- **같은 플러그인** — `Source/`에서 본체 옆에 모듈을 두고 [플러그인 설명 파일](../../MDHarbor.uplugin)에 항목을 추가합니다. 세 방식 모두 같은 `.Build.cs`를 사용합니다. 본체는 `Default` 단계에서 로드됩니다. 일반 시작에는 `PostEngineInit`을 선택합니다. `None`을 지정하면 별도로 활성화해야 하며 빌드에는 포함됩니다.

### `DocReview.uplugin`

```json
{
  "FileVersion": 3,
  "Version": 1,
  "VersionName": "1.0",
  "FriendlyName": "Document Review",
  "Plugins": [{ "Name": "MDHarbor", "Enabled": true }],
  "Modules": [
    { "Name": "DocReview", "Type": "Editor", "LoadingPhase": "PostEngineInit" }
  ]
}
```

### `Source/DocReview/DocReview.Build.cs`

```csharp
/** @file Build a project-side editor extension against public headers only. */
using UnrealBuildTool;

/** Keep review commands and their Slate presentation in the editor. */
public class DocReview : ModuleRules
{
    /** Use the same dependencies for a project module or a companion plugin. */
    public DocReview(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core", "CoreUObject", "Engine", "InputCore", "Slate", "SlateCore", "MDHarbor"
        });
    }
}
```

### `Source/DocReview/Private/DocReviewModule.cpp`

```cpp
/** @file Register review commands, a preview, a preferences action and a transfer policy. */
#include "CoreMinimal.h"
#include "Extensions/MDHarborExtensions.h"
#include "Misc/MessageDialog.h"
#include "Modules/ModuleManager.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "DocReview"

DEFINE_LOG_CATEGORY_STATIC(LogDocReview, Log, All);

/** Keep all review features under one user preference and one registration handle. */
class FDocReviewModule final : public IModuleInterface
{
public:
    /** Each feature is independent. This example chooses to roll back if any registration fails. */
    void StartupModule() override
    {
        FText Error;
        if (!RegisterFeatures(Error))
        {
            ReleaseFeatures();
            UE_LOG(LogDocReview, Error, TEXT("DocReview registration failed. %s"), *Error.ToString());
        }
    }

    /** Release the callbacks before the module code is unloaded. */
    void ShutdownModule() override { ReleaseFeatures(); }

private:
    using API = FMDHarborExtensions;
    using EStage = EMDHarborTransferStage;
    FDelegateHandle Provider;

    /** Show help only on an explicit user action. */
    static void ShowUsage()
    {
        FMessageDialog::Open(EAppMsgType::Ok,
            LOCTEXT("Usage", "Insert tasks with /review or add a status with /review-status."));
    }

    /** One provider handle removes every feature that this module still owns. */
    void ReleaseFeatures()
    {
        if (!Provider.IsValid()) return;
        const bool bRemoved = API::Unregister(Provider);
        ensure(bRemoved);
        Provider.Reset();
    }

    /** Keep a returned feature handle if the feature should be detachable on its own. */
    bool RegisterFeatures(FText& Error)
    {
        Provider = API::RegisterProvider({
            TEXT("DocReview.Commands"), LOCTEXT("Name", "Document review"),
            LOCTEXT("About", "Add checklists and review status previews."), 20
        }, &Error);
        if (!Provider.IsValid()) return false;

        FMDHarborSlashCommand Tasks;
        Tasks.Command = TEXT("/review-list");
        Tasks.Aliases.Add(TEXT("/review"));
        Tasks.Label = LOCTEXT("Tasks", "Review checklist");
        Tasks.Description = LOCTEXT("TasksHint", "Insert review tasks for this location.");
        Tasks.Keywords = TEXT("verify reproduce");
        Tasks.bAllowInCells = true;
        Tasks.CreateForContext = [](const FMDHarborCommandContext& Context)
        {
            // Keep the short version portable to inline and table editors.
            return Context.Surface == MDHarbor::Surface::Document
                ? FString(TEXT("- [ ] Reproduce\n- [ ] Verify the fix"))
                : FString(TEXT("- [ ] Verify the fix"));
        };

        FMDHarborSlashCommand Status;
        Status.Command = TEXT("/review-status");
        Status.Label = LOCTEXT("Status", "Review status");
        Status.Description = LOCTEXT("StatusHint", "Insert a review status code block.");
        Status.FenceLanguage = TEXT("review-status");
        Status.CreateContent = []() { return FString(TEXT("Pending")); };

        FMDHarborCodeLanguage Language;
        Language.TypeId = FName(*Status.FenceLanguage);
        Language.DisplayName = Status.Label;
        Language.Aliases.Add(TEXT("review-state"));
        Language.Keywords = {TEXT("Pending"), TEXT("Accepted"), TEXT("Blocked")};
        Language.bAutoIndent = false;
        Language.bAutoDedent = false;

        FMDHarborFenceRenderer Renderer;
        Renderer.Language = Status.FenceLanguage;
        Renderer.Aliases = Language.Aliases;
        Renderer.CreatePreview = [](const TAttribute<FString>& Body) -> TSharedPtr<SWidget>
        {
            // Capture the live attribute by value. The source remains in the host editor.
            return SNew(STextBlock).AutoWrapText(true).Text_Lambda([Body]()
            {
                return FText::Format(LOCTEXT("Preview", "Review status ({0})"),
                    FText::FromString(Body.Get().TrimStartAndEnd()));
            });
        };

        FMDHarborPreferenceAction Help;
        Help.Id = TEXT("Help");
        Help.Label = LOCTEXT("Help", "Show usage");
        Help.Description = LOCTEXT("HelpHint", "Show the available review commands.");
        Help.Execute = &FDocReviewModule::ShowUsage;

        FMDHarborShortcut Shortcut;
        Shortcut.Id = Help.Id;
        Shortcut.Label = Help.Label;
        Shortcut.Chord = FInputChord(EKeys::U, true, true, false, false);
        Shortcut.Execute = [](const FMDHarborShortcutContext&)
        {
            ShowUsage();
            return true;
        };

        // Stop on the first error. Each successful call returns an individual lifetime handle.
        return API::RegisterCommand(Provider, MoveTemp(Tasks), &Error).IsValid()
            && API::RegisterCommand(Provider, MoveTemp(Status), &Error).IsValid()
            && API::RegisterLanguage(Provider, MoveTemp(Language), &Error).IsValid()
            && API::RegisterRenderer(Provider, MoveTemp(Renderer), &Error).IsValid()
            && API::RegisterAction(Provider, MoveTemp(Help), &Error).IsValid()
            && API::RegisterShortcut(Provider, MoveTemp(Shortcut), &Error).IsValid()
            && API::RegisterTransfer(Provider, EStage::ImportSheet, &Transform, &Error).IsValid()
            && API::RegisterTransfer(Provider, EStage::ExportSheet, &Transform, &Error).IsValid()
            && API::RegisterTransfer(Provider, EStage::ExportBundle, &Transform, &Error).IsValid();
    }

    /** Mark exported bundles, remove that marker on import and veto sheets on hold. */
    static bool Transform(const FMDHarborTransferContext& Context, FString& Markdown, FText& Error)
    {
        const FString Marker = TEXT("<!-- DocReview export -->");
        switch (Context.Stage)
        {
        case EMDHarborTransferStage::ImportSheet:
            if (Markdown.RemoveFromStart(Marker, ESearchCase::CaseSensitive))
            {
                if (!Markdown.RemoveFromStart(TEXT("\r\n"))) Markdown.RemoveFromStart(TEXT("\n"));
            }
            break;
        case EMDHarborTransferStage::ExportSheet:
            if (Markdown.StartsWith(TEXT("<!-- hold -->"), ESearchCase::CaseSensitive))
            {
                Error = FText::Format(LOCTEXT("Held", "Remove the review hold from {0} before export."),
                    FText::FromString(Context.SheetTitle));
                return false;
            }
            break;
        case EMDHarborTransferStage::ExportBundle:
            Markdown = Marker + TEXT("\n") + Markdown;
            break;
        }
        return true;
    }
};

IMPLEMENT_MODULE(FDocReviewModule, DocReview)
#undef LOCTEXT_NAMESPACE
```

## 동작 확인

1. 빈 단락에 `/review`를 입력하고 Enter를 누르면 작업 두 개가 추가됩니다. 표의 셀에서 같은 별칭을 사용하면 하나만 추가됩니다.
2. `/review-status`를 선택한 후 `Pending`을 수정합니다. 원문에 맞춰 표시가 바뀝니다. 언어를 `review-state`로 지정한 코드 블록을 직접 작성해도 같은 미리 보기를 사용합니다.
3. 톱니바퀴 → **환경 설정** → **확장 기능** → **Document review**에서 **Show usage** (Ctrl+Shift+U)를 선택합니다. 확장 기능을 끄면 명령은 사라지지만 원문은 계속 읽을 수 있습니다. 확인 후 다시 켭니다.
4. 시트 맨 앞에 `<!-- hold -->`를 넣어 게시한 후 내보냅니다. 해당 시트 이름이 표시되고 내보내기가 취소됩니다. 표시를 지우고 다시 게시한 뒤 내보내면 결과물 앞에 `<!-- DocReview export -->`가 붙습니다. 가져올 시트가 이 표시로 시작하면 표시를 제거합니다.

## 등록과 환경 설정

- 일반 `IModuleInterface`의 `StartupModule`에서 `RegisterProvider`를 한 번 호출해 고유 ID를 확보합니다. 반환된 핸들로 기능을 개별 등록할 수 있습니다. 첫 기능을 등록하면 설정 카드가 나타납니다. 만료된 핸들, 개별 기능 핸들, UI 티켓으로는 기능을 추가할 수 없습니다.
- 개별 핸들을 보관하면 `Unregister(Feature)`로 해당 기능만 제거할 수 있습니다. 다른 명령과 미리 보기는 계속 작동합니다. `ShutdownModule`에서는 `Unregister(Provider)`로 나머지를 모두 해제합니다. 개별 등록 실패 시 이미 등록한 기능은 유지됩니다. 모든 기능을 한 번에 검증하고 등록하려면 `Register(FMDHarborExtension, &Error)`를 사용합니다.
- 게임 스레드에서 콜백과 변경 알림 처리가 끝난 뒤 등록합니다. 고유하고 변하지 않는 `Id`를 지정합니다. 핸들이 유효하지 않으면 해당 호출이 실패한 것입니다. `Error`를 확인하세요. 확장 기능 ID, 작업 ID, `/`를 제외한 명령 이름, 언어 이름과 별칭은 ASCII 1~64자로 작성합니다. 영문자로 시작하고 영문자, 숫자, `-`, `_`, `.`을 이어 쓸 수 있습니다. 대소문자는 구분하지 않습니다. 꺼 둔 확장 기능의 등록 이름과 기본 명령 및 별칭도 예약됩니다.
- ID `MDHarbor`는 기본 명령의 소유자를 나타내는 예약된 이름입니다. `MDHarbor.Mermaid`는 검증된 Mermaid를 활성화할 때만 등록할 수 있습니다.
- `DisplayName`을 생략하면 ID가 표시됩니다. `Description`은 현지화할 수 있게 작성하고 `bEnabledByDefault`로 기본 상태를 지정합니다. `Actions` 항목마다 해당 확장 내에서 고유한 ID, `Label`, `Execute` 콜백을 제공합니다. 버튼에 설명을 추가할 수 있습니다. Markdown을 여는 것만으로는 작업이 실행되지 않습니다.
- `FMDHarborExtensions::List()`는 명령, 언어, `bTransforms`, `bRegistered`, `bEnabled` 및 작업 정보의 스냅샷을 반환합니다. `IsEnabled`는 사용자의 설정을 알려 줍니다. 선택적 렌더러가 설치되지 않았을 수 있습니다. 명시적으로 버튼을 클릭할 때 `InvokeAction(Action)`을 호출합니다. 비활성화하거나 등록을 교체 또는 해제하면 기존 티켓이 만료됩니다. `OnChanged()`에서 변경된 ID를 받으면 `List()`를 다시 호출합니다. 약한 참조로 구독하거나 종료 시 수신기를 제거하세요.
- `SetEnabled(Id, false, false)`는 현재 세션에서만 명령, 작업, 미리 보기 및 가져오기와 내보내기 처리를 끕니다. 마지막 인수를 생략하면 에디터의 프로젝트별 사용자 설정 중 `[MDHarbor.Extensions]`에 저장됩니다. 같은 등록을 다시 활성화하면 열려 있는 미리 보기에 최신 원문이 반영됩니다.
- 모듈을 언로드하기 전에 백그라운드 작업을 취소하고 타이머를 멈추고 별도로 보유한 위젯 참조를 해제합니다. 게임 스레드에서 `Unregister(Provider)`을 호출하면 열린 미리 보기가 분리되고 약한 참조로 연결된 편집 작업이 만료됩니다. 같은 ID를 다시 등록해도 새 핸들이 발급되며 분리된 뷰는 다시 연결되지 않습니다.

## 슬래시 명령과 삽입 위치

[기본 명령 카탈로그](../../Source/MDHarbor/Private/Extensions/Commands/Catalog/MDHarborCatalog.h)는 용도별로 명령을 관리합니다. 외부 명령은 `FMDHarborSlashCommand`를 `RegisterCommand`에 전달하거나 일괄 등록 시 `Commands`에 추가합니다. 본체의 비공개 열거형이나 카탈로그는 수정할 필요가 없습니다.

- `Command`와 `Aliases` 각 항목은 `/`로 시작하고 메뉴에서 한 행으로 표시됩니다. `Keywords`는 검색에만 쓰입니다. 고정 텍스트는 `Content`에 입력합니다. 동적으로 만들려면 `CreateContent`와 `CreateForContext` 중 하나를 지정해 고정 텍스트를 대체합니다. 검색할 때는 팩터리가 실행되지 않습니다. 선택하면 `Context.Command`에 항상 정식 명령 이름이 전달됩니다.
- `Context.Surface`의 타입은 `FName`입니다. 기본 위치는 `Document`입니다. `bAllowInline`은 `Inline`을, `bAllowInCells`는 `Inline`과 `Cell`을 모두 허용합니다. 알 수 없는 위치에서는 단순한 내용을 반환합니다. 중첩된 표 등 지원하지 않는 블록은 거부됩니다. `FenceLanguage`를 지정했다면 구분자를 제외한 코드 본문만 반환합니다.
- `bool FMDHarborExtensions::ListCommands(FName Surface, const FString& Query, TArray<FMDHarborCommandInfo>& Out)`는 팩터리를 실행하지 않고 활성화된 외부 명령을 포함해 현재 메뉴의 검색 결과를 표시 순서대로 `Out`에 담습니다. 지원하지 않는 삽입 위치에서는 `false`를 반환합니다.
- 활성화된 외부 명령을 로컬 변수 `FString Markdown`으로 확장하려면 `FMDHarborExtensions::ExpandCommand(TEXT("/review"), TEXT("Cell"), Markdown)`의 반환값을 확인합니다.

## 코드 언어와 단축키 추가

- [코드 언어 규칙](../../Source/MDHarbor/Public/Extensions/MDHarborCodeLanguage.h)에는 기본 언어와 동일한 토큰 분석기가 사용됩니다. `RegisterLanguage`에 표준 `TypeId`, 번역된 `DisplayName`, 필요한 별칭을 전달하세요. 키워드, 형식 이름, 주석 구분 기호, 색상, 들여쓰기를 설정할 수 있습니다. 언어 선택기와 구문 강조는 미리 보기와 독립적으로 작동합니다. Markdown 원본 표기를 유지하며 확장 기능을 꺼도 별칭은 예약됩니다.
- [단축키](../../Source/MDHarbor/Public/Extensions/MDHarborShortcuts.h)는 `FInputChord`와 번역된 레이블로 정의합니다. Ctrl 또는 Ctrl+Shift에 영문자, 숫자, F1~F12를 조합합니다. 예약 키, 중복된 키 조합, 같은 확장 기능에서 중복된 ID는 등록되지 않습니다. `ListShortcuts()`로 활성 단축키를 조회하고 `InvokeShortcut(Info, Context)`로 실행하세요. 편집 전에 `Context.Surface`와 `Context.bReadOnly`를 확인합니다. 키를 처리하지 않으려면 `false`를 반환합니다.

## 미리 보기 삽입과 렌더러 구현

직접 만든 Slate 편집기에서 [공개 미리 보기 호스트](../../Source/MDHarbor/Public/Extensions/MDHarborCodePreview.h)를 사용할 수 있습니다. `FMDHarborCodePreview::Supports(LanguageId)`는 표시 형식의 지원 여부를 알려 줍니다. 꺼 둔 렌더러와 선택적 Mermaid도 포함합니다. 읽기 전용 호스트는 `auto View = FMDHarborCodePreview::Create(TEXT("review-state"), TEXT("Pending"));`로 만들고 `View.Widget`의 유효성을 확인한 후 연결합니다. 알 수 없는 언어는 빈 핸들을 반환합니다. 원문 변경은 `View.OnSourceChanged.ExecuteIfBound(FText::FromString(Body));`로 전달합니다.

렌더러마다 팩터리를 하나만 제공합니다. 결과가 null이면 원문을 표시합니다. `CreatePreview`에서는 예제처럼 갱신되는 속성을 값으로 캡처합니다. 상호작용이 필요하면 [실시간 미리 보기 API](../../Source/MDHarbor/Public/Extensions/MDHarborFencePreview.h)를 사용합니다.

1. `SMDHarborFencePreview`에서 파생하고 `const FMDHarborFenceContext&`를 받는 팩터리를 `CreateLivePreview`에 연결합니다. 임시 컨텍스트가 사라지기 전에 언어, 초기 원문, `bDark`와 필요한 델리게이트를 복사합니다.
2. `SetSource`로 원문을 그대로 받습니다. 비용이 큰 렌더링 요청은 묶어서 처리하고 이전 요청의 결과는 버립니다. `SetSource`에서 원문을 다시 쓰지 마세요. 사용자가 직접 예제를 삽입할 때만 연결된 `OnInsertSample`을 사용합니다. 진단 위치는 1부터 시작하는 줄 번호를 `OnGoToLine`에 전달합니다.
3. `Inspect`는 가벼운 `FMDHarborPreviewStatus`를 반환합니다. 마지막으로 성공한 화면을 유지하는 동안 `Requested`와 `Rendered`를 따로 추적합니다. `Request`에는 `Refresh` 또는 `ToggleTheme` 중 지원하는 동작을 구현합니다. 상태 확인이나 동작 재현으로 설치 프로그램이 실행되지는 않습니다.

## 가져오기와 내보내기

`RegisterTransfer`는 지정한 단계에서만 실행됩니다. 같은 확장 기능의 처리기는 등록순으로 실행됩니다. 일괄 등록한 `Transform`은 모든 단계에서 실행됩니다. `Transform`은 `DocumentTitle`, `SheetTitle`과 처리 단계를 받습니다. `Order`가 작은 순서로 실행하며 같으면 ID의 사전 순서를 따릅니다. 다른 모듈에서도 `FMDHarborExtensions::ApplyTransfer(Context, Markdown, OutError)`로 같은 과정을 실행할 수 있습니다. 작업용 사본에서 수정하며, 이유를 설정하고 `false`를 반환하면 변경 사항을 버리고 호출자의 원문을 유지합니다.

- `ImportSheet`는 미리 보기와 실제 적용 시 각각 실행될 수 있습니다. 부수 효과 없이 같은 입력에 같은 결과를 반환하세요.
- 게시한 각 시트에서 `ExportSheet`를 실행한 다음 `SheetTitle`을 비워 `ExportBundle`을 한 번 실행합니다. 이후에 첨부 파일을 수집합니다.
- 일반 열기, 색인 생성, 편집, 저장에는 이 처리가 적용되지 않습니다.

## 선택적 Mermaid 모듈

[Mermaid 모듈](../../Source/Mermaid/MDHarborMermaid/Private/MDHarborMermaidModule.cpp)은 `MDHarbor.Mermaid`로 등록되며 예약된 언어 `mermaid`와 `mmd`를 담당합니다. 기본 `/mermaid` 명령은 렌더러 없이도 사용할 수 있습니다. [미리 보기 위젯](../../Source/Mermaid/MDHarborMermaid/Private/Preview/SMDHarborMermaidPreview.cpp)은 연속된 렌더링 요청을 묶고 가시 영역에 맞춰 브라우저를 할당하며 오류에서 복구합니다.

- 데스크톱용 `EditorNoCommandlet` 모듈과 별도 `MDHarborMermaidTests` 모듈의 `LoadingPhase`는 `None`입니다. [빌드 규칙](../../Source/Mermaid/MDHarborMermaid/MDHarborMermaid.Build.cs)은 `Target.bCompileCEF3`가 참일 때만 `WebBrowser`를 추가합니다. 그 외에는 렌더러 없이 `FDefaultModuleImpl`을 사용합니다.
- [본체의 검사 코드](../../Source/MDHarbor/Private/Extensions/Optional/MDHarborMermaidRuntime.cpp)는 브라우저 설정, 렌더링 가능 여부와 모듈 유무를 확인합니다. 공유 작업 스레드에서 `Resources/ThirdParty/mermaid/`의 스크립트와 라이선스를 지정된 해시와 비교합니다. 게임 스레드가 고정된 이름의 모듈을 `IModuleInterface`로 로드합니다. `StartupModule`에서 등록한 리스너가 검증된 데이터를 한 번만 받아 `RegisterRenderer`를 호출합니다. 수동으로 로드해도 검증은 생략되지 않습니다. Markdown에서 실행 파일을 지정하거나 설치를 시작할 수 없습니다.
- [환경 설정](../../Source/MDHarbor/Private/UI/Preferences/SMDHarborPreferences.cpp)에서 Mermaid를 켜거나 설치하거나 배치 파일 실행 후 다시 확인합니다. `-NoMDHarborMermaid`는 현재 프로세스에서만 기능을 끕니다. 설정은 `[MDHarbor]`의 `bEnableMermaid`에 저장됩니다. 로드된 런타임은 모듈이 종료될 때까지 검증한 바이트를 유지합니다.

## 대용량 문서와 스레드별 역할

[시트 로더](../../Source/MDHarbor/Private/Storage/Loading/MDHarborSheetLoader.cpp)는 변경할 수 없는 요청을 기반으로 매니페스트, Markdown과 초안의 스냅샷을 만듭니다. [크기가 제한된 큐](../../Source/MDHarbor/Private/Storage/Loading/MDHarborReadQueue.h)는 요청자마다 실행 중인 작업 하나와 대기 중인 최신 요청 하나만 유지합니다. [읽기 코드](../../Source/MDHarbor/Private/Storage/Loading/MDHarborTextReader.cpp)는 UTF-8과 BOM이 있는 UTF-16을 청크 단위로 디코딩합니다. 줄바꿈 형식이 섞여 있어도 원래 문자 위치와 논리적 줄 번호를 보존합니다. 에디터는 준비된 블록, 정규화된 줄 시작 위치와 제목을 재사용합니다.

Slate, UObject 접근, 팩터리 및 가져오기와 내보내기 콜백은 게임 스레드에서 실행합니다. 일반적인 시트 이동은 비동기식이며 도중에 파일이 바뀌면 횟수를 제한해 다시 시도합니다. 스크립트에서 명시적으로 열기, 충돌 확인, 게시, 트랜잭션 마무리, 사용자가 요청한 프로젝트 보고서 생성에는 동기 작업이 포함될 수 있습니다. 자동 저장, 삭제와 게시 전에 직전에 저장한 초안과 비교합니다. 렌더러를 추가할 때 형식을 변환할 필요가 없습니다.
