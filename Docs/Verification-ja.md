# Skyloom Relay の検証手順

[English](Verification.md) · [はじめに](../README_ja.md) · [配布構成](Distribution-ja.md) · [トラブル一覧](Troubleshooting-ja.md)

UE 5.9のWin64 Development EditorとWindows PowerShell 5.1を使います。テスト件数はこのソースツリーを基準にしています。実行は展開先の `MDHarborSample.uproject` と同じフォルダから行います。

## 1. 配布物と起動マップ

ZIPの隣にある同名の `.sha256` の先頭64文字を、展開前に `Get-FileHash -Algorithm SHA256` の結果と比較します。ハッシュが一致しても配布元の身元までは証明できません。信頼できる入手元のファイルだけを実行してください。

- 展開先は空のローカルフォルダを使います。プラグインは `Plugins/MDHarbor` に1つだけ置きます。別のバージョンを上書き展開すると動作を切り分けにくくなります。
- マップは `Content/Skyloom/Maps/L_SkyloomRelay.umap` です。ゲームにはマップ1枚、BP 6個、WBP 1個、調整データ1個、メッシュ37個、マテリアル3個、効果音5個があります。
- 実行ポリシーでスクリプトがブロックされた場合は、入手元と内容を確認してください。組織のルールに従ってEditorターゲットを手動ビルドし、プロジェクトファイルから直接起動する方法もあります。

## 2. ビルドと実プレイの検証

[テストスクリプト](../.agents/skills/mdharbordev-workflow/scripts/Test-Skyloom.ps1) は、`-PlanOnly` で対象の試験名と UE の起動回数を表示します。この確認はエディタを開いたまま実行できます。

```powershell
$dev = './.agents/skills/mdharbordev-workflow/scripts'
$plan = & "$dev/Test-Skyloom.ps1" -Suite Quick -PlanOnly
# 開発元の Git で差分を確認する場合
# (& "$dev/Test-Skyloom.ps1" -Changed -PlanOnly).impact
$plan.expected.Count
```

Git の開発元では、`-Changed -PlanOnly` で `impact.reasons` と `expected` を確認します。`-Changed` がステージ済み、未ステージ、未追跡のファイルと改名前後のパスを調べ、関連する試験をまとめます。無視対象は含めません。直近のコミットも調べるなら `-Changed -BaseRef HEAD~1` を指定します。サンプル ZIP では `-Changed -ChangedPaths 'Plugins/MDHarbor/Source/MDHarbor/Private/Tables/MDHarborTableTsv.cpp'` のようにルート相対の名前を指定するか、下のスイートを使います。

`impact.checks` に出る MCP、P4、翻訳などは別途行う検査です。`requires the development checkout` と表示された検査はサンプル ZIP に含まれず、開発元で実行します。関連する呼び出し元も確認してください。専用環境の試験が必要な場合は対応する手順を追加します。文書やツールだけの変更などで `NoUESelected` が返った場合、UE は起動せず、`passed` は空になります。共有設定や分類できないソースでは、全自動試験と実プレイに範囲を広げます。

ルート試験の実装を変更した場合は、同じ起動で撮影を含む20段階まで進めます。公開シートの描画試験を変更した場合は、他の自動試験と一緒に専用の入力を用意し、画像を検証後に解放します。

実行時はこのプロジェクトでの作業を保存し、エディタを閉じます。既定では最初にビルドします。同じソースでビルド済みの場合は `-SkipBuild` を付けてください。

| 目的 | 選択 | 1回の UE 起動数 |
| --- | --- | ---: |
| 変更の確認 | `-Changed` で差分を検証。対象と起動数は `-PlanOnly` で確認 | 0～2 |
| 代表例の確認 | `-Suite Quick` でサンプル16件と保存、編集、参照、MCPなどの代表8件 | 1 |
| ゲーム単体 | `-Suite Gameplay` は描画を止めた10件。`-Suite UI` はHUDと翻訳、`-Suite Content` はアセットと文書 | 1 |
| 編集機能 | `-Suite Plugin` はプラグイン全件。`-Suite Automation -IncludePlugin` はサンプルの自動試験も含む | 1 |
| 操作の確認 | `-Suite Play` でコース上の入力だけを確認。必要なら `-Capture` を追加 | 1 |
| サンプル確認 | 既定の `-Suite Sample` はサンプルの自動試験と入力プレイ | 2 |
| 公開前 | `-Suite Full` は従来の `-IncludePlugin -Capture -CaptureSheets` と同じ範囲 | 2 |

