# MDHarbor を拡張する

[MDHarbor](../../README.md) · [操作ガイド](Guide.md) · [Markdown](Markdown.md) · [ローカライズ](Localization.md) · [テスト](Testing.md)

[公開 API](../../Source/MDHarbor/Public/Extensions/MDHarborExtensions.h) から、スラッシュコマンド、プレビュー、個人設定のボタン、インポート・エクスポートの処理を必要なものだけ登録できます。ここではチェックリストと、編集できるレビュー状態を追加します。拡張機能がない環境でも、通常の Markdown エディタでタスクとコードブロックの原文を読めます。

## 配置先を一つ選ぶ

- **別のプラグイン** — 次の 3 ファイルを `Plugins/DocReview/` に置き、プラグインを有効にします。エディタ用ターゲットをビルドし、エディタを起動し直します。拡張側でバージョンや配布時期を決められます。
- **プロジェクトのモジュール** — `Source/DocReview/` だけをプロジェクト直下に置きます。`.uproject` の `Modules` 配列に下記の `DocReview` の項目を追加し、`Plugins` で `MDHarbor` を有効にします。`ExtraModuleNames.Add("DocReview");` はエディタ用ターゲットのコンストラクタだけに追加します。
- **同じプラグイン** — `Source/` で本体と同じ階層にモジュールを置き、[プラグイン記述子](../../MDHarbor.uplugin) に登録します。どの配置でも `.Build.cs` は共通です。本体は `Default` で読み込まれます。通常起動には `PostEngineInit` を選びます。`None` を選ぶ場合もビルド対象に含まれますが、起動処理を別途用意します。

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

## 動作を確認する

1. 空の段落で `/review` と入力し、Enter で確定するとタスクが 2 件入ります。表のセルで同じ別名を使うと 1 件だけ入ります。
2. `/review-status` を選び、`Pending` を書き換えます。原文に合わせて表示が更新されます。手書きのコードブロックに言語名 `review-state` を付けても同じプレビューになります。
3. 歯車から **個人設定** → **拡張機能** → **Document review** を開き、**Show usage** (Ctrl+Shift+U) を押します。拡張をオフにするとコマンドが消え、原文は引き続き読めます。確認後にオンに戻します。
4. シートの先頭に `<!-- hold -->` を置いて公開し、エクスポートします。対象のシート名を表示して出力が中止されます。印を外して再公開すると、出力の先頭に `<!-- DocReview export -->` が付きます。インポート時はシートの先頭にこの印があれば取り除きます。

## 登録と個人設定

- 通常の `IModuleInterface` から、`StartupModule` で `RegisterProvider` を 1 回呼んで専用の ID を確保します。返されたハンドルに対して機能を個別登録でき、最初の機能が登録されると設定カードが表示されます。古いハンドルや個別機能のハンドル、画面のチケットを所有者として使うことはできません。
- 個別の戻り値を保存して `Unregister(Feature)` を呼ぶと、その機能だけを解除できます。他のコマンドやプレビューは有効なままです。`ShutdownModule` では `Unregister(Provider)` で残りをまとめて解除します。個別登録に失敗しても、それまでの登録は残ります。全機能をまとめて検証・登録するには `Register(FMDHarborExtension, &Error)` を使います。
- 登録はゲームスレッドで、コールバックや変更通知の処理中を避けて行います。一意で安定した `Id` を指定します。ハンドルが無効ならその呼び出しは失敗しています。`Error` を確認してください。拡張 ID、アクション ID、`/` を除くコマンド名、言語名、別名は ASCII の 1〜64 文字です。英字で始め、続けて英数字と `-`、`_`、`.` を使えます。大文字と小文字は区別しません。無効にした拡張の登録名や、組み込みコマンドとその別名も予約されます。
- 組み込みコマンドの所有者を表す ID `MDHarbor` は予約済みです。 `MDHarbor.Mermaid` は検証済みの Mermaid を有効化するときだけ登録できます。
- `DisplayName` を省略すると ID が表示されます。`Description` に翻訳可能な説明を入れ、`bEnabledByDefault` で初期状態を決めます。`Actions` の各項目には拡張内で一意な ID、`Label`、`Execute` を指定します。任意の説明をボタンに付けられます。Markdown を開くだけで処理が実行されることはありません。
- `FMDHarborExtensions::List()` で、コマンド、言語、`bTransforms`、`bRegistered`、`bEnabled`、アクション情報のスナップショットを取得します。`IsEnabled` が示すのはユーザーの設定です。任意のレンダラーが未導入のこともあります。クリック時に `InvokeAction(Action)` を呼びます。無効化、登録の差し替え、解除で古いチケットは失効します。`OnChanged()` で対象 ID を受け取ったら `List()` を取り直します。通知は弱参照で購読するか、終了時に解除してください。
- `SetEnabled(Id, false, false)` は今のセッションだけコマンド、アクション、プレビュー、入出力処理をまとめて止めます。第 3 引数を省くとエディタのプロジェクト別ユーザー設定の `[MDHarbor.Extensions]` に保存します。同じ登録を再度有効にすれば、開いているプレビューも最新の原文で復帰します。
- モジュールをアンロードする前に、バックグラウンド処理とタイマーを止め、追加で保持していたウィジェットの参照を解放します。ゲームスレッドで `Unregister(Provider)` を呼ぶと表示中のプレビューが切り離され、弱参照の編集操作が無効になります。同じ ID を再登録しても新しいハンドルになり、古い表示は再接続されません。

