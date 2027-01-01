# 扩展 MDHarbor

[MDHarbor](../../README.md) · [编辑器指南](Guide.md) · [Markdown](Markdown.md) · [本地化](Localization.md) · [测试](Testing.md)

通过[公开 API](../../Source/MDHarbor/Public/Extensions/MDHarborExtensions.h) 可以按需注册命令、预览、偏好设置按钮以及导入和导出规则。下面的示例添加了检查清单和可编辑的评审状态。即使没有安装扩展，其他 Markdown 编辑器也能显示任务和带语言标识的代码块原文。

## 选择一种部署方式

- **独立插件** — 将下面三个文件放在 `Plugins/DocReview/` 下。启用插件，构建编辑器目标并重新打开编辑器。这种方式方便单独管理版本和发布周期。
- **项目模块** — 仅将 `Source/DocReview/` 放在项目根目录下。将下面的 `DocReview` 模块条目复制到 `.uproject` 的 `Modules` 数组，并在 `Plugins` 中启用 `MDHarbor`。仅在编辑器目标的构造函数中添加 `ExtraModuleNames.Add("DocReview");`。
- **同一插件内的模块** — 将模块放在 `Source/` 下，与主模块并列，然后在[插件描述文件](../../MDHarbor.uplugin)中添加模块条目。三种方式共用同一份 `.Build.cs`。主模块在 `Default` 阶段加载。常规启动时选择 `PostEngineInit`。选择 `None` 时需要自行触发加载，模块仍然参与构建。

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

## 验证扩展

1. 在空段落输入 `/review` 并按 Enter，应插入两条任务。在表格单元格中输入同一个别名，只会插入一条任务。
2. 选择 `/review-status`，修改 `Pending`。显示内容会随原文更新。手动编写语言为 `review-state` 的代码块也会使用同一预览。
3. 打开齿轮菜单 → **偏好设置** → **扩展** → **Document review**，点击 **Show usage** (Ctrl+Shift+U)。关闭扩展后，确认命令消失且原文仍然可读，然后重新启用。
4. 在工作表最开头写入 `<!-- hold -->`，发布后导出。示例会取消导出并显示工作表名称。删除该标记，重新发布并导出，导出文件将以 `<!-- DocReview export -->` 开头。导入时，如果工作表以该标记开头，示例会将其移除。

## 注册和偏好设置

- 在标准 `IModuleInterface` 的 `StartupModule` 中调用一次 `RegisterProvider` 来保留唯一 ID。使用返回的句柄逐项注册功能。首次注册功能后才会显示设置卡片。已失效的句柄、单项功能句柄和界面票据都不能用作所有者句柄。
- 保存功能句柄后，可用 `Unregister(Feature)` 单独移除该功能，其他命令和预览不受影响。在 `ShutdownModule` 中用 `Unregister(Provider)` 释放整个组。单项注册失败时已注册的功能仍可使用。若需一次性验证并注册所有功能，请使用 `Register(FMDHarborExtension, &Error)`。
- 在游戏线程上注册，避开回调执行和变更通知期间。请指定稳定且唯一的 `Id`。句柄无效表示此次调用失败，请检查 `Error`。扩展 ID、操作 ID、去掉 `/` 的命令名、代码块语言名和别名均为 1 至 64 个 ASCII 字符。首字符必须是英文字母，后续可使用英文字母、数字、`-`、`_` 和 `.`。匹配时忽略大小写。禁用后，已注册的名称仍然保留。内置命令名及其别名也属于保留名称。
- ID `MDHarbor` 保留给内置命令的所有者。 只有在激活已验证的 Mermaid 时才能注册 `MDHarbor.Mermaid`。
- 未指定 `DisplayName` 时会显示 ID。填写可本地化的 `Description`，用 `bEnabledByDefault` 设置初始状态。每个 `Actions` 条目都需要扩展内唯一的 ID、`Label` 和 `Execute` 回调。可以为按钮提供说明。打开 Markdown 不会触发这些操作。
- `FMDHarborExtensions::List()` 返回快照，其中包含命令、语言、`bTransforms`、`bRegistered`、`bEnabled` 和操作信息。`IsEnabled` 表示用户的偏好，可选渲染器仍有可能尚未安装。仅在用户明确点击时调用 `InvokeAction(Action)`。禁用、替换或注销扩展都会使旧票据失效。`OnChanged()` 发出变更的 ID 后，重新调用 `List()`。使用弱引用订阅事件，或在关闭模块时移除监听器。
- `SetEnabled(Id, false, false)` 仅在当前会话禁用命令、操作、预览和导入导出处理。省略最后一个参数会将选择写入编辑器针对本项目的用户设置 `[MDHarbor.Extensions]`。重新启用同一注册项后，已打开的预览会使用最新原文恢复显示。
- 卸载模块前，取消后台任务、停止计时器并释放额外保留的控件引用。在游戏线程中调用 `Unregister(Provider)` 后，现有预览会断开连接，通过弱引用绑定的编辑操作也随之失效。重新注册相同 ID 会获得新句柄，已断开的视图不会重新连接。