名前を指定するときは `-Suite` を省き、完全な試験名か末尾にドットが付くグループ名を `-Tests` に渡します。ゲームロジック、TSV 変換、シート読み込みのうち描画不要と確認した試験だけなら描画を省きます。UI などを含めると描画を有効にしてまとめます。

`-Tests MDHarbor.Slate.PublishedSheets` と完全な名前で指定すると、公開文書を自動で複製し、52枚の画像を確認します。`MDHarbor.Slate.ReviewWorkflow` は専用の一時Gitリポジトリが必要なため、完全な名前での指定を受け付けません。後述のレビュー用スクリプトを使ってください。いずれの試験も、グループやスイートで選択すると、専用環境がない場合でもUEの件数に含まれます。実際の検証を省いた試験名は、結果の `withoutFixture` で確認できます。

```powershell
& "$dev/Test-Skyloom.ps1" -Suite Quick
& "$dev/Test-Skyloom.ps1" -SkipBuild -Tests MDHarbor.Storage.,MDHarborSample.Gameplay.Counter
& "$dev/Test-Skyloom.ps1" -Suite Full -SkipBuild
& "$dev/Test-Skyloom.ps1" -Suite Full -SkipBuild -Culture ja
```

非表示の UE を順番に起動します。入力を送る先は、ゲーム内のコントローラと検証用の Slate ウィンドウだけです。デスクトップのキーボードやマウスは操作しません。画像はゲーム画面と検証用ウィジェットに限定します。描画を伴う試験にはオフスクリーン描画に対応した GPU が必要です。

検証専用のプロセスには `-NoWrite` を指定し、`GameUserSettings.ini` の参照先を毎回 `Intermediate/MDHarborTests/<実行ID>/` に分けます。UE起動時に古い設定が自動削除される場合に備えた措置です。検証先のパスにジャンクションやシンボリックリンクがある場合は停止します。普段の起動設定は変わりません。

終了を確認してから今回の設定と公開シートの一時コピーを解放します。Full と PublishedSheets は描画と枚数を確認し、成功時は一時画像も削除します。比較用画像を残すときは `-Capture`（ゲーム）、`-CaptureSheets`（シート）を明示してください。使用中、未知のファイル、未完了の処理を見つけた場合はフォルダを保護します。

| 確認するもの | 合格の目安 |
| --- | --- |
| サンプル単体 | 16件。移動・被弾・復帰、見張りの予測と索敵、迎撃とランク、データと入力、BP、足場、HUD、翻訳、日英のペアと添付を検証 |
| `-IncludePlugin` | ソースから抽出したサンプルとプラグインの必須試験名を開始・完了ログと照合。重複、不足、UE のキュー件数との不一致を検出 |
| マップを使った実行 | ゲーム内のコントローラにキーを送り、移動、ジャンプ、ダッシュ、パルス、3基の点灯、ゲート通過、再挑戦、静止状態から D と右 Shift の同時押しで横にダッシュすることを確認。終了時に `Skyloom: PASS` が必要 |
| `-Capture` | `Saved/SkyloomProof/<実行ID>/` に7枚のPNG。プレイ中のHUD、クリア結果、コース全景、配達ロボを比較 |
| `-CaptureSheets` | 配布リストの3文書だけを一時フォルダに複製し、`Saved/MDHarborTests/<実行ID>/` に各シート先頭のPNGを52枚保存。元の下書きは読み込まない |

結果は終了コード、各テストの成否、完了通知で判定します。初回はシェーダーの準備に時間がかかることがあります。実際の操作感、音量、ゲームパッドでの操作は別途プレイして確認してください。

ログの `Failed automation tests` は失敗結果が返った試験、`Unfinished tests` は開始後に完了通知がなかった試験、`Missing required tests` は開始されなかった必須試験です。失敗した試験だけを再現するには、表示された試験名を `-Tests` に渡します。途中終了した場合は、最初のエラーと UE のログを先に確認してください。

### 何に時間がかかったか

ローカルの Automation ではワーカー探索の固定待ちを省きます。描画ありのオフスクリーン試験では、UE が目標フレームレートの安定を確認する時間を起動中だけ5秒から0.5秒に変更します。目標フレームレート、タイムアウト、通常のエディタ設定は変わりません。

