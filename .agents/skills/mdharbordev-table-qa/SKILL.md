---
name: mdharbordev-table-qa
description: MDHarbor の表でセル編集、矩形選択、列幅・行高、結合、並べ替え、範囲移動、フィル、セル内画像や TSV の受け入れ試験を組み立てる。非表示の Unreal MCP シナリオと UE C++ テストを使う。
---

# 表の操作と保存形式を分けて検証する

`Plugins/MDHarbor/Source/MDHarbor/Private/UI/Tables` と表モデルの責務を確認する。対象のセル番地、選択矩形、アンカー、編集モード、結合状態、表示行と原文行、スクロール位置を控える。通常のパイプ表とメタデータを持つ表を分け、どちらを対象にするかを先に決める。既知の不具合の診断は [トラブル対応](../mdharbordev-troubleshooting/SKILL.md) を使う。

## 最小シナリオ

対象プロジェクトが起動済みで検証セッションが空いている場合、ルートから次を実行する。非表示の一時表で重複範囲を移動し、結果を確認する。実際のタスクに合わせて `actions` と期待値を変更する。

```powershell
Import-Module './.agents/skills/mdharbor-mcp/scripts/MDHarbor.Mcp.psm1'
$client = Connect-MDHarborProject -ProjectFile './MDHarborSample.uproject'
$scenario = @{fixture='table'; actions=@(
    @{op='range'; target='A2:B2'},
    @{op='exchange'; target='B2'},
    @{op='expect'; target='range'; text='B2:C2'},
    @{op='range'; target='A2'},
    @{op='expect'; target='selection'; text='Board'}
)}
$result = Invoke-MDHarborTool -Client $client -Toolset Verification -Name RunScenario -Arguments $scenario
if (!$result.ok -or !$result.closed) { throw 'Inspect the failed step and fixture ownership.' }
$result | Select-Object performed, actionsMs, peakMs
```

## 対象機能の受け入れ条件を選ぶ

- リサイズは非アクティブセルの罫線、表の最終列と下端、スクロール後のヒット判定、ドラッグ中断、自動幅へ戻す操作を比較する。
- 結合範囲をまたぐ移動、重なり、逆方向のフィル、空欄のみの反映、見出し行を含む選択を区別する。拒否された操作で原文が変わっていないことも確認する。
- 並べ替え中は表示順コピーと永続反映を区別する。フィルや連続サイズ変更もユーザー操作単位で Undo・Redo し、選択範囲と表示順を比較する。
- セル内では改行と引用符を含む TSV、空セル、画像の挿入・取り消し、IME 確定と Tab 移動、右端のキーボードメニューを確認する。OS クリップボードや実データを使う前に既存の入力ハンドラを使う。

[差分計画](../mdharbordev-workflow/SKILL.md#検証を選ぶ) で表の対象を確認する。個別なら `-Tests MDHarbor.Tables.Tsv,MDHarbor.Slate.TableClipboard,MDHarbor.Slate.TableExchange` のように登録名をまとめる。入力の再現は起動済みの対象で `Invoke-MDHarborLiveChecks.ps1 -Suite Tables` を選ぶ。[Unreal MCP](../../../Plugins/MDHarbor/Docs/ja/UnrealMcp.md) で実際の操作名と引数を確認し、操作前後の番地、期待するセル内容、実際の値、Undo 後の原文、実行した試験を報告する。
