---
name: mdharbordev-perforce
description: MDHarbor 開発時の P4／Perforce 回帰試験。シートを開いたときの更新確認、単一ファイル取得、未保存編集の保護、照会失敗からの復旧、CRLF・LF、P4IGNORE を検証するときに使う。UE の通常テストと専用ローカルデポでの実機試験を切り分ける。
---

# Perforce の自動確認と取得を検証する

開発リポジトリのルートで [実行スクリプト](scripts/Test-MDHarborPerforce.ps1) を使う。サンプル ZIP や導入先のプロジェクトにはこのスキルを配布しない。P4 の操作はスクリプトが生成する専用デポ内に限る。

## 更新できない場合の切り分け

先に[Perforce の更新状態を判定できない場合](../../../Docs/Troubleshooting/SourceControl.md#perforcep4で最新かどうかを判定できない更新中のままになる)と[シートの更新手順](../../../Plugins/MDHarbor/Docs/ja/SourceControl.md#ソース管理でシートの更新を確認する)を確認する。

- 更新状況が不明なら、対象がクライアントの `View` に含まれ、同期済みかを確認する。`*`、`#`、`@`、`%`、`...` を含むパスは UE からの取得対象外。接続と作業フォルダを確認して現在のシートを再照会する。
- 更新ありでも取得できない場合は、編集中の内容、未保存の下書き、手元の変更、競合を確認する。保護が働いている状態で下書きを削除したり、強制取得したりしない。実装を調べるときは同じ改行で専用デポに再現する。

## 試験を選ぶ

```powershell
$p4test = './.agents/skills/mdharbordev-perforce/scripts/Test-MDHarborPerforce.ps1'
& $p4test -Suite Full -PlanOnly
```

`-PlanOnly` は対象名、改行、UE の起動回数を返す。エディタの起動中でも使える。合格件数には含めない。次の表から必要な実行を一つ選ぶ。

| 変更・目的 | 実行例 | 内容 |
| --- | --- | --- |
| 日常の変更、P4 未導入 | `& $p4test` | Quick。日本語の UE を1回起動し、除外名・範囲、移動予約、キャッシュ、取得範囲、同期処理の寿命、移動待ち、下書きの8件を確認 |
| 改行に依存する不具合の再現 | `& $p4test -Suite Depot -LineEnd win` | 読み手が CRLF の場合だけ検証。LF なら `unix` |
| Quick が済んだ後の実デポ試験 | `& $p4test -Suite Depot` | CRLF、LF の順に英語の UE を各1回起動 |
| 取得処理の変更、公開前 | `$result = & $p4test -Suite Full` | ビルド1回、Quick と両方の実デポ試験で UE 計3回 |

## 実行前に確認する

1. `MDHarborSample.uproject` がある Windows の開発元を使う。起動中の同じプロジェクトを強制終了しない。保存状態が不明なら計画確認までに留める。UE 5.9 の検出に失敗した場合は `-EngineRoot` を指定する。変更をビルド済みと確認できる場合に限り `-SkipBuild` を付ける。
2. Quick は `-NoP4` で走る。Depot と Full には Git for Windows、`Get-NetTCPConnection`、Program Files の `Perforce/p4.exe` と `Perforce/Server/p4d.exe` が必要。未導入なら Quick の結果と未実施の範囲を分けて伝える。
3. [専用デポの準備と検査](scripts/Invoke-MDHarborDepotFixture.ps1) は毎回 `.local/review-<ID>/` に検証用コピー、独立した履歴、書き手と読み手を作る。ループバックの待受 PID を照合し、自分で起動したサーバーだけを停止する。既存の接続先、認証情報、ワークスペース、サービス設定を変更しない。 サーバー停止と検査の完了後に作業コピーを解放する。通常は `ArtifactsRetained=False` と `FixtureId` を確認する。比較のために中身が必要なときだけ `-KeepArtifacts` を使う。管理済みコピーの扱いは[開発手順](../mdharbordev-workflow/SKILL.md#中間ファイルと記録)に従う。

## 結果を判定する

Full では `$result.Passed`、`$result.QuickTests` が8、`$result.DepotRuns.Count` が2であることを確認する。各回の結果は `$result.DepotRuns | Format-List` で比較する。

- [UE の実デポ試験](../../../Plugins/MDHarbor/Source/MDHarborTests/Private/Workspace/MDHarborPerforceOpenSheetTests.cpp) で開くだけならファイルを変更せず、空白1文字の手元の変更も守る。照会失敗時には「最新」を消し、再確認で復旧する。
- `SyncRequests` は初期同期と明示取得の計2回。`EnglishHave` は2、`JapaneseHave` と `ManifestHave` は1。下書きは除外され、公開シートは追跡できる。`RecoveryVerified`、`PrivateDraftIgnored`、`ServerStopped` がすべて真。復旧の完了記録が欠ける場合は、古いテスト DLL を使っていないか確認する。
- 失敗した改行と段階を記録し、該当回の `PerforceOpenSheet.log` と `PrivateP4/server.log` をローカルで照合する。専用 UE が10分以内に終了しない場合は出力された PID とコピーのパスを記録する。強制終了は行わない。[検証手順](../../../Docs/Verification-ja.md)で通常試験との関係も確認する。再試験は新しい専用デポで行う。報告には実施した改行、件数、保護・取得・停止の結果、未検証範囲を含める。ログや作業コピーを公開しない。
