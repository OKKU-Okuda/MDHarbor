---
name: mdharbordev-github
description: MDHarbor の GitHub 反映、PR、Actions、保護ルール、公開済み Release の照合に使う。画面の見え方は mdharbordev-github-visual-qa、初見評価は mdharbordev-first-visit を使う。
---

# GitHub で変更を確認する

対象は [OKKU-Okuda/MDHarbor](https://github.com/OKKU-Okuda/MDHarbor)。公開操作は依頼された範囲だけ実施する。公開情報の検査には GitHub 連携か以下のスクリプトを使う。`-Online` は公開 API の読み取り専用で、資格情報は不要。未公開の SHA、ローカルのファイルやログを送らない。

## 変更と PR

1. ルートで `$ghScripts = './.agents/skills/mdharbordev-github/scripts'` とし、`& "$ghScripts/Test-GitHubRepository.ps1"` で送受信先を確認する。`git fetch --no-tags origin main` の後、`-Online` 付きで再検査し、`trackingMatchesPublicMain`、公開 main の SHA と適用ルールを確認する。作業ブランチの HEAD は別に評価する。API の取得失敗や権限不足は未確認とする。
2. 最新の `origin/main` から作業ブランチを作る。差分と公開用の作者・コミッター名、noreply メールを確認する。[差分検証](../mdharbordev-workflow/SKILL.md#検証を選ぶ) と独立レビューを終え、指定の作業ブランチだけを送って main 宛ての PR を作る。main への直接 push や保護の迂回はしない。
3. PR の最新の公開 HEAD を `$sha` に入れて `& "$ghScripts/Test-GitHubChecks.ps1" -Commit $sha -Online` を実行する。`state` が `passed` であること、PR の必須チェック、CodeQL、レビュー、競合の有無を確認する。ワークフローの表示名と保護ルールに登録されたジョブ名・提供元を区別する。検査の変更時は `Test-GitHubWorkflow.ps1` でオフラインの回帰試験も行う。
4. マージ時に対象ブランチと確認済みの HEAD を再照合し、更新されていたら再検証する。マージ後は公開 main の SHA、ツリー、Actions を確認し、ローカルの main は早送りで同期する。今回作った作業ブランチはマージ結果と先端を照合してから整理する。

## 公開済みの配布物

[配布レビュー](../mdharbordev-release-review/SKILL.md) を参照する。`$checkout` は対象タグをチェックアウトした信頼できる作業ツリー、`$packages` は配布物のある絶対パスを指定する。

```powershell
& "$ghScripts/Test-PublishedRelease.ps1" -Tag $tag -Commit $sha -RepositoryRoot $checkout -Directory $packages -Online
```

ここで `$sha` はリリース対象の完全なコミット ID。タグと HEAD、ZIP 3点とハッシュファイル3点の名前、サイズ、SHA-256 を照合する。`-Online` なしのローカル検査は公開結果の証明には使えない。タグ作成、下書きのアップロード、公開にはそれぞれ明示依頼が必要。既存の配布物は置き換えない。

確認用に作成した一時作業ツリーは `finally` で登録先と作成時の HEAD を照合し、未追跡・無視対象を含めて変更がない場合だけ `git worktree remove` で解放する。残件は場所と理由をテキストに残す。
