# MDHarbor

<img align="right" src="Plugins/MDHarbor/Resources/Icon128.png" width="88" height="88" alt="MDHarbor">

[English](README.md) · **[ダウンロード](https://github.com/OKKU-Okuda/MDHarbor/releases)** · [導入ガイド](Plugins/MDHarbor/README_ja.md) · [操作ガイド](Plugins/MDHarbor/Docs/ja/Guide.md) · [変更履歴](Plugins/MDHarbor/CHANGELOG.md)

**Unreal Engine 5.9 で、ゲームの仕様書と実装を結び付けます。** Markdown の仕様書から Blueprint の関数や UE に公開した C++ プロパティを開けます。コンテンツブラウザでリンク先のアセットを右クリックすると、仕様書の該当行に戻れます。

MDHarbor は [MIT ライセンス](LICENSE)で無料公開しています。オフラインでも使えます。関数の変更前に、どの仕様書がその関数を参照しているかを [AI エージェントに調べてもらう](#pulse-review)こともできます。

**23秒のループ GIF** · [本編をダウンロード](https://github.com/OKKU-Okuda/MDHarbor/raw/refs/heads/main/Docs/Showcase/MDHarbor.ja.mp4)（70秒・無音・1080p MP4・20 MB） · [チャプター](Docs/Showcase/README.md)

[![UE でプロパティと関数をリンクし、画像と Mermaid 図を追加して保存。アセットから仕様書に戻り、リンクにマウスを合わせて型や関数を確認する操作例](Docs/Showcase/MDHarbor.ja.gif)](https://github.com/OKKU-Okuda/MDHarbor/raw/refs/heads/main/Docs/Showcase/MDHarbor.ja.mp4)

## MDHarbor を導入する

ダウンロード前に UE 5.9 のインストール先で `Engine/Binaries/Win64/UnrealEditor.modules` を開き、`BuildId` を確認します。`61469031` なら Win64 のビルド済み版をそのまま使え、手元でのビルドは不要です。

| 用途 | ZIP |
| --- | --- |
| ビルド ID `61469031` でビルド済み版を使う | [`MDHarbor-0.7.1-UE5.9-Win64.zip`](https://github.com/OKKU-Okuda/MDHarbor/releases/download/v0.7.1/MDHarbor-0.7.1-UE5.9-Win64.zip) |
| [ビルド ID](Docs/Distribution-ja.md) が異なる場合や C++ プロジェクトでソースからビルドする | [`MDHarbor-0.7.1-source.zip`](https://github.com/OKKU-Okuda/MDHarbor/releases/download/v0.7.1/MDHarbor-0.7.1-source.zip) |
| 付属の仕様書とアセットで試す | [`MDHarborSample-0.7.1-UE5.9-source.zip`](https://github.com/OKKU-Okuda/MDHarbor/releases/download/v0.7.1/MDHarborSample-0.7.1-UE5.9-source.zip) |

各 ZIP の SHA-256 へのリンクは [v0.7.1 配布ページの表](https://github.com/OKKU-Okuda/MDHarbor/releases/tag/v0.7.1)にあります。ソース版と[サンプルプロジェクト](#初回起動)には C++ ビルド環境が必要です。サンプルはプラグインを含むため、別のフォルダに一式展開します。

既存のプロジェクトでは UE を閉じ、旧版があれば退避します。`Plugins/` にプラグインの ZIP を展開し、`Plugins/MDHarbor/MDHarbor.uplugin` を確認して **MDHarbor** を有効にします。ソース版では **Development Editor** ターゲットをビルドします。再起動後に **ウィンドウ → MDHarbor** を開きます。

1. 左側のツリーの上にある **＋** で仕様書を作成し、**編集** を選びます。コンテンツブラウザから Blueprint などのアセットを本文へドラッグします。
2. **Ctrl+S** で保存し、リンクをクリックしてアセットを開きます。
3. コンテンツブラウザで同じアセットを右クリックし、**MDHarbor → 関連する仕様書を開く** から元のシートと行を選ぶと、リンクを挿入した場所に戻れます。

<a name="pulse-review"></a>

## パルスの射程を変える前に、どの仕様を確認するか

[サンプルの Skyloom Relay](#初回起動) では、花を点灯させるときも敵の突進を止めるときも同じ Blueprint 関数を使います。企画仕様書の日本語版では、次の3つのシートが `BP_Courier.Pulse` を参照しています。

- **個人開発で作業を再開するとき** — [初回プレイの手順](MDHarborDocs/Skyloom/Sheets/Play.ja.md)で「パルス」のリンクを開くと、実装をたどれます。
- **少人数で調整とテストを分担するとき** — [操作方法](MDHarborDocs/Skyloom/Sheets/Controls.ja.md)と[試遊チェック](MDHarborDocs/Skyloom/Sheets/Playtest.ja.md)を見比べます。射程を変えたら、画面に案内が出る距離と実際に届く距離が一致するかを確認します。
- **AI エージェントと作業するとき** — [Unreal MCP](Plugins/MDHarbor/Docs/ja/UnrealMcp.md) に接続し、[Codex・Claude Code 用スキル](Plugins/MDHarbor/Docs/ja/Skills.md)で次のように依頼できます。

> FindBacklinks を使って、Skyloom の企画仕様書で BP_Courier.Pulse を参照する日本語シートを探してください。該当行を読み、射程変更時のテストを1つ提案してください。ファイルは変更しないでください。

[MCP の利用例を動画で見る（21秒・英語 MP4）](https://github.com/OKKU-Okuda/MDHarbor/raw/refs/heads/main/Docs/Showcase/MDHarbor-agent.en.mp4)。英語版サンプルに実在するリンクを使い、検索の流れを図解した動画です。

## ドキュメント

本文や表は見たまま編集でき、画像はドラッグでサイズを変えられます。**Ctrl+E** で Markdown 原文に切り替えられ、保存したファイルは UE の外でも読めます。Git や Perforce（P4）に接続していれば、シートを開くときに更新の有無を確認します。

Markdown の描画・編集・インポート・エクスポートは Unreal Engine の C++ で実装し、本文や表は Slate で描画します。[Mermaid 図のプレビュー](Plugins/MDHarbor/Docs/ja/ThirdParty.md)のみ任意の JavaScript ライブラリを使います。AI アカウントや MCP クライアントがなくてもオフラインで編集できます。

[Markdown 対応形式](Plugins/MDHarbor/Docs/ja/Markdown.md) · [拡張の作り方](Plugins/MDHarbor/Docs/ja/Extending.md) · [AI スキル](Plugins/MDHarbor/Docs/ja/Skills.md) · [検証手順と MCP](Docs/Verification-ja.md) · [トラブルシューティング](Docs/Troubleshooting-ja.md)

プラグインとサンプルは OpenAI Codex で生成しました。[MIT ライセンス](LICENSE) · [同梱物と権利表記](THIRD_PARTY_NOTICES.md)

<a name="初回起動"></a>

## サンプルプロジェクトで試す

サンプルプロジェクト **Skyloom Relay** には MDHarbor が入っています。サンプル ZIP を短いパスの書き込み可能な場所に一式展開します。UE 5.9、C++ ビルド環境、Windows SDK を用意し、[Start-Skyloom.bat](.agents/skills/mdharbordev-workflow/scripts/Start-Skyloom.bat) を実行すると、日本語でエディタが開きます。

UE が見つからない場合は `UE_5_9_ROOT` にインストール先を指定します。コンテンツブラウザで **Skyloom / Blueprints / BP_Courier** を右クリックし、**MDHarbor** から関連するシートを開いてみてください。[企画仕様書](MDHarborDocs/Skyloom/Sheets/Play.ja.md)・[BP グラフの解説](MDHarborDocs/SkyloomEngineering/Sheets/Graphs.ja.md)・[編集演習](MDHarborDocs/Workshop/Sheets/Workshop.ja.md)はオフラインでも読めます。
