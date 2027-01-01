# MDHarbor の翻訳

[MDHarbor](../../README.md) · [操作ガイド](Guide.md) · [機能拡張](Extending.md) · [テスト](Testing.md)

> 開発用スクリプトは MDHarbor リポジトリのルートにあります。スクリプトの例はリポジトリを取得し、`Plugins/MDHarbor` から実行してください。 [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

エディタはプラグインの `MDHarbor` ローカライズターゲットを読み込みます。原文は英語です。対応する翻訳が見つからないときも英語を表示します。同梱する言語コードは次のとおりです。

`en` · `ja` · `zh-Hans` · `ko` · `fr` · `de` · `es` · `pt-BR`

## 既存の訳を修正する

1. [MDHarbor.tsv](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Localization/MDHarbor.tsv) で **名前空間とキー** の組を検索し、どの画面で使われるかを確認します。たとえば英語の `Owner` は、`MDHarborReferences/Owner` ではメンバーを定義する型やアセットの「所有元」、`SMDHarborWindow/OwnerHint` では文書の「担当者」です。
2. UTF-8 のまま対象言語の列を修正します。1 項目につき 1 行を使い、区切りのタブと列の順序を維持してください。どの言語にも空欄を残さないようにします。
3. プラグイン直下で Windows PowerShell 5.1 または PowerShell 7 を使い、[オフラインコンパイラ](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1)を実行します。UE の起動は不要です。

ダウンロードしたスクリプトは、実行前に入手元を確かめ、ファイルのプロパティで署名やブロック状態を確認してください。`RemoteSigned` の指定は起動した子プロセスだけに適用されます。システムの実行ポリシーは変更しないでください。

```powershell
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1 -Check
```

1 行目で `Content/Localization/MDHarbor/` 内の差分があるファイルを生成します。2 行目は C++ のキー、英語原文、翻訳、置換記号、配布するバイト列を検査します。書き込みは行わないため、チェックアウト直後に `-Check` だけを実行することもできます。TSV、変更した C++ コード、更新された `MDHarbor.locmeta` と `<culture>/MDHarbor.locres` をまとめてコミットしてください。

## 英語の原文を追加する

意味ごとに安定したキーを割り当てます。表示まで `FText` を維持し、ファイル名、件数、入力値などは引数にします。こうすると翻訳先の語順に合わせて並べ替えられます。

```cpp
#define LOCTEXT_NAMESPACE "MDHarborReferences"

const FText Hint = FText::Format(
    LOCTEXT("ResultLimit", "First {0} results. Refine your search."),
    FText::AsNumber(Limit));

#undef LOCTEXT_NAMESPACE
```

コンパイラは `Source/MDHarbor/`, `Source/Mermaid/MDHarborMermaid/`, `Source/MDHarborMcp/` の下にある `.cpp`、`.h`、`.inl` を検査します。`LOCTEXT` では `LOCTEXT_NAMESPACE` を設定し、`NSLOCTEXT` では名前空間を引数に指定します。各引数は二重引用符で囲んだ単一の文字列リテラルにします。ソースを直接読むため、マクロの中に引数を隠したり、C++ コメントに呼び出し例を書いたりしないでください。

`en` 列には英語の文字列リテラルの中身を正確に転記します。UE は読み込み時に原文のハッシュを照合します。言い回しを直すときは同じキーを使い、全言語の訳を確認します。同じ名前空間とキーの組に使う原文と TSV の行は 1 つです。最後の呼び出しを削除したら対応する行も削除してください。

## 書式を維持する

| TSV 上の表記 | 使い方 |
| --- | --- |
| `{0}`、`{Name}` | 大文字と小文字、綴り、使用回数を維持します。順序は変更できます。 |
| `\n` / `\r` / `\t` | フィールド内の改行、復帰、タブを表します。 |
| `\"` / `\\` | 二重引用符とバックスラッシュそのものを表します。 |
| `\x20` | 翻訳末尾に必要な半角スペースを残します。 |

識別子、Markdown 構文、リンク先、スラッシュコマンドの入力語、MCP のフィールド名、執筆済みの本文はそのままにし、周囲の表示を翻訳します。対応言語を追加するときはヘッダーに重複しない言語コードを追加し、全行を翻訳して再生成します。対応するガイドと配布検査も更新してください。

## エディタで確認する

C++ を変更した場合はビルドし直し、対象言語でエディタを起動します。歯車メニュー、表の操作、参照検索、競合の警告、実際の値が入る表示を確認します。パネルの幅を狭めて文字切れ、字形の欠落、ショートカットの読みにくさも確認してください。

Unreal MCP の起動中に [操作テスト](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1)を実行するときは、`-Language en` または `-Language ja` でテスト用の文言を指定します。エディタの表示言語は別途切り替えてください。