## スラッシュコマンドと挿入先

[組み込みのカタログ](../../Source/MDHarbor/Private/Extensions/Commands/Catalog/MDHarborCatalog.h) は用途別にコマンドを管理します。外部モジュールでは `FMDHarborSlashCommand` を `RegisterCommand` に渡すか、一括登録の `Commands` に追加します。本体の非公開の列挙型やカタログを編集する必要はありません。

- `Command` と `Aliases` の各項目は `/` で始めます。同じメニュー行にまとまり、`Keywords` は検索だけに使われます。定型文は `Content` に直接指定します。動的な内容には `CreateContent`、`CreateForContext` のどちらか一つを指定して定型文を置き換えます。検索時には実行されません。選択時の `Context.Command` には常に正式なコマンド名が入ります。
- `Context.Surface` は `FName` です。標準の挿入先は `Document` です。`bAllowInline` で `Inline` を、`bAllowInCells` で `Inline` と `Cell` の両方を許可します。未知の挿入先には単純な内容を返してください。入れ子の表など未対応のブロックは拒否されます。`FenceLanguage` を指定した場合はフェンス記号を除いた本文だけを返します。
- `bool FMDHarborExtensions::ListCommands(FName Surface, const FString& Query, TArray<FMDHarborCommandInfo>& Out)` はファクトリを実行せず、有効な外部コマンドも含めて今のメニューと同じ検索結果を表示順に `Out` に格納します。未対応の挿入先では `false` を返します。
- 有効な外部コマンドをローカルの `FString Markdown` に展開するときは `FMDHarborExtensions::ExpandCommand(TEXT("/review"), TEXT("Cell"), Markdown)` の戻り値を確認します。

## 言語とショートカットを追加する

- [コード言語の定義](../../Source/MDHarbor/Public/Extensions/MDHarborCodeLanguage.h)には組み込み言語と同じ字句解析を使います。`RegisterLanguage` に標準の `TypeId`、翻訳可能な `DisplayName` と任意の別名を指定します。キーワード、型名、コメント記号、色や字下げを設定できます。言語の選択と構文の色分けはプレビューから独立しており、Markdown 上の表記は変わりません。無効にしても別名の予約は維持されます。
- [ショートカット](../../Source/MDHarbor/Public/Extensions/MDHarborShortcuts.h)は `FInputChord` と表示名で定義します。Ctrl または Ctrl+Shift と英字、数字、F1～F12 を組み合わせます。予約済みのキー、他の機能と重なるキー、拡張内で重複する ID は登録できません。`ListShortcuts()` で有効な一覧を取得し、`InvokeShortcut(Info, Context)` で実行します。編集前に `Context.Surface` と `Context.bReadOnly` を確認してください。キーを処理しない場合は `false` を返します。

## プレビューの組み込みとレンダラーの実装

独自の Slate エディタでも [公開プレビュー API](../../Source/MDHarbor/Public/Extensions/MDHarborCodePreview.h) を使えます。`FMDHarborCodePreview::Supports(LanguageId)` は対応する表示枠があるかを返し、無効なレンダラーや任意の Mermaid も含みます。読み取り専用なら `auto View = FMDHarborCodePreview::Create(TEXT("review-state"), TEXT("Pending"));` で作成し、`View.Widget` の有効性を確かめて配置します。未知の言語では空のハンドルが返ります。原文の変更は `View.OnSourceChanged.ExecuteIfBound(FText::FromString(Body));` で通知します。

レンダラーごとにファクトリを一つだけ指定します。結果が null なら原文を表示します。`CreatePreview` では例のように更新可能な属性を値でキャプチャします。対話操作が必要なら [ライブプレビューの API](../../Source/MDHarbor/Public/Extensions/MDHarborFencePreview.h) を使います。