`-CaptureSheets` では、画像や図を待つ間に別のシートを描画します。同時に開く画面と PNG の書き込みはそれぞれ最大3件です。Mermaid が利用できる場合は、画面内に収まる部分の描画も確認します。未導入の場合は原文を表示します。失敗した場合は `FailedPage` から始まる画像があれば、該当ページの読み込み状態を確認してください。

非表示のウィジェットで行う読み込み試験では、ワーカーの完了通知を受けてから通常の結果処理を呼びます。`MDHarbor.Workspace.Updates.IncompleteIndex` は Slate の時刻を指定して、0.3秒後と0.9秒後の各再試行の直前と期限到達時を確認します。ファイルの読み込みとタイムアウトには実時間を使い、`NativeWatcher` では OS からの変更通知も確認します。

`-Repeat 2` ではビルド確認を1回だけ行い、毎回新しいプロセスで再試験します。`buildAndPreflightMs` は事前確認とビルドの合計です。各回は起動から最初の試験通知まで、試験中、最後の通知から終了までを標準出力の受信時刻で分けます。実ゲームは `play` を参照します。`testTimes` には各試験の開始から完了までの経過時間が入り、UE 内の CPU 処理時間やゲーム内の秒数とは異なります。

```powershell
$run = & "$dev/Test-Skyloom.ps1" -Suite Quick -SkipBuild -Repeat 2
$run.runs | Select-Object iteration,totalMs
$run.runs[0].automation | Select-Object startupMs,executionMs,shutdownMs
$run.runs[0].automation.testTimes | Sort-Object ms -Descending | Select-Object -First 5
```

### プラグインの処理時間

開発元で編集や読み込み自体が遅い場合は、`mdharbordev-profiling` で操作を絞ります。既定は大きなシートの読み込みです。通常の検証ではトレースを収録しません。

```powershell
$measure = './.agents/skills/mdharbordev-profiling/scripts/Measure-MDHarborCpu.ps1'
& $measure -PlanOnly
$profile = & $measure -Tests MDHarbor.Storage.Loading.LargeSheet -Repeat 3
$profile.runs[0].timers | Select-Object -First 8
```

Unreal Insights の `MDHarbor::` 区間を、同じ入力とビルド条件で比較します。子処理を含む時間が `inclusiveMs`、子処理を除いた時間が `exclusiveMs` です。いずれも待ちを含む経過時間で、CPU 使用率とは異なります。通常は集計後にトレースを解放します。

### Git を使った仕様書レビュー

`MDHarbor.Slate.ReviewWorkflow` は別途、専用の一時 Git リポジトリと `-MDHarborWorkflow=<GUID>` がある場合に編集、保存、プレビュー内リンク、追跡先の更新検出を実行します。通常実行では起動条件を確認して終了するため、件数だけで Git プロバイダーの動作確認とはみなしません。

開発リポジトリでビルド後、`.\.agents\skills\mdharbordev-workflow\scripts\Verification\Test-MDHarborReviewWorkflow.ps1 -Culture ja` を実行します。英語では `-Culture en` を使います。起動用スクリプトと検証用履歴の素材は開発専用です。サンプル ZIP は通常の検証に使います。

同じコマンドに `-Showcase` を付けると、表の行追加、チェックリスト、`Ctrl + K` からプロパティと関数を挿入する操作、カードとインラインの切り替え、マウスを合わせたときの型と関数の表示、スラッシュメニュー、地図の取り込みとサイズ変更、Mermaid の段階的な描画、原文での編集、保存直後の閲覧、アセットから参照行への移動、シートを開いた際の Git 自動確認を追加で検証します。検証済みのローカル Mermaid が必要です。試験中にダウンロードは行いません。実行結果の `Output` が撮影先です。

動作だけを試すときは `-Showcase -VerifyOnly` を使います。日本語158枚、英語165枚を検証し、成功時にそのコピーを削除します。`-KeepArtifacts` や `-PrepareOnly` とは併用できません。

### レビューの作業フォルダを整理する

Git の実演と P4 の実デポ試験が `.local/review-<ID>` を作ります。通常の実演、準備だけの確認、P4 は正常終了時にコピーを削除します。`ArtifactsRetained` で残存を確認できます。通常の実演で射程 550 cm、強調表示、プレビュー先、Git の更新表示を確認した画像は日本語24枚、英語31枚です。

実演の失敗や `-Showcase` の記録は、管理情報がある場合に次回以降の準備時に7日経過を確認します。`-KeepArtifacts` で明示的に残したコピー、使用中、変更済み、リンクや下書きを含むコピー、管理情報がないものは自動削除しません。次のコマンドで候補を確認し、対象が適切なら `-Apply` を付けます。`-IncludeLegacy` は旧形式の候補を表示するだけです。

