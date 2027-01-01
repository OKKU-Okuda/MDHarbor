# MDHarbor

<img align="right" src="Resources/Icon128.png" width="88" height="88" alt="MDHarbor">

**[English](README.md)** · [変更履歴](CHANGELOG.md) · [Markdown 表示仕様](Docs/ja/Markdown.md) · [操作ガイド](Docs/ja/Guide.md)

Unreal Editor の中で仕様書を書き、仕様書から関連するアセットや C++ クラスを開けます。文字を選んで装飾したり、画像の端をドラッグして幅を変えたり、作業リストを子項目ごと移動したりできます。シートは通常の Markdown ファイルです。

**Markdown の描画・編集からインポート／エクスポートまで、Unreal Engine の C++ で実装しています。** 本文や表は Slate で直接描画し、見たまま編集できます。[Mermaid 図のプレビュー](Docs/ja/ThirdParty.md)だけは、任意で導入できる JavaScript ライブラリを使います。

![チェックリストの一部を選択し、横に書式ツールが表示されたサンプル仕様書](Docs/Images/Workshop-ja.png)

| 配布物 | 対象環境 | 必要なもの |
| --- | --- | --- |
| 0.7.1 ビルド済み版 | Unreal Engine 5.9・Win64 | ビルド ID `61469031`・手元でのビルドは不要 |
| 0.7.1 エディタ用プラグインのソース | Unreal Engine 5.9・Win64 | C++ プロジェクト、Development Editor のビルド環境 |

基本の編集機能はオフラインで使えます。Mermaid、AI クライアント、MCP 接続は任意です。ゲームはサンプル版で遊べます。

[English](Docs/en/Index.md) · [日本語](Docs/ja/Index.md) · [简体中文](Docs/zh-Hans/Index.md) · [한국어](Docs/ko/Index.md) · [Français](Docs/fr/Index.md) · [Deutsch](Docs/de/Index.md) · [Español](Docs/es/Index.md) · [Português (Brasil)](Docs/pt-BR/Index.md)

## ビルド済み版

