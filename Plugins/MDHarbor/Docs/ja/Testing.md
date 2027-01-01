# MDHarbor の検証

[操作ガイド](Guide.md) · [Unreal MCP](UnrealMcp.md) · [ソース管理](SourceControl.md) · [言語一覧](../../README.md)

> 開発用スクリプトは MDHarbor リポジトリのルートにあります。スクリプトの例はリポジトリを取得し、`Plugins/MDHarbor` から実行してください。 [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

## エディタの自動テストを実行する

UE 5.9 の **Development Editor** ターゲットでプロジェクトをビルドします。[MDHarborTests](../../Source/MDHarborTests/Private) は `PostEngineInit` で登録されます。Session Frontend を使用するか、エディタのコンソールで次を実行します。

```text
Automation RunTests MDHarbor.
```

別プロセスで無人実行する場合は、プラグインを `Plugins/MDHarbor/` に入れます。`UE_ROOT` に `Engine` を含む UE のインストール先を設定します。対象のプロジェクトで作業を保存し、対話中のエディタを終了します。以下は同じ PowerShell セッションで実行してください。

```powershell
$projects = @(Get-ChildItem -LiteralPath '../..' -Filter '*.uproject' -File)
if ($projects.Count -ne 1) { throw 'Expected one Unreal project in the project root.' }
$editor = Join-Path $env:UE_ROOT 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$common = @($projects[0].FullName, '-NoSplash', '-Unattended', '-NoSound', '-NoP4',
    '-NoLiveCoding', '-stdout', '-FullStdOutLogOutput', '-TestExit=Automation Test Queue Empty',
    '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False')
& $editor @common -NullRHI -culture=en '-ExecCmds=Automation RunTests MDHarbor.'
```

対象が 1 件以上見つかり、全件成功したことを確認します。`-culture=ja` でも繰り返します。UE 起動時のテストは別に出力されます。日本語環境の起動テストが失敗したら、原因を判断する前に検証用プロジェクトでプラグインを無効にした結果と比べます。

| フィルター | 確認内容 |
| --- | --- |
| `MDHarbor.Storage.Loading.` | ファイルの一括置換、キャンセル、下書きの版、読み込みの一貫性と位置の正規化 |
| `MDHarbor.Storage.SourceControl.` | JSON の整形、リビジョンのキャッシュ、無視ファイル名と Subversion（SVN）・Mercurial（Hg）の除外設定を C++ で検証 |
| `MDHarbor.Workspace.Loading.` | キーボード操作、最後の選択、選択の復元、下書き比較と終了 |
| `MDHarbor.Workspace.Updates.` | ファイルの変更通知、再読み込みと競合、単一ファイルの同期 |
| `MDHarbor.Workspace.Inspector.` | 負荷の高い調査は対象の項目を開いたときだけ実行する |
| `MDHarbor.Markdown.WebLinks` / `MDHarbor.Slate.WebCards` | URL を検証し、通常の Markdown で読める形式を保ちながらカードとインラインリンクを切り替える |
| `MDHarbor.Slate.IndependentPreviews` | 2 つのクイックプレビューでシートを別々に切り替え、下書きを変更せず公開済みシートを再読み込みする |
| `MDHarbor.Workspace.Preferences.Appearance` | 配色のコントラスト、色の入力、テーマの適用を確認する |
| `MDHarbor.Slate.Shortcuts.` | キーの競合、IME 変換中の入力保護、拡張の変更に合わせたヘルプの更新を確認する |
| `MDHarbor.Document.StyledTyping` / `MDHarbor.Document.TypingBoundaries` | 装飾付きの入力と、書式変更や画像サイズの変更を分けて取り消せるか確認する |
| `MDHarbor.Slate.TextLayout` | 文字装飾・リンク・見出しを開き直し、行間と余白が残り、書式をクリアしても内容が失われないことを確認する |
| `MDHarbor.Markdown.ListBranchMoves` / `MDHarbor.Slate.ListItem` | リスト項目のボタンと、子項目を親ごと移動・複製する操作を確認する |
| `MDHarbor.Slate.BlockMove` | 挿入線を表示した位置だけに移動でき、重ならない同じ個数の範囲を入れ替えられることを確認する |
| `MDHarbor.Slate.ImagePlacement` / `MDHarbor.Slate.ImageSettings` | 画像のサイズ変更をプレビューして中止する。パス・説明・幅・配置の一括反映を 1 回で取り消せることを確認する |
| `MDHarbor.Slate.ImageCache` / `MDHarbor.Slate.ImageLimits` | 画像の上限、非同期読み込み、ファイル更新後のキャッシュの扱いを確認する |
| `MDHarbor.Assets.ContentBrowserPanels` / `MDHarbor.Assets.CurrentSheetGuard` / `MDHarbor.Assets.ReferenceLabel` | アセットの操作メニュー、別シートへの誤反映の防止、リンク表示名の編集を確認する |
| `MDHarbor.Tables.` | 画面を開かずに、行・列の変更、重なる範囲の入れ替えと復元、空欄や引用符で囲んだ改行を含むタブ区切りデータの読み書きを確認する |
| `MDHarbor.Slate.Table` | セル範囲の入れ替え、内容の追加、行・列のサイズ変更、結合とフィルを確認する |
| `MDHarbor.Slate.TableSortHistory` | 並べ替えのキーを編集中に表示順でコピーし、取り消し・やり直し後の行順と選択範囲を確認する |
| `MDHarbor.Slate.ShellDrop` | Windows Shell のデータオブジェクト（`CF_HDROP`）から検証用 PNG を取得してセルに挿入する。テスト専用の文書を使い、マウスやクリップボード、エクスプローラーの画面は操作しない。 |
| `MDHarbor.Extensions.` | 機能ごとの登録・解除、重複検出、取り込みや書き出しが失敗した場合の復元を確認する |
| `MDHarbor.References.Parameter` | Blueprint と C++ の公開された入力・出力・戻り値を検索し、リンクを保持する |
| `MDHarbor.Workspace.Skills.` | プロジェクト内のファイルを確認し、反映先を選ぶまで書き込みを防ぐ |
| `MDHarbor.Markdown.Mermaid` / `MDHarbor.Slate.Mermaid` | 不正な導入状態、原文の編集、ブラウザーなしの原文表示 |
| `MDHarbor.Renderer.Mermaid.` | 描画処理との通信、プレビュー状態、画面外のブラウザー解放 |

## オプションのエディタ検証を実行する

上の `$editor` と `$common` を使って、以下を 1 件ずつ実行します。指定したテストが実際に実行され、成功したことを確認してください。起動引数の追加を促す案内が出た場合、その検証はスキップされています。


```powershell
& $editor @common -NullRHI -NoCEF -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Workspace.Skills.'
```

**Windows での日本語入力**は、Microsoft IME で決まった短文を変換し、表のセルと同じ入力処理で確定前後の文字列を検証します。日本語 IME がない場合や、最初の候補がどの例でも一致しない場合は失敗します。キーボードや候補ウィンドウは操作しません。

```powershell
& $editor @common -NullRHI -NoCEF -MDHarborTestJapaneseIme -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Slate.TextComposition'
```

**オフスクリーン描画の検証**には、描画可能な環境を用意して `-NullRHI` を外します。[ウィンドウのテスト](../../Source/MDHarborTests/Private/Workspace/MDHarborRenderTests.cpp)には `-RenderOffscreen` と `-MDHarborTestRendering` の両方が必要です。サンプルシートと個人設定を描画し、クイックプレビューを 2 つ開いたままテーマを切り替えて、下書きが保持されることを確認します。

[アイコンのテスト](../../Source/MDHarborTests/Private/Workspace/MDHarborGlyphRenderTests.cpp)は各アイコンの画素を調べます。＋の縦横両方が表示され、メニューとドラッグ用の点が分かれて見えることも確認します。

[アイコン一覧の検証](../../Source/MDHarborTests/Private/Workspace/MDHarborIconGalleryTests.cpp)では、ライト・ダーク両方の背景で太字、本、サイドバーの細部を 75%、100%、125%、150%、200% の倍率で確認します。[編集画面の検証](../../Source/MDHarborTests/Private/Workspace/MDHarborEditingGalleryTests.cpp)では文字書式・リスト・画像・移動のメニューを開き、狭い画面での配置も確認します。[本文メニューの検証](../../Source/MDHarborTests/Private/Editing/MDHarborMenuTests.cpp)では `Shift+F10` でメニューを開き、選択変更時の保護、リンクの貼り付け、見たまま編集と原文をまたぐ取り消しとやり直しを確認します。[ポップアップの描画テスト](../../Source/MDHarborTests/Private/Editing/MDHarborMenuSurfaceTests.cpp)は四隅を背後の画素と比較し、右クリックと `Shift+F10` の表示位置、入力欄のフォーカス保持を検証します。下記の 3 つのフィルターを併用します。

```powershell
& $editor @common -RenderOffscreen -AllowCommandletRendering -MDHarborTestRendering -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Slate.Offscreen+MDHarbor.Slate.DocumentMenus+MDHarbor.Slate.PopupSurfaces'
```

既定では画像を保存しません。見た目も確認するには、描画コマンドの `-culture=en` の前に `-MDHarborCaptureFixtures` を追加します。出力の `MDH fixture set <id>`、`MDH edit gallery <id>`、`MDH icon gallery <id>`、`MDH menu gallery <id>`、`MDH popup gallery <id>` を確認し、ユーザーの一時フォルダにある `MDHarborFixtures/<id>/` を開きます。PNG に含まれるのは検証用ウィンドウだけです。ローカルで確認したら、その回のフォルダを削除してください。

## 任意の Mermaid モジュールを確認する

個人設定で [Mermaid を有効にして導入](Guide.md) します。`mermaid` ブロックを開き、プレビューを待ちます。有効化後に別モジュールの [MDHarborMermaidTests](../../Source/Mermaid/MDHarborMermaidTests) が登録されます。無人実行には上の変数と実際の描画環境を使います。テスト引数は検証と有効化だけを要求します。

```powershell
./Install-Mermaid.bat -Check -NoPause
if ($LASTEXITCODE -ne 0) { throw 'Verify Mermaid before running the renderer tests.' }
& $editor @common -RenderOffscreen -AllowCommandletRendering -MDHarborTestMermaid -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Renderer.Mermaid.'
```

対象が 0 件なら描画モジュールの有効化を確認してください。`-NullRHI`、`-NoCEF`、`-NoMDHarborMermaid` では有効化しません。次の確認は検証用のコピーで行います。

| 開始時の条件 | 操作 | 期待結果 |
| --- | --- | --- |
| 未導入 | `mermaid` と `mmd` のブロックを開く | 読める原文と設定リンクが出る。自動導入しない |
| ローカルキャッシュあり | キャッシュから導入し、確認中にシートを開き直す | 両方のプレビューで導入処理を共有し、本文と取り消し履歴を保つ |
| 元のアーカイブあり | ファイル選択を一度取り消し、正しい `.tgz` を選択 | 取り消しだけでは変化せず、照合後に描画する |
| キャッシュなし | ダウンロードを辞退 | 取得せず、原文を編集できる |
| バッチで導入済み | 個人設定で再確認 | UE を再起動せずプレビューが始まる |
| ファイルが 1 つ欠落 | 導入を再実行 | 欠けたファイルだけ復旧 |
| 内容の不一致またはパスの競合 | 個人設定を確認 | 対象項目を表示し、元の内容を保持 |
| 拡張機能オフ | 編集、保存、書き出し | 両方の言語名が通常の Markdown コードブロックとして残る |

## Unreal MCP でエディタ操作を再現する

目的のエディタを起動し、[ループバック接続の手順](UnrealMcp.md) に従います。プロンプトにエディタのプロセス ID を入力します。リポジトリ全体を取得した環境で、`Plugins/MDHarbor` に戻って実行します。日英の編集を順番に検証し、ライブラリ、構造、レビューは各1回実行します。セッション間のバックグラウンド制限を維持するには `-StandardPacing` を追加します。

```powershell
$editorId = [int](Read-Host 'Unreal Editor PID')
if ($editorId -le 0) { throw 'A positive PID is required.' }
$live = '../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLiveChecks.ps1'
$run = & $live -ExpectedProcessId $editorId -Suite Full -Language Both
$run | Select-Object passed, connectMs, totalMs
$run.stages | Select-Object name, elapsedMs
($run.stages | Where-Object name -eq 'Workflow').result | Select-Object passed, released
```

[レビュー手順](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Workflows/Invoke-MDHarborReviewWorkflow.ps1) は [日本語の仕様書](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Fixtures/受け渡し台.md) と [確認記録](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Fixtures/確認記録.md) を一時ライブラリに取り込みます。承認済みの編集、古い承認の拒否、参照、タスク、図を確認します。どちらの環境でも書き出した Markdown のリンク記法・表示名・表構造を検証します。PowerShell 7 で `ConvertFrom-Markdown` が使える場合は、描画結果も確認します。`passed` と `released` がともに true であることを確認します。プロジェクト本来の仕様書は変更しません。

操作テストはエディタの実際の処理を呼び、キーボード・マウス・クリップボードへ入力せずに変換中の入力やファイルのドロップを模擬します。CEF の実描画を試す場合はプライマリ画面にフォーカスを奪わないウィンドウを表示します。

```powershell
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1 -ExpectedProcessId $editorId -Language en -Visible -RequireMermaid
```

`mermaid.rendering` が `passed` になることを確認します。`-RequireMermaid` がない場合、描画環境のない状態で検証済みの原文表示も成功として扱います。
