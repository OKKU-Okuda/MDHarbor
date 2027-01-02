# 検証の詳細

以下は作業段階。スクリプトの `-Suite` 名とは区別する。ユーザーが求めた検査と変更に必要な検査は、段階を問わず実施する。

| 段階 | 条件と実行内容 |
| --- | --- |
| Development | 日常の変更。下記の計画と利用元を確認し、同じ引数から `-PlanOnly` を外して実行する。専用検査を忘れない。 |
| Integration | 機能横断、共有処理、影響不明。変更を合わせた計画で依存先を検証する。未知・共通基盤は全自動試験と実プレイへ広げ、影響する実環境の試験も加える。 |
| Release | 公開・配布の判定。同じ候補で日英 `-Suite Full`、専用 Git・P4、必要な MCP・実描画・実 PIE・配布検証を [配布レビュー](../../mdharbordev-release-review/SKILL.md) に沿って行う。 |

[検証手順](../../../../Docs/Verification-ja.md) で環境とコマンドの前提を照合する。日本語起動では [既知の診断](../../../../Docs/Verification-ja.md#日本語起動時の17件) と新しいエラーを分ける。

## 変更に対応する試験

UE 内の挙動は `MDHarborTests`、`MDHarborMermaidTests`、`MDHarborSampleTests` かエディタのアセット試験に追加する。PowerShell は起動、ZIP、通信、インストーラのように UE の外側から確認する箇所に使う。

1. 編集前のコミットを控える。日常は `-Changed -PlanOnly` で `impact.reasons`、`expected`、起動数、`withoutFixture`、`impact.checks` を確認する。ステージ済み、未ステージ、未追跡、改名前後を含む。作業中にコミットした分は `-BaseRef` で加える。Git のない展開先や個別の再現では `-ChangedPaths` にルート相対の対象を渡す。
2. 呼び出し元や共有データへの波及を照合し、関連する試験を1回にまとめる。既存の試験を外して失敗を隠さない。未知のソースや共有設定は全自動試験と実プレイに広げる。文書・ツールのみで `NoUESelected` なら UE は未実行。計画と成功を区別し、`withoutFixture` と別途必要な確認を報告する。
3. `impact.checks` は手順の候補。変更に応じて同じ検査を一度だけ実行する。MCP は対応する `-Suite` にまとめ、P4 や公開用の全件試験で同じ条件を実行するなら先に重複して走らせない。P4 取得・更新確認・除外設定の変更は [専用試験の選択](../../mdharbordev-perforce/SKILL.md#試験を選ぶ) と照合する。通常の Full には実デポ試験を含まない。Git の出力や計画の文字列をコマンドとして評価しない。
4. [試験コードの規約](../../../../Docs/CodingStandards.md#試験コード) を適用する。時計を制御できる再試行は期限の直前と到達時を試す。OS 通知とデータ保護の確認を残す。個別の計画を比較するときは `-ChangedPaths` に 1 パスずつ渡し、結合した実行と区別する。

## UE 起動と結果の読み方

- [エディタの照合と保護](editor.md) に従い、同じプロジェクトの作業を保護する。ビルド済みでソースに変更がなければ `-SkipBuild` を使う。差分を超えた短い確認は `-Suite Quick`、機能別には `-Tests`、公開前は日英の `-Suite Full` を選ぶ。
- 同じ UE の別チェックアウトを含め、UBT・BuildPlugin と新しいエディタの起動を重ねない。起動時にエンジンのツール待ちが発生する。ビルド中はソース、スキル、ログ分類など UE を起動しない確認を進める。起動後の試験時間とツール待ちを分けて報告する。
- 計測を繰り返す場合は `-Repeat 2` を付ける。ビルドは1回。各回の `runs` から `automation` と `play` の起動・試験・終了時間を分け、`automation.testTimes` を `ms` の降順で見る。タイムアウトを延ばす前に重複起動や固定待ちを確認する。操作が重い、CPU が高い、同じ試験内で遅延が続く場合は [CPU 計測](../../mdharbordev-profiling/SKILL.md) を使う。通常はトレースを無効のままにする。
- `Failed automation tests` は失敗、`Unfinished tests` は開始後の中断、`Missing required tests` は未開始。先頭エラーと試験名を確認して再現する。非同期読み込みの単体試験では `FMDHarborTestReads` や完了通知を使い、期限を維持する。通常の Slate 操作や本番の読み込みには待機処理を追加しない。
- 実際の PIE 前後の表示言語は `-Tests MDHarbor.Slate.EditorLanguage -RealPIE` の単独実行で確認する。描画モジュール導入済みなら `-Tests MDHarbor.Renderer.Mermaid.` で任意の3件を確認できる。どちらも通常の `Full` とは分けて結果を伝える。

## コマンド例

目的の行だけを選ぶ。計画と実行には同じ差分条件を使う。スクリプトはルートから実行する。

```powershell
$dev = "./.agents/skills/mdharbordev-workflow/scripts"
$plan = & "$dev/Test-Skyloom.ps1" -Changed -PlanOnly
$plan | Select-Object processes,play,withoutFixture,expected
$plan.impact | Select-Object reasons,checks,fallback,archives
& "$dev/Test-Skyloom.ps1" -Changed
# 直近のコミットが1件かつ親がある場合の例
& "$dev/Test-Skyloom.ps1" -Changed -BaseRef HEAD~1 -PlanOnly
& "$dev/Test-Skyloom.ps1" -SkipBuild -Tests MDHarbor.Storage.,MDHarborSample.Gameplay.Counter
& "$dev/Test-Skyloom.ps1" -Suite Full
& "$dev/Test-Skyloom.ps1" -Suite Full -SkipBuild -Culture ja
& "$dev/Tests/Workflows/Test-SkyloomRunner.ps1"
& "$dev/Tests/Workflows/Test-SkyloomImpact.ps1"
& "$dev/Tests/Workflows/Test-SkyloomCleanup.ps1"
& "$dev/Tests/Workflows/Test-ReviewCleanup.ps1"
& "$dev/Tests/Installation/Test-Installers.ps1"
& "$dev/Tests/SourceControl/Test-SourceControl.ps1"
& "$dev/Tests/Workflows/Test-McpDispatch.ps1"
& "$dev/Tests/Workflows/Test-McpPacing.ps1"
& "$dev/Localization/Compile-Localization.ps1" -Check
```
