---
name: mdharbordev-localization
description: MDHarbor の UI 原文や翻訳を変更する。LOCTEXT、8 言語の TSV、locres の整合性と実画面の表示を確認し、編集言語と文書言語、反射名の混同を防ぐ。
---

# UI・文書・識別子を分ける

[翻訳手順](../../../Plugins/MDHarbor/Docs/ja/Localization.md) と [コーディング規約](../../../Docs/CodingStandards.md) を確認する。MDHarbor の UI は英語原文の `FText`。利用者の Markdown、言語別シート、反射名、MCP 引数、コマンド名、構文記号、プロジェクトの設定キーは別に扱う。サンプルゲームの字幕は `Source/MDHarborSample/Private/UI/RelayCaptions.cpp` とサンプル側の翻訳経路を確認する。

## 文言変更

1. 使われる画面を確認して `LOCTEXT_NAMESPACE` とキーの組で検索する。同じ英単語でも別の意味を持つときはキーを分ける。最後の参照を削除したキーの行も整理する。
2. `.agents/skills/mdharbordev-workflow/scripts/Localization/MDHarbor.tsv` の該当行だけを更新する。en、ja、zh-Hans、ko、fr、de、es、pt-BR の各列で置換記号の名前・回数を保つ。タブ、改行、引用符、末尾の空白は手順書どおりにエスケープする。
3. UI は表示まで `FText` のまま保持する。表示名を Markdown のリンク先や比較用 ID に書き戻さない。文字列連結で語順が固定される箇所は `FText::Format` を検討する。

## 再生成と確認

```powershell
$compiler = './.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1'
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File $compiler
if ($LASTEXITCODE -ne 0) { throw 'Localization generation failed.' }
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File $compiler -Check
if ($LASTEXITCODE -ne 0) { throw 'Localization check failed.' }
```

検証のみの依頼では `-Check` だけを実行する。C++ の原文、TSV と `Plugins/MDHarbor/Content/Localization/MDHarbor/` の生成物を一緒に確認し、他の翻訳ターゲットへの混入を避ける。日本語の起動状態、英語へのフォールバック、長い訳の折り返しを確認する。言語切り替えがあるときは本文・下書き・Undo・キャレットの状態を保持し、対応する翻訳シートがない場合も検証する。