## 斜杠命令和插入位置

[内置命令目录](../../Source/MDHarbor/Private/Extensions/Commands/Catalog/MDHarborCatalog.h)按用途对命令分组。外部模块将 `FMDHarborSlashCommand` 传给 `RegisterCommand` 或加入批量注册时的 `Commands`，无需修改主模块的私有枚举或目录。

- `Command` 和 `Aliases` 中的各项均以 `/` 开头，共用一个菜单项。`Keywords` 仅用于搜索。固定内容直接写入 `Content`。需要动态生成时，选择 `CreateContent` 或 `CreateForContext` 之一来覆盖固定内容。搜索期间不会执行工厂函数。选中后，`Context.Command` 始终为正式命令名。
- `Context.Surface` 的类型是 `FName`。默认插入位置为 `Document`。`bAllowInline` 增加 `Inline`，`bAllowInCells` 同时增加 `Inline` 和 `Cell`。对未知位置应返回简单内容。不支持的块（如嵌套表格）会被拒绝。指定 `FenceLanguage` 时，只返回不含围栏符号的代码正文。
- `bool FMDHarborExtensions::ListCommands(FName Surface, const FString& Query, TArray<FMDHarborCommandInfo>& Out)` 不执行工厂函数，按菜单显示顺序将当前匹配项（含已启用的外部命令）写入 `Out`。不支持的插入位置会返回 `false`。
- 要将已启用的外部命令展开到局部变量 `FString Markdown`，请检查 `FMDHarborExtensions::ExpandCommand(TEXT("/review"), TEXT("Cell"), Markdown)` 的返回值。

## 添加代码语言和快捷键

- [代码语言规则](../../Source/MDHarbor/Public/Extensions/MDHarborCodeLanguage.h)与内置语言共用词法分析器。向 `RegisterLanguage` 提供规范的 `TypeId`、本地化 `DisplayName` 和可选的别名。可设置关键字、类型名、注释符、颜色和缩进。语言选择和语法高亮不依赖预览。原始 Markdown 标记保持不变。禁用扩展后仍会保留别名。
- [快捷键](../../Source/MDHarbor/Public/Extensions/MDHarborShortcuts.h)使用 `FInputChord` 和本地化标签。将 Ctrl 或 Ctrl+Shift 与字母、数字或 F1–F12 组合使用。保留键、重复的组合键或同一扩展内重复的 ID 均无法注册。用 `ListShortcuts()` 获取当前有效的快捷键，通过 `InvokeShortcut(Info, Context)` 触发。编辑前请检查 `Context.Surface` 和 `Context.bReadOnly`。若不处理该键，请返回 `false`。

## 嵌入预览或实现渲染器

在自己的 Slate 编辑器中可使用[公开的预览接口](../../Source/MDHarbor/Public/Extensions/MDHarborCodePreview.h)。`FMDHarborCodePreview::Supports(LanguageId)` 表示是否有对应的显示布局，也包括已禁用的渲染器和可选的 Mermaid。通过 `auto View = FMDHarborCodePreview::Create(TEXT("review-state"), TEXT("Pending"));` 创建只读预览。检查 `View.Widget` 有效后再挂载。未知语言返回空句柄。使用 `View.OnSourceChanged.ExecuteIfBound(FText::FromString(Body));` 转发原文变更。

每个渲染器必须且只能提供一个工厂函数。结果为 null 时显示原文。使用 `CreatePreview` 时，像示例那样按值捕获会更新的属性。需要交互时，使用[实时预览接口](../../Source/MDHarbor/Public/Extensions/MDHarborFencePreview.h)。