```powershell
& "$dev/Verification/Remove-MDHarborReviewArtifacts.ps1"
```

継続して参照する情報は、再現条件、言語、試験名、結果、失敗した操作、未確認の範囲をテキストで残します。画像、ログの全文、試験用デポは公開資料に含めません。

### Perforce の自動確認と単一シート取得

開発リポジトリの `mdharbordev-perforce` スキルから実行します。このスキルはサンプル ZIP には同梱しません。公開前は実行計画を確認してから Full を実行します。

```powershell
$p4test = './.agents/skills/mdharbordev-perforce/scripts/Test-MDHarborPerforce.ps1'
& $p4test -Suite Full -PlanOnly   # 対象と起動回数だけを確認
$result = & $p4test -Suite Full
$result.DepotRuns | Format-List
```

日常確認だけなら `& $p4test`、CRLF の実デポ試験だけなら `& $p4test -Suite Depot -LineEnd win` を実行します。Quick は日本語の UE を1回起動します。Depot は英語の検証用コピーで CRLF（`win`）と LF（`unix`）を個別に確認します。`-LineEnd` を省くと両方を実行します。Full は1回のビルドで Quick と Depot を順に実行します。通常の `Test-Skyloom.ps1 -Suite Full` には実デポ試験を含みません。

Windows で Depot を実行するには Git for Windows と `Get-NetTCPConnection`、Program Files の `Perforce/p4.exe` と `Perforce/Server/p4d.exe` が必要です。毎回 `.local/review-<ID>` にループバック専用のサーバー、デポ、2つのクライアントを作ります。専用サーバーの停止を確認してから、一時コピーを整理します。既存のアカウントやワークスペースは使いません。

`MDHarborPerforce.OpenSheet` は開いたシートの更新を検出し、取得前のファイルを維持します。書き込み可能にして空白を1文字加えたときは取得を止め、原状に戻して取得を実行すると英語シートだけが第2版になります。日本語シートと管理ファイルは第1版のままです。取得後の正常なキャッシュを残して1件の照会失敗を再現し、表示が不明に変わり、再確認で復旧するまでを検査します。`p4 ignores` で下書きが除外され、公開シートは追跡対象に残ることも確認します。`SyncRequests` は初期同期と単一シート取得を合わせて2回、`RecoveryVerified`、`PrivateDraftIgnored`、`ServerStopped` がすべて真になります。

### PIE と Mermaid の個別実行

ビルド済みのプロジェクトで、確認したい方だけを実行します。

```powershell
& "$dev/Test-Skyloom.ps1" -SkipBuild -Culture ja -Tests MDHarbor.Slate.EditorLanguage -RealPIE
& "$dev/Test-Skyloom.ps1" -SkipBuild -Tests MDHarbor.Renderer.Mermaid.
```

`-RealPIE` は上の試験名を1件だけ指定したときに使えます。通常の言語試験に続けて、実際にプレイを開始・停止し、エディタの表示言語が保たれることを確認します。英語は `-Culture en` で実行します。手動で行う場合は、専用の UnrealEditor プロセスでプロジェクトの絶対パスに次の引数を続けます。

```text
/Game/Skyloom/Maps/L_SkyloomRelay -Unattended -RenderOffscreen -AllowCommandletRendering -MDHarborTestGamePreview -MDHarborTestRealPIE -culture=ja -ExecCmds="Automation Now;RunTests ^MDHarbor.Slate.EditorLanguage$" -TestExit="Automation Test Queue Empty"
```

`MDHarbor language test` の `Playing in editor` と `Stopped PIE` が順に記録され、試験が成功したことを確認します。通常の `Full` は PIE を起動しません。

Mermaid の描画試験3件には、[導入・有効化済みの描画モジュール](../Plugins/MDHarbor/Docs/ja/Testing.md) が必要です。個別指定時に `-MDHarborTestMermaid` を加え、起動時にローカルのファイルを検証します。自動インストールは行いません。通常の `Full` ではこの3件を必須にしません。

### 角丸メニューの描画

