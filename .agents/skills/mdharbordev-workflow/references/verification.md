# 検証の詳細

## 変更に対応する試験

UE 内の挙動は `MDHarborTests`、`MDHarborMermaidTests`、`MDHarborSampleTests` かエディタのアセット試験に追加する。PowerShell は起動、ZIP、通信、インストーラのように UE の外側から確認する箇所に使う。

1. 編集前のコミットを控える。日常は `-Changed -PlanOnly` で `impact.reasons`、`expected`、起動数、`impact.checks` を確認する。ステージ済み、未ステージ、未追跡、改名前後を含む。作業中にコミットした分は `-BaseRef` で加える。Git のない展開先や個別の再現では `-ChangedPaths` にルート相対の対象を渡す。
2. 呼び出し元や共有データへの波及を照合し、関連する試験を1回にまとめる。既存の試験を外して失敗を隠さない。未知のソースや共有設定は全自動試験と実プレイに広げる。文書・ツールのみで `NoUESelected` なら UE は未実行。計画と成功を区別し、`withoutFixture` と別途必要な確認を報告する。
3. `impact.checks` は手順の候補。変更に応じて同じ検査を一度だけ実行する。MCP は対応する `-Suite` にまとめ、P4 や公開用の全件試験で同じ条件を実行するなら先に重複して走らせない。Git の出力や計画の文字列をコマンドとして評価しない。
4. 追加するテストは最小の正常例、境界値、拒否後の不変条件を選び、診断に対象と期待値を入れる。時計を制御できる再試行は期限の直前と到達時を試す。OS 通知、データ保護、実レンダリングの確認は残す。失敗時も `finally` やスコープ終了時に自分のコピーと接続だけを解放する。

## UE 起動と結果の読み方

- UE を新規起動する検証では、同じプロジェクトの作業を保存して通常終了する。ビルド済みでソースに変更がなければ `-SkipBuild` を使う。差分を超えた短い確認は `-Suite Quick`、機能別には `-Tests`、公開前は日英の `-Suite Full` を選ぶ。
- 同じ UE の別チェックアウトを含め、UBT・BuildPlugin と新しいエディタの起動を重ねない。起動時にエンジンのツール待ちが発生する。ビルド中はソース、スキル、ログ分類など UE を起動しない確認を進める。起動後の試験時間とツール待ちを分けて報告する。
- 計測を繰り返す場合は `-Repeat 2` を付ける。ビルドは1回。各回の `runs` から `automation` と `play` の起動・試験・終了時間を分け、`automation.testTimes` を `ms` の降順で見る。タイムアウトを延ばす前に重複起動や固定待ちを確認する。操作が重い、CPU が高い、同じ試験内で遅延が続く場合は [CPU 計測](../../mdharbordev-profiling/SKILL.md) を使う。通常はトレースを無効のままにする。
- `Failed automation tests` は失敗、`Unfinished tests` は開始後の中断、`Missing required tests` は未開始。先頭エラーと試験名を確認して再現する。非同期読み込みの単体試験では `FMDHarborTestReads` や完了通知を使い、期限を維持する。通常の Slate 操作や本番の読み込みには待機処理を追加しない。
- 実際の PIE 前後の表示言語は `-Tests MDHarbor.Slate.EditorLanguage -RealPIE` の単独実行で確認する。描画モジュール導入済みなら `-Tests MDHarbor.Renderer.Mermaid.` で任意の3件を確認できる。どちらも通常の `Full` とは分けて結果を伝える。

## コマンド例

目的の行だけを選ぶ。計画と実行には同じ差分条件を使う。スクリプトはルートから実行する。

```powershell
$dev = "./.agents/skills/mdharbordev-workflow/scripts"
$plan = & "$dev/Test-Skyloom.ps1" -Changed -PlanOnly
$plan.impact | Select-Object reasons,checks,fallback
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

## MCP

MCP は起動中の対象を再利用する。未起動なら右モニターで `& "$dev/Start-Skyloom.ps1" -Mode Editor -SkipBuild -Mcp`。参照確認は `& "$dev/Test-SkyloomLinks.ps1"`。編集の一括検証は下記のいずれかを選ぶ。接続時のプロジェクトと各工程の PID を照合し、一時セッションを順番に解放する。言語指定で変わるのは試験用の文言。詳細と日本語起動時の既知の診断は `Docs/Verification-ja.md` を参照。

通常は一括検証の該当スイートを1回実行する。Full があれば各工程の単独実行を重ねない。背景での応答間隔を検証中だけ調整し、PID を工程ごとに再取得する。読み取り権限だけの参照検証や速度比較では `-StandardPacing` を指定できる。遅延を調べるときは[計測手順](../../mdharbordev-profiling/SKILL.md)を参照する。

```powershell
$dev = "./.agents/skills/mdharbordev-workflow/scripts"
& "$dev/Verification/Invoke-MDHarborLiveChecks.ps1" -Suite Quick -Language ja
& "$dev/Verification/Invoke-MDHarborLiveChecks.ps1" -Suite Full -Language Both
```