UE のインストール先で `Engine/Binaries/Win64/UnrealEditor.modules` を開き、`BuildId` を確認します。`61469031` なら [`MDHarbor-0.7.1-UE5.9-Win64.zip`](https://github.com/OKKU-Okuda/MDHarbor/releases/download/v0.7.1/MDHarbor-0.7.1-UE5.9-Win64.zip) をダウンロードします。異なる場合は以下のソース版を使います。

ZIP を開く前に [v0.7.1 配布ページの表](https://github.com/OKKU-Okuda/MDHarbor/releases/tag/v0.7.1)から対応する `.sha256` を取得して照合します。UE を閉じ、旧版があれば別の場所へ退避してから、`MDHarbor` フォルダをプロジェクトの `Plugins` に展開します。隠しフォルダの `.agents` と `.claude` も必要です。**MDHarbor** を有効にして再起動し、**ウィンドウ → MDHarbor** を開きます。

## ソース版を導入する

改名前の版から移行するときはエディタを閉じ、旧プラグインのフォルダを UE の検索対象外へ退避します。プロジェクト記述子で旧版を指定していた場合は参照名を更新し、再ビルドしてください。文書の保存先とその中の隠しフォルダはそのまま残します。[旧形式の Markdown](Docs/ja/Markdown.md) も引き続き読み書きできます。

1. [`MDHarbor-0.7.1-source.zip`](https://github.com/OKKU-Okuda/MDHarbor/releases/download/v0.7.1/MDHarbor-0.7.1-source.zip) を展開します。リポジトリを取得した場合は `Plugins/MDHarbor/` を開きます。**直下に `MDHarbor.uplugin` があるフォルダ**を、アイコン、翻訳、スキルの隠しフォルダを含めてプロジェクトの `Plugins/` に配置します。
2. 下の構成になっていることを確認して **MDHarbor** を有効化します。エディタを閉じ、プロジェクトの **Development Editor** ターゲットを Win64 でビルドしてから起動します。
3. **ウィンドウ → MDHarbor** を選びます。エディタのコンソールで `MDHarbor.Open` を実行しても開けます。

```text
YourProject/
  YourProject.uproject
  Plugins/
    MDHarbor/
      MDHarbor.uplugin
      .agents/skills/
      .claude/skills/
      Source/
      Resources/Icon128.png
      Resources/Icons/
      Content/Localization/MDHarbor/
```

## 最初のシートで試す

1. ライブラリ上部の **＋** から仕様書を作成し、**編集** を選びます。空の行で `/` を入力し、チェックリストを選びます。2項目を入力し、2番目の項目で `Tab` を押すと子項目になります。
2. `Shift+Tab` で子項目を1段戻せます。各行の**三点ボタン**はその項目と子項目、**＋の隣の六点**はリスト全体の操作です。文章の一部を選択し、**太字**・**マーカー**・**文字サイズ** を試します。右クリックまたは `Shift+F10` でその場所の操作を開けます。
3. PNG や JPEG をドラッグして追加し、画像を選びます。上部の **画像** から **本文幅に合わせる → 適用** を選び、画像下部の青い丸をドラッグして縮めます。次に、画像左端の六点を右クリックし、**移動・入れ替え → 指定したブロックの前に移動…** からリストを選んでみてください。
4. `Ctrl+E` で Markdown を確認します。`Ctrl+S` で保存に成功すると閲覧に戻ります。他のシートの下書きは残ります。`Ctrl+P` で仕様書を探せます。

## アセットと文書をつなぐ

- コンテンツブラウザのアセットを右クリックして、関連する仕様書を開きます。編集中に `/reference`、`/class`、`/property`、`/function`、`/parameter` から参照を挿入できます。関数へのリンクは定義の参照用です。実行することはありません。
- HTTP・HTTPS の URL を貼り付けると、空行でもインラインリンクになります。先に文字を選ぶと、その文字が表示名になります。カードにするには `Ctrl+K` で **カード** を選ぶか、`/linkcard` を使います。タイトル候補は URL から作り、サイトには接続しません。
- `Ctrl+Shift+P` で編集中のシートをクイックプレビューに開き、別のシートと並べて読めます。開いた時点の下書きを表示し、プレビューで `F5` を押すと保存版に切り替わります。

## 共同編集と更新確認

新しい文書ライブラリはプロジェクト直下の `MDHarborDocs/` に作成します。以前の保存先だけが残っていれば引き続きそこを使い、両方あれば `MDHarborDocs/` を優先します。`spec.json`、`Sheets/*.md`、参照する `Attachments/` を一緒に共有し、`.mdharbor_drafts/` と `.mdharbor_cache/` は手元に残します。

ソース管理に接続していると、シートを開いたときに更新の有無を確認します。短時間にタブを切り替えると、最後に選んだシートを確認します。更新があるとタブに下向きの矢印が付き、**関連情報 → リビジョン** で詳細を確認できます。**個人設定 → 一般と拡張機能 → シートを開いたときに更新を確認** は既定でオンです。

確認だけでファイルは取得しません。Git は最後にフェッチした追跡先と比較し、取得や同期は Git クライアントで行います。Perforce ではクライアントの `View` に含まれる同期済みのファイルが対象です。Perforce と Subversion の **シートの最新版を取得** は、ローカルの変更や下書き、競合がないときに、指示したシート 1 件だけを更新します。特殊なパスや複数ファイルの同期は [ソース管理ガイド](Docs/ja/SourceControl.md) を参照してください。

## プロジェクト用の AI スキル

**個人設定 → AIスキル → 状態を確認**を選びます。取り込み、書き出し、Unreal MCP、参照の[各スキル](Docs/ja/Skills.md)で**対象ファイル**を確認し、使うものを Codex、Claude Code または両方に反映します。反映後はプロジェクト直下で新しいセッションを開始します。

エディタ起動時に同梱ファイルと導入済みのファイルを比較し、更新可能な旧版があれば右下に通知します。この確認はローカルで完結し、同じ設定画面でオフにできます。自動インストールは行いません。手元で変更したファイルも保護します。

## 目的から探す

| やりたいこと | 案内 |
| --- | --- |
| 表のセルを結合する、画像を配置する、別ウィンドウで見る | [操作ガイド](Docs/ja/Guide.md) |
| 外部で編集できる書式や HTML の範囲を知る | [Markdown 表示仕様](Docs/ja/Markdown.md) |
| 図のプレビューを追加する | 歯車の拡張機能から有効化。[Mermaid の導入と同梱範囲](Docs/ja/ThirdParty.md) |
| Codex や Claude Code で取り込み・書き出し・MCP 操作・参照確認を行う | [スキルの導入と更新](Docs/ja/Skills.md) |
| エディタ内部の操作を検証する | [Unreal MCP](Docs/ja/UnrealMcp.md) と [テスト手順](Docs/ja/Testing.md) |
| コマンドや独自のコードブロックを追加する | [拡張 API](Docs/ja/Extending.md) |

### メニューに表示されないとき

`Plugins/MDHarbor/MDHarbor.uplugin` の階層が重複していないか、有効にしたプロジェクトとビルド対象が一致するかを確認します。翻訳やアイコンが欠ける場合は、上の構成にある2つのリソースフォルダを確認してください。更新時は個人の設定と任意導入のファイルを控え、古いビルド出力を混ぜないようにします。

自作部分は [MIT ライセンス](LICENSE) です。[外部コンポーネントの扱い](THIRD_PARTY_NOTICES.md)も確認できます。

MDHarbor プラグインは OpenAI Codex で生成しました。