1. 从 `SMDHarborFencePreview` 派生控件。将接收 `const FMDHarborFenceContext&` 的工厂函数绑定到 `CreateLivePreview`。在临时上下文失效前复制语言、初始原文、`bDark` 和所需的委托。
2. 通过 `SetSource` 接收完整原文。合并开销较大的渲染请求并丢弃过期结果。不要在 `SetSource` 中写回原文。仅在用户主动插入示例时调用已绑定的 `OnInsertSample`。通过 `OnGoToLine` 跳转到诊断位置，行号从 1 开始。
3. `Inspect` 返回轻量的 `FMDHarborPreviewStatus`。保留上次成功渲染的画面时，分别记录 `Requested` 和 `Rendered`。在 `Request` 中实现支持的显示操作 `Refresh` 或 `ToggleTheme`。检查状态或重放操作都无法启动安装程序。

## 导入和导出

使用 `RegisterTransfer` 选择处理阶段。同一扩展内的处理函数按注册顺序执行。批量注册的 `Transform` 在所有阶段执行。 `Transform` 接收 `DocumentTitle`、`SheetTitle` 和处理阶段。按 `Order` 从小到大执行，相同值按 ID 字典序排列。其他模块可通过 `FMDHarborExtensions::ApplyTransfer(Context, Markdown, OutError)` 执行同一流程。处理在工作副本上进行。填写原因并返回 `false` 会丢弃更改，保留调用方的原文。

- `ImportSheet` 可能在预览和正式应用时各执行一次。应避免副作用，相同输入应得到相同结果。
- 每张已发布的工作表执行一次 `ExportSheet`，然后将 `SheetTitle` 置空并执行一次 `ExportBundle`，最后收集附件。
- 常规打开、索引、编辑和保存不经过这些回调。

## 可选的 Mermaid 模块

[Mermaid 模块](../../Source/Mermaid/MDHarborMermaid/Private/MDHarborMermaidModule.cpp)以 `MDHarbor.Mermaid` 注册，负责保留的语言标识 `mermaid` 和 `mmd`。没有渲染器时，内置 `/mermaid` 命令仍然可用。[预览控件](../../Source/Mermaid/MDHarborMermaid/Private/Preview/SMDHarborMermaidPreview.cpp)会合并连续的渲染请求，根据可见范围分配浏览器并在错误后恢复。

- 桌面端 `EditorNoCommandlet` 模块和独立的 `MDHarborMermaidTests` 模块均将 `LoadingPhase` 设为 `None`。[构建规则](../../Source/Mermaid/MDHarborMermaid/MDHarborMermaid.Build.cs)仅在 `Target.bCompileCEF3` 为真时添加 `WebBrowser`，其他情况下使用不含渲染器的 `FDefaultModuleImpl`。
- [主模块的检查流程](../../Source/MDHarbor/Private/Extensions/Optional/MDHarborMermaidRuntime.cpp)会检查浏览器设置、渲染能力和模块可用性。共享工作线程将 `Resources/ThirdParty/mermaid/` 内脚本和许可证的哈希与预设值进行比对。游戏线程使用 `IModuleInterface` 按固定名称加载模块。`StartupModule` 注册的监听器仅能接收一次已验证的数据，然后调用 `RegisterRenderer`。手动加载也无法跳过验证。Markdown 无法选择可执行文件或触发安装。
- 可在[偏好设置](../../Source/MDHarbor/Private/UI/Preferences/SMDHarborPreferences.cpp)中启用、安装 Mermaid 或在运行批处理文件后重新检查。`-NoMDHarborMermaid` 仅在当前进程禁用此功能。开关保存在 `[MDHarbor]` 的 `bEnableMermaid` 中。运行时加载后会一直保留已验证的字节，直至模块关闭。

## 大型文档和线程分工

[工作表加载器](../../Source/MDHarbor/Private/Storage/Loading/MDHarborSheetLoader.cpp)根据不可变请求生成清单、Markdown 和草稿的快照。[有界队列](../../Source/MDHarbor/Private/Storage/Loading/MDHarborReadQueue.h)为每个请求方保留一个执行中的任务和一个最新的待处理请求。[读取器](../../Source/MDHarbor/Private/Storage/Loading/MDHarborTextReader.cpp)分块解码 UTF-8 和带 BOM 的 UTF-16。混用换行符时，解析器仍保留原始字符偏移量和逻辑行号。编辑器复用准备好的块、规范化的行首位置以及标题。

Slate、UObject 访问、工厂函数和导入导出回调均留在游戏线程。常规工作表切换采用异步方式，读取过程中若遇到文件变化，会进行有限次数的重试。脚本显式打开、冲突检查、发布、事务收尾和用户请求的项目报告可能包含同步操作。自动保存、删除和发布前会核对上次保存的草稿。添加渲染器无需迁移文档格式。