`MDHarbor.Slate.PopupSurfaces` はテスト用ウィンドウの背景とメニュー表示後の四隅を画素単位で比較します。右クリック、Shift+F10、ドロップダウンを検証し、入力欄の選択状態、画面端での収まり、閉じた後の表示も確認します。`MDHarbor.Slate.DocumentMenus` は同じ編集操作が履歴や選択範囲を守るかを調べます。どちらも上記の `-IncludePlugin` で実行されます。手動で再実行する場合は `-RenderOffscreen -MDHarborTestRendering -AllowCommandletRendering` が必要です。

### 日本語起動時の17件

このUE 5.9環境では、日本語で起動した直後に `LogAutomationTest: Error: Condition failed` が17件出ます。プラグインを一切配置せず、プロジェクト記述でも無効にした比較用コピーを別ビルドし、同じ結果になることを確認しました。英語での起動時は0件です。

| UE Core の起動テスト | 件数 | ローカルのUEソースで確認した箇所 |
| --- | ---: | --- |
| `FUnifiedErrorTest_CreateErrorMessage` | 7 | `UnifiedErrorTests.cpp` 486–510行 |
| `FUnifiedErrorTest_CreateErrorMessageWithContext` | 4 | 同523–534行 |
| `FStructuredLogFormatTest` | 6 | `StructuredLogFormatTest.cpp` 183行と257行 |

日本語のメッセージや書式と、テスト側で固定している英語の期待値との差です。該当テストをUE内で再実行して失敗箇所を確認しました。英語で同じ範囲を実行すると15件すべて成功しています。

エンジン、ユーザーの言語設定、通常起動時のログは変更しません。検証スクリプトは日本語のフレーム0に限り、自己テスト名、メッセージ、件数が一致するものを警告として個別報告します。別のエラーや予期しない件数は失敗扱いです。原因調査では `-LogCmds="LogAutomationTest Log"` を追加すると、起動時の各条件の直前にテスト名が出ます。

## 3. エディタから仕様書とアセットを往復する

初回ビルド後、MCPで確認する場合だけ下記を使います。先に別のUEプロジェクトが同じポートを使っている場合は、そちらでの作業を保存して調整してください。

```powershell
.\.agents\skills\mdharbordev-workflow\scripts\Start-Skyloom.ps1 -Mode Editor -SkipBuild -Mcp -Culture ja
# Wait for the editor and MDHarbor to finish opening.
.\.agents\skills\mdharbordev-workflow\scripts\Test-SkyloomLinks.ps1 -Open ja
```

[参照テスト](../.agents/skills/mdharbordev-workflow/scripts/Test-SkyloomLinks.ps1) はローカルポート18590の所有プロセス、プロジェクトのパス、Unreal MCPのツールセット、ライブラリ名を確かめてから実行します。`-Open ja` を省くとシートを切り替えません。

バックグラウンドの UE では、参照検証中だけ短い間隔で要求を処理するように依頼します。この調整には Verification の `SetVerificationPacing` が必要です。読み取り権限だけで検査する場合は `-StandardPacing` を指定してください。調整が拒否されたときも、通常の速度で検査を続けます。

- 企画仕様書、実装ナレッジ、Workshop の日英52シートを検証します。UE参照476件、重複を除く142個の参照先、65個の所有元を確認し、3文書のリンク切れが0件であることを確かめます。各文書の保存版の書き出しをメモリ上で組み立て、シート順と添付9件の登録を照合します。
- BP本体、関数、イベントの入力ピン、調整データのプロパティ、WBPの入力ピン、ネイティブの戻り値の6例で、日本語と英語のシートへ逆引きします。
- 手作業では [BP グラフ](../MDHarborDocs/SkyloomEngineering/Sheets/Graphs.ja.md) のリンクから **BP_Beacon** を開き、[グラフ](Images/Beacon-ja.png)と同じ分岐を確認します。**WBP_RelayHUD** ではデザイナーの子ウィジェットを選択し、プレイ前後のハートやタイマーを見比べます。

追加の入力・表・画像・IME・一括編集テストは [プラグインの検証ガイド](../Plugins/MDHarbor/Docs/ja/Testing.md) にあります。MCPの編集検証は分離された一時セッションで行います。

### 開発リポジトリでの MCP 一括検証

起動済みのサンプルで、接続先の PID、プロジェクトの絶対パス、ツールセット、ライブラリを照合します。確認済みの PID があれば `-ExpectedProcessId` で固定できます。`-PlanOnly` は接続せず対象だけを返します。

