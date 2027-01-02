# MDHarbor トラブル一覧

UE 5.9 の開発リポジトリで、症状から調査箇所と再発試験を選ぶための一覧です。修正済みの事例と、実装・テストで保護している条件を含みます。原因の欄は候補です。該当する条件を再現できるまでは断定しないでください。

[作業を保護する](#作業を保護する)を確認してから、症状に近い分野を開いてください。各事例には見分け方、原因、復旧、再発試験をまとめています。

## ビルドと起動

- [ビルドと起動](Troubleshooting/Build.md)　対象の取り違え、コンパイルとリンク、日本語起動、プレイ後の表示言語

## 入力と表示

- [入力と選択](Troubleshooting/Editing.md)　IME、メニュー、折り返し、インラインコード、リストの移動
- [表の編集と表示](Troubleshooting/Tables.md)　セルの交換、並べ替え、行の高さと列幅
- [コードと図](Troubleshooting/Diagrams.md)　Mermaid の導入、入力位置、検索時の再描画

## 文書と参照

- [文書の編集と保存](Troubleshooting/Documents.md)　原文の保持、添付と下書き、日英シート
- [UE 参照とプレビュー](Troubleshooting/References.md)　表示名とカード、別ウィンドウ、アセットからのジャンプ
- [ソース管理](Troubleshooting/SourceControl.md)　Git の変更検出、Perforce（P4）の更新確認と再試行

## MCP接続と書き出し

- [MCP 接続と書き出し](Troubleshooting/Mcp.md)　接続先、反映結果が不明な編集、長文の分割取得

## スキルと配布

- [スキルと配布](Troubleshooting/Distribution.md)　更新通知、文字コード、翻訳例、ライセンス、公開前検査

## 作業を保護する

- 最初に開いているプロジェクト、文書 ID、シート ID、言語、未確定の入力、未保存の変更を確認します。作業中の文書の上書き、下書きやキャッシュの一括削除、エディタの強制終了は復旧手順に含めません。
- 本文や添付の再現には、機密情報を含まない短い入力と一時ライブラリを使います。元の作業を公開したり、別のエディタで再試行したりしないでください。
- **サンプル ZIP を使う場合**　まず[サンプルの検証手順](Verification-ja.md)を確認してください。ZIP には Git の履歴や開発専用の再発試験スクリプトは含まれません。
- **開発リポジトリを使う場合**　`MDHarborSample.uproject` と同じディレクトリで次のコマンドを実行します。UE は起動しません。以降の `$dev` は同じ PowerShell セッションで使います。

```powershell
$dev = './.agents/skills/mdharbordev-workflow/scripts'
git rev-parse --show-toplevel
git status --short --branch
& "$dev/Development/Test-Workspace.ps1"
```

自動試験名は UE Automation で対象を絞るためのものです。[サンプルの検証手順](Verification-ja.md)と[プラグインのテスト手順](../Plugins/MDHarbor/Docs/ja/Testing.md)を使い、対象が実際に検出・実行されたことを確認します。未実行や描画の省略は合格に数えません。
