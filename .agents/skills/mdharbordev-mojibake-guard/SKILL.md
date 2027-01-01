---
name: mdharbordev-mojibake-guard
description: UE のソース、翻訳、設定、仕様書で日本語の文字化けや符号化の破損を調べる。UTF-8、BOM、改行、PowerShell 5.1 と 7 の差を切り分け、修復の根拠を示す。
---

# 日本語の破損を切り分ける

最初に対象の `.uproject` と編集するモジュール、プラグインのルート、`.gitattributes` の改行指定を確認する。別の UE プロジェクトで使う場合も、ファイル名やモジュール名を決め打ちしない。`.po`、`.csv` と生成元の翻訳テキストを照合し、パッケージ済みの `.locres` や `.uasset` は文字列に変換しない。

1. 読み込んだ文字列、Git 上のバイト列、エディタ表示のどこから異常が始まるかを分ける。PowerShell の表示だけが崩れる場合は `Get-Content -Encoding UTF8 -LiteralPath` で同じ箇所を読み、必要なら UTF-8 の厳密な復号を確認する。スクリーンショットだけを根拠に上書きしない。
2. ルートから変更対象のテキストだけを抽出する。追跡外の新規ファイルとステージ済みの変更も対象に含める。明示的な数件の確認なら `-Path '相対パス1','相対パス2'` を使う。

```powershell
$patterns = '*.cpp','*.h','*.inl','*.cs','*.ini','*.md','*.json','*.po','*.csv','*.tsv','*.ps1','*.psm1','*.yaml','*.yml','*.uplugin','*.uproject','*.toml','.gitignore','.gitattributes'
$files = @(git -c core.quotepath=false diff --diff-filter=ACMRT --name-only HEAD -- @patterns)
$files += @(git -c core.quotepath=false ls-files --others --exclude-standard -- @patterns)
if ($files.Count) {
    $files | & './.agents/skills/mdharbordev-mojibake-guard/scripts/Test-SourceEncoding.ps1'
}
```

3. スクリプトは不正な UTF-8、NUL、置換文字、先頭以外の BOM をエラーにする。連続する疑問符や一部の日本語崩れは目視候補。正常な日本語やテスト入力でも一致し得る。候補を元の行・近傍の同語・ローカル履歴と比べる。ファイル全体の自動再変換は避ける。
4. UTF-8 として有効な文字化けもある。日本語 IME 入力後、表セル内の改行、絵文字付近の切り取り、翻訳の置換記号、外部ファイルの保存と再読込を変更箇所に応じて確認する。Windows PowerShell 5.1 で日本語を直接書いたスクリプトは先頭 BOM の扱いも確認する。
5. 修正依頼がある場合は復元根拠がある範囲だけ編集し、元の改行と BOM を保持する。差分に文字コード以外の変更が混入していないか確認する。

日本語で対象件数、ファイルと行、原因の確度、未検証の環境を伝える。問題が検出されなくても、画面のフォントや IME の確認範囲を区別する。ファイル内容を外部へ送らない。