1. `SMDHarborFencePreview` から派生し、`const FMDHarborFenceContext&` を受け取るファクトリを `CreateLivePreview` に設定します。一時的なコンテキストが破棄される前に、言語、初期の原文、`bDark`、必要なデリゲートをコピーします。
2. `SetSource` で原文をそのまま受け取り、重い描画はまとめて処理し、古い結果を破棄します。`SetSource` 内から書き戻してはいけません。ユーザーが明示的に例を挿入したときだけバインド済みの `OnInsertSample` を呼びます。診断位置へは 1 始まりの行番号を `OnGoToLine` に渡します。
3. `Inspect` は軽量な `FMDHarborPreviewStatus` を返します。直近の正常な描画を保持する間は `Requested` と `Rendered` を別々に記録します。`Request` では `Refresh` と `ToggleTheme` のうち対応する操作を実装します。状態の確認や操作の再現からインストーラーは起動できません。

## インポートとエクスポート

`RegisterTransfer` では対象の処理段階を選びます。同じ拡張内では登録順に実行します。一括登録の `Transform` は全段階で実行されます。 `Transform` は `DocumentTitle`、`SheetTitle`、処理段階を受け取ります。`Order` が小さい順、同じなら ID の辞書順で処理します。別モジュールからも `FMDHarborExtensions::ApplyTransfer(Context, Markdown, OutError)` で同じ処理を呼べます。作業用コピーだけを編集し、理由を設定して `false` を返すと変更をすべて破棄し、呼び出し側の原文を維持します。

- `ImportSheet` はプレビューと適用時の両方で呼ばれます。副作用を避け、同じ入力から同じ結果を返してください。
- 公開済みシートごとに `ExportSheet` を実行し、最後に `SheetTitle` を空にして `ExportBundle` を 1 回実行します。その後で添付ファイルを収集します。
- 通常の読み込み、索引作成、編集、保存ではこれらの処理を通りません。

## オプションの Mermaid モジュール

[Mermaid モジュール](../../Source/Mermaid/MDHarborMermaid/Private/MDHarborMermaidModule.cpp) は `MDHarbor.Mermaid` として予約済みの言語 `mermaid` と `mmd` を扱います。組み込みの `/mermaid` はレンダラーがなくても利用できます。[プレビューウィジェット](../../Source/Mermaid/MDHarborMermaid/Private/Preview/SMDHarborMermaidPreview.cpp) は連続した再描画をまとめ、可視範囲に応じてブラウザーを確保し、エラーから復帰します。

- デスクトップ向けの `EditorNoCommandlet` モジュールと別の `MDHarborMermaidTests` は `LoadingPhase` が `None` です。[ビルドルール](../../Source/Mermaid/MDHarborMermaid/MDHarborMermaid.Build.cs) では `Target.bCompileCEF3` が真のときだけ `WebBrowser` を追加します。それ以外ではレンダラーを持たない標準の `FDefaultModuleImpl` を使います。
- [本体の確認処理](../../Source/MDHarbor/Private/Extensions/Optional/MDHarborMermaidRuntime.cpp) がブラウザー設定、描画能力、モジュールの有無を確認します。共通のワーカーが `Resources/ThirdParty/mermaid/` 内のスクリプトとライセンスを指定済みのハッシュと照合します。ゲームスレッドで固定名のモジュールを `IModuleInterface` として読み込みます。`StartupModule` で追加したリスナーが検証済みデータを 1 回だけ受け取り、`RegisterRenderer` を呼びます。手動でロードしても検証は省略できません。Markdown から実行ファイルを指定したり、インストールを開始したりはできません。
- [個人設定](../../Source/MDHarbor/Private/UI/Preferences/SMDHarborPreferences.cpp) で有効化、導入、バッチ実行後の再確認ができます。`-NoMDHarborMermaid` は起動中のプロセスだけ無効にします。保存先は `[MDHarbor]` の `bEnableMermaid` です。読み込み済みのランタイムはモジュール終了まで検証済みのバイト列を保持します。

## 大きな文書とスレッドの分担

[シートローダー](../../Source/MDHarbor/Private/Storage/Loading/MDHarborSheetLoader.cpp) は変更されない要求データを基に、マニフェスト、Markdown、下書きのスナップショットを作ります。[キュー](../../Source/MDHarbor/Private/Storage/Loading/MDHarborReadQueue.h) は呼び出し元ごとに実行中の 1 件と待機中の最新 1 件を保持します。[読み取り処理](../../Source/MDHarbor/Private/Storage/Loading/MDHarborTextReader.cpp) は UTF-8 と BOM 付き UTF-16 を分割してデコードします。改行コードが混在しても元の文字位置と論理行を保存し、用意したブロック、正規化した行頭位置、見出しを再利用します。

Slate、UObject、ファクトリ、入出力のコールバックはゲームスレッドで扱います。通常のシート移動は非同期で、途中でファイルが変わると回数を制限して再試行します。スクリプトによる明示的な読み込み、競合確認、公開、トランザクションの確定、手動のプロジェクトレポートには同期処理が含まれることがあります。自動保存、削除、公開の前には前回保存した下書きと照合します。レンダラーの追加に形式の移行は不要です。