```powershell
$dev = './.agents/skills/mdharbordev-workflow/scripts'
$live = & "$dev/Verification/Invoke-MDHarborLiveChecks.ps1" -Suite Full -Language Both
$live.stages | Select-Object name,elapsedMs,pacingRequests
$live.stages[0].result.timings | Sort-Object ms -Descending | Select-Object -First 5
```

`elapsedMs` は各工程の所要時間です。`connectMs` は初回接続、`totalMs` は接続を含む全体の時間です。`result.requests` は検証クライアントが直接送った検査の要求数、`pacingRequests` は応答速度を調整するための要求数です。`result.slowTaskWaits` は UE が処理前に明示的に拒否して再試行を待った回数です。別の取り込みスクリプトの通信は所要時間にだけ含みます。

`-Suite Quick -Language ja` は公開、IME、表、拒否処理、Mermaid 原文の5ケースです。`-Suite Full -Language Both` は日英の編集ケースを全件実行し、ライブラリ、構造、レビューを各1回確認します。言語指定はテストデータのみに適用します。`-Suite Tables` や `-Suite Structure` で絞り込めます。各一時セッションは順番に解放します。

一括検証では最初に Windows の標準コマンドで待受 PID を確認し、IP Helper API の取得結果と照合します。以降の工程でも毎回 PID を取得し直します。API を利用できない場合は標準コマンドに戻ります。エディタ操作と構造検査の合間も UE が応答できるよう、実行ごとに一時的な要求を出します。文書やセッションの ID とは独立しており、編集権限はありません。要求は終了時に解除し、更新が2秒途絶えた場合も失効します。UE の設定は変わりません。

比較するときは、同じエディタで同じ検査に `-StandardPacing` を付けた場合と付けない場合を測ります。指定すると、検証間の一時的な要求を省き、PID の再照合にも従来のコマンドを使います。検査内容と順番は共通です。

### AIスキルの更新通知

![導入済みのスキルに更新が1件あるときの、UE右下の通知](Images/Updates-ja.png)

1. [配布用スキル](../Plugins/MDHarbor/Docs/ja/Skills.md)を確認するには、検証用プロジェクトで **個人設定 → AIスキル → 状態を確認** を開きます。4つのスキルが1つずつ表示されることを確認します。
2. 初回導入前と最新版が入っているときは通知が出ません。サンプルには最新版が含まれます。旧版を確認するときは、認識対象の旧版を導入済みの検証用コピーでプラグインだけを更新し、エディタを通常起動します。
3. 右下の **AI スキルを確認** を開き、対象とファイルの差分を確認します。通知を開いてもファイルは書き換わりません。反映前に起動時の通知をオフにして再起動し、通知が出ず手動確認はできることを調べます。独自に編集したファイルは自動更新の対象外です。

## 4. 素材の作り方を確認する

通常の起動には同梱済みのアセットを使います。生成の検証は **別の空の作業コピー** で行います。既存の素材を消す必要はありません。

- [生成コマンドレット](../Source/MDHarborSampleEditor/Private/Authoring/SkyloomAuthorCommandlet.cpp) は、プロジェクト名と明示フラグを確認し、`Content/Skyloom` が既にあると停止します。ソース、設定、プラグイン、プロジェクトファイルだけの別コピーをビルドし、UEのコマンドレットに `-run=SkyloomAuthor -CreateSkyloom -AllowCommandletRendering -RenderOffscreen -culture=en` を渡します。
- [翻訳コマンドレット](../Source/MDHarborSampleEditor/Private/Authoring/SkyloomLocaleCommandlet.cpp) は [英語の原文](../Source/MDHarborSample/Private/UI/RelayCaptions.cpp) と [翻訳](../Config/DefaultEditor.ini) から23項目を8言語分作ります。`-run=SkyloomLocale -CompileSkyloom -culture=en` は `Content/Localization/SkyloomRelay` の翻訳リソースを更新します。
- UEアセットには保存ごとに変わり得る内部IDがあります。生成結果はアセット数、参照、グラフ、プレイ結果で検証します。ZIPの転送確認には同梱のSHA-256を使います。
- [プロジェクト一覧の写真](../MDHarborSample.png) はゲーム内で撮影したものです。Editor実行ファイルにプロジェクトと `-game -windowed -ResX=512 -ResY=512 -ForceRes -RenderOffscreen -Unattended -SkyloomProof -SkyloomCapture -benchmark -fps=60 -benchmarkseconds=68` を渡すと、正方形のビューポートで最後の `Courier.png` が近景になります。プレイ時と通常のエディタのカメラは変わりません。
