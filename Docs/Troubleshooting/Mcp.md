# MCP 接続と書き出し

[トラブル一覧](../Troubleshooting-ja.md) · [作業の保護と試験の準備](../Troubleshooting-ja.md#作業を保護する)

## 接続できない、別のプロジェクトの可能性がある

- **見分け方**　ポート 18590 の待受 PID と Unreal Editor の起動引数にある `.uproject` の絶対パスを照合します。接続後に `list_toolsets` と `DescribeLibrary` を確認し、`MDHarborSample` と `project` の組が一致したときだけ対象の文書を読みます。
- **原因**　同名の別チェックアウト、複数の待受、エディタ起動途中、ツールセット未登録、検証用セッションとの混同があります。
- **復旧**　照合に失敗したら操作を止めます。他のプロジェクトのプロセスを終了せず、対象の起動状態を確認します。Windows では次のコマンドで待受とプロジェクトを照合できます。

```powershell
Import-Module './Plugins/MDHarbor/.agents/skills/mdharbor-mcp/scripts/MDHarbor.Mcp.psm1'
$client = Connect-MDHarborProject -ProjectFile './MDHarborSample.uproject'
$client.ProjectName
$client.Toolsets.Keys
```

- **再発試験**　`& "$dev/Tests/Workflows/Test-McpDispatch.ps1"` で別 PID、末尾が似たパス、別スコープの拒否をオフラインで確認します。対象起動後は `& "$dev/Test-SkyloomLinks.ps1"` を `-Open` なしで実行します。

## 取り込みや編集がタイムアウトした、反映済みか分からない

- **見分け方**　実行前に UE が明示的に拒否した応答と、応答の欠落や通信エラーを分けます。`GetDocument` と `ReadSheet` で対象 ID、公開版、編集中と下書きの状態を見ます。
- **原因**　応答が失われても編集が反映済みの場合があります。期限切れの検証トークンや古いリビジョンは、そのまま再利用できません。
- **復旧**　結果が不明な書き込みを再送しません。現在の内容を読み直し、必要なら新しいプレビューと差分を作ります。検証セッションの失敗を `project` で代替せず、自分で作成した一時セッションだけを終了します。
- **再発試験**　`Test-McpDispatch.ps1` で明示的な実行前拒否だけが再試行され、不明な失敗では呼び出し回数が 1 回に留まることを確認します。

## 長文の書き出しで一部が欠ける、再確認で内容が変わる

- **見分け方**　`length`、`nextOffset`、ファイル名、添付一覧を照合します。長さは UTF-16 のコード単位です。絵文字を含む文字列ではバイト数や見た目の文字数と一致しません。
- **原因**　取得中に別の公開版が保存された場合、文字数が変わらない変更もあります。公開版の書き出しには編集中の本文や下書きが含まれません。
- **復旧**　不完全な取得結果を書き込まず、正しい文書 ID を確認して `Get-MDHarborExport` で先頭から読み直します。添付の実体も必要ならエディタで保存版を書き出します。
- **再発試験**　`Test-McpDispatch.ps1` で同じ長さの置換、添付変更、進まないオフセット、末尾欠落、絵文字をまたぐ分割を検査します。
