# Codex・Claude Code のプロジェクト用スキル

[MDHarbor](../../README.md) · [対応する Markdown 書式](Markdown.md) · [Unreal MCP](UnrealMcp.md)

## 使いたいスキルを選ぶ

| スキル | 用途 |
| --- | --- |
| [`mdharbor-import`](../../.agents/skills/mdharbor-import/SKILL.md) | Markdown を整え、新しい文書やシートを取り込む前に内容を確認します。 |
| [`mdharbor-export`](../../.agents/skills/mdharbor-export/SKILL.md) | 公開済みの Markdown を書き出し、必要な添付ファイルを確認します。 |
| [`mdharbor-mcp`](../../.agents/skills/mdharbor-mcp/SKILL.md) | Unreal MCP に接続し、独立した一時セッションで編集を試します。 |
| [`mdharbor-references`](../../.agents/skills/mdharbor-references/SKILL.md) | アセット、C++ メンバー、Blueprint ピンを検索し、リンクを双方向に確認します。 |

## プロジェクトに導入する

1. `.uproject` が 1 件あるフォルダの `Plugins/MDHarbor/` に、隠しフォルダの `.agents` と `.claude` を含めてプラグインを配置します。
2. MDHarbor の歯車から **個人設定 → AIスキル → 状態を確認** を開きます。プロジェクト内の各ファイルと変更予定を、書き込みなしで確認できます。
3. スキルごとに 1 枚のカードが表示されます。**対象ファイル**で反映先を確認し、**Codex に反映**、**Claude Code に反映**、**両方に反映**から選びます。片方に手元の編集があるときは、もう片方だけ先に更新できます。反映後はプロジェクト直下で AI の新しいセッションを開始します。

導入時に行うのはプロジェクト用ファイルのコピーです。編集操作には UE 5.9 で対象プロジェクトを開き、MDHarbor と Unreal MCP を有効にします。本文を渡す前に接続先のプロジェクトを確認してください。MCP から得られるのは Markdown と添付名です。画像を含むフォルダが必要なら、エディタで保存済みの文書を書き出します。

## エディタ起動時の更新確認

**エディタ起動時にスキルの更新を通知する**は初期状態でオンです。手動で確認したい場合は同じ画面でオフにできます。設定はこのプロジェクトの利用者ごとに保存されます。比較対象はローカルファイルだけです。自動ダウンロードや自動インストールは行いません。

導入済みのスキルが旧配布版と一致し、安全に更新できる場合は UE の右下に通知が表示されます。**AI スキルを確認**から設定を開くと再確認が始まります。未導入のスキルだけでは通知しません。確認には CRLF を LF にそろえた UTF-8 の SHA-256 を使います。配布元が変わった場合、手元で編集した場合、パスが使えない場合、確認後に内容が変わった場合は選択した更新を中止します。必要な変更を手動で統合してから再確認してください。

## 手動で導入する・差分を調べる

必要なスキルのフォルダをプラグインから、プロジェクト直下の同じ相対パスへコピーします。Codex の表示設定や補助スクリプトも階層ごと保持してください。個人用のスキルフォルダには触れません。手順例ではプラグイン内の PowerShell スクリプトを参照するため、同梱の隠しフォルダも残します。

- [Codex](../../.agents/skills/mdharbor-import/agents/openai.yaml) · `.agents/skills/<skill>/`
- [Claude Code](../../.claude/skills/mdharbor-import/SKILL.md) · `.claude/skills/<skill>/`

差分はプロジェクト直下から確認できます。次の例のパスをカードに表示されたものに置き換えてください。Git の終了コード 1 は差分ありを示します。

```powershell
$file = '.agents/skills/mdharbor-import/SKILL.md'
git diff --no-index -- $file "./Plugins/MDHarbor/$file"
```

## 新しいセッションで試す

> `$mdharbor-import` `Incoming/Building.md` を取り込む計画を見せて。文書 ID と添付一覧を確認したいので、反映前に止めて。

> `/mdharbor-export` 公開済みの文書を書き出すときに必要な画像を確認して。下書きはそのままにして。
