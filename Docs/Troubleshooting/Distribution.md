# スキルと配布

[トラブル一覧](../Troubleshooting-ja.md) · [作業の保護と試験の準備](../Troubleshooting-ja.md#作業を保護する)

## AI スキルの更新通知が出ない、反映ボタンを押せない

- **見分け方**　**個人設定 → AIスキル → 状態を確認** で **対象ファイル** を開き、クライアント別のコピーと旧版・手元の編集・同梱物の違いを確認します。
- **原因**　起動通知は対話型エディタで有効設定のときに、更新可能な既知の旧版を検出した場合だけ出ます。未導入、最新版、独自変更だけでは通知されません。選択したスキルが使う共通スクリプトに手元の編集がある場合は、反映を開始する前に止まります。インストール先のファイルとフォルダの衝突も確認してください。
- **復旧**　[スキルの導入と更新](../../Plugins/MDHarbor/Docs/ja/Skills.md)に沿って `Plugins/MDHarbor` 内の原本と手元の差分を確認します。独自変更は保存して必要な部分を手動で統合します。ハッシュを通す目的で承認値を更新しないでください。
- **再発試験**　`MDHarbor.Workspace.Skills.Plan`、`MDHarbor.Workspace.Skills.Panel`、`MDHarbor.Workspace.Skills.ProjectInstaller`、`MDHarbor.Workspace.Skills.Protection` で新規、旧版、競合、同梱物の変更を分けます。実際の起動通知は一時コピーで別途確認します。

## Windows PowerShell 5.1 の文字コード検査が 0 件になる

- **見分け方**　同じ 1 ファイルを `-File` 起動時に直接指定した場合とパイプライン経由で比較します。日本語の表示だけが崩れた場合は、先に厳密な UTF-8 復号でファイル自体を確認します。
- **原因**　標準入力がリダイレクトされ空のとき、Windows PowerShell 5.1 で `process` が実行されない例がありました。対象件数が 0 の結果を検査成功と解釈できません。
- **復旧**　引数を明示した場合は `end` でも受け取れる検査スクリプトを使用します。画面の表示だけを根拠に一括で再エンコードしないでください。
- **再発試験**　次の両方で `Files` が 1、`Errors` が 0 になることを確認します。PowerShell 7 がある環境では `pwsh.exe` でも繰り返します。

```powershell
$scan = './.agents/skills/mdharbordev-mojibake-guard/scripts/Test-SourceEncoding.ps1'
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File $scan -Path AGENTS.md
'AGENTS.md' | & $scan
```

## 翻訳済みのガイドが ZIP 検査に通らない

- **見分け方**　配布検査が示す言語・ページ・例番号について、英語版と該当言語のコードフェンスの数、順番、言語指定、内容を比較します。
- **原因**　参照カードの例で、リンク先が同じでもラベルだけを翻訳した場合と、別言語で例を追加し忘れた場合に不一致になりました。共通の例は CRLF と LF の違い以外を区別します。
- **復旧**　8 言語のガイドでコード例を揃え、ラベルの意味や操作方法はフェンス外で各言語に合わせて説明します。UI の翻訳リソースとは別の検査です。
- **再発試験**　[配布手順](../Distribution-ja.md)でローカルのソース ZIP を作り、`Test-SourceArchive.ps1` で全言語の例と相対リンクを確認します。照合ルールは残します。

## 第三者ライセンスの連絡先が配布検査にかかる

- **見分け方**　検出した文字列を共有せず、対象ファイルと、同梱ライセンスの原文・謝辞に含まれるかをローカルで照合します。
- **原因**　OpenSSL と SSLeay の原文には著作者の公開連絡先があります。配布検査は所定の文書の確認済みの節だけを、改行正規化後の SHA-256 で識別します。
- **復旧**　[第三者表記](../../Plugins/MDHarbor/THIRD_PARTY_NOTICES.md)と対象 UE 版の `Engine/Source/ThirdParty/Licenses/OpenSSL_License.txt` を確認します。本文や謝辞を削らず、節外の意図しない情報を除きます。依存先の更新時は原文と配布内容を再確認してから照合値を見直します。
- **再発試験**　承認済み原文の LF 版と CRLF 版の両方が通り、節の欠落、改変、重複、節外や他ファイルへの連絡先の追加が拒否されることを一時 ZIP で確認します。実際の個人情報を試験に使わないでください。

## 初回の公開前検査でローカル専用ファイルや古い履歴が見つかる

- **見分け方**　`git status --short --branch`、`git diff --cached --name-status` と `git ls-tree -r --name-only HEAD` を別々に確認します。`.gitignore` に追加しても、追跡済みのファイルはコミットに残ります。
- **原因**　文書ライブラリ内のローカル試験用フォルダ、下書き、非公開メモ、旧ブランチの親コミットなどが候補に含まれると、ZIP の内容だけでは検出できません。
- **復旧**　元の作業ツリーと履歴は保持します。意図したスナップショットだけを確認し、追跡対象と実際の配布物を調べます。公開済みの履歴を置き換えないでください。
- **再発試験**　初回の履歴は `& "$dev/Development/Test-Workspace.ps1" -InitialRelease` で確認します。完全なチェックアウトで `& "$dev/Tests/Distribution/Test-ReleaseArchives.ps1" -TreeOnly` を実行し、配布物ができたら `-Directory` で3つの ZIP と各 SHA-256 を再検査します。
