# ソース管理

[トラブル一覧](../Troubleshooting-ja.md) · [作業の保護と試験の準備](../Troubleshooting-ja.md#作業を保護する)

## Git で古いはずの Markdown に更新マークが付かない

- **見分け方**　**関連情報 → リビジョン → 更新を確認** の結果が「確認できない」状態か、比較結果が同じかを区別します。「—」は最新と確定した印ではありません。例のパスは調べたいファイルに置き換えます。

```powershell
$sheet = 'MDHarborDocs/Skyloom/Sheets/Encounters.ja.md'
git status --short --branch
git ls-files --error-unmatch -- $sheet
git rev-parse --abbrev-ref --symbolic-full-name '@{upstream}'
```

- **原因**　比較先は最後に取得した追跡先です。共通の祖先以降に手元だけで変更した場合、受信する更新としては扱いません。未追跡、追跡先なし、部分クローン、対応する Git が見つからない場合は未確認のままです。Windows で 64 ビット版 Git を導入済みなら、32 ビット側からも `ProgramW6432Dir` の場所を参照できるかを確認します。
- **復旧**　ローカルの作業と下書きを保護します。必要な取得や同期は許可された Git クライアントで実施し、その後に再確認します。エディタの比較だけでリモートの最新状態を断定できません。複数シートや添付の同期は[ソース管理の手順](../../Plugins/MDHarbor/Docs/ja/SourceControl.md)に従います。
- **再発試験**　`MDHarbor.Storage.SourceControl.GitComparison` と `MDHarbor.Workspace.Updates.SingleFilePolicy` で、手元だけの変更、受信する変更、状態が不明な場合を分けます。実際の Git と画面操作の検証には [専用の一時リポジトリ](../Verification-ja.md)で `MDHarbor.Slate.ReviewWorkflow` を実行します。

## Perforce（P4）で最新かどうかを判定できない、更新中のままになる

- **見分け方**　**関連情報 → リビジョン** と対象タブのヒントを確認します。「—」は未確認です。P4 クライアントで同じワークスペースに作業対象のファイルがあり、手元の版とデポの版を取得できるか確かめます。
- **原因**　接続中でも1ファイルだけ照会に失敗することがあります。前回の照合結果はキャッシュに残ります。シートを開いたときの照会は15秒、手動照会は45秒で待機を終えます。明示的な取得でファイルを書き込んでいる間は、その保護が優先されます。
- **復旧**　手元の編集と下書きを保護し、取得が終わってから **更新を確認** を押します。操作中のファイルを上書きしたり、P4 の作業フォルダを変更したりせずに、現在のシートだけを照合します。
- **再発試験**　`MDHarbor.Storage.SourceControl.RevisionCache` と `MDHarbor.Workspace.Updates.SyncLifetime` を実行します。[隔離した P4 試験](../Verification-ja.md)で確認失敗後の表示、再確認、下書きの除外、単一シートの取得まで検証します。
