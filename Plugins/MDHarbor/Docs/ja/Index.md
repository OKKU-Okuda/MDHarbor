# MDHarbor ドキュメント

[English](../en/Index.md) · **日本語** · [简体中文](../zh-Hans/Index.md) · [한국어](../ko/Index.md) · [Français](../fr/Index.md) · [Deutsch](../de/Index.md) · [Español](../es/Index.md) · [Português (Brasil)](../pt-BR/Index.md) · [変更履歴](../../CHANGELOG.md)

Unreal のアセットと仕様書を行き来しながら、Markdown を編集できます。1 つの仕様書を複数のシートに分けられ、各シートは外部エディタでも開けるテキストファイルです。

## 最初の仕様書を作る

1. Unreal Engine 5.9 の C++ プロジェクトで `Plugins/MDHarbor/` にプラグインを配置します。有効化して **Development Editor** をビルドし、ウィンドウメニューから MDHarbor を開くか、コンソールで `MDHarbor.Open` を実行します。
2. 左上の **＋** で仕様書を作り、**編集** で空の行に `/table` と入力して確定します。`B2` をクリックして文字を入力し、**セルを選択** を押します。アドレスの隣から **行**・**列**・**セル** の操作を選べます。`Ctrl+S` で保存して閲覧に戻り、`Ctrl+P` で検索、`F5` で再読み込みします。
3. 歯車から個人設定を開き、Mermaid の有効化や検証済み描画ファイルの導入ができます。導入前でも図の原文は編集・出力できます。

## 目的から探す

- [シートの整理、リストのネスト、セル結合やフィルを使う](Guide.md)
- [Markdown・HTML・画像・配置・参照リンクの書式を調べる](Markdown.md)
- [JSON や Markdown を管理し、除外設定やシートの更新を行う](SourceControl.md)
- [Codex と Claude Code にプロジェクト用スキルを導入する](Skills.md)
- [Unreal MCP で外部ファイルを取り込み、参照の確認や操作の再現を行う](UnrealMcp.md)
- [コマンド、プレビュー、設定を別モジュールから追加する](Extending.md)
- [翻訳を編集してローカライズファイルを作り直す](Localization.md)
- [UE の自動テストやオフライン検証を実行する](Testing.md)
- [描画ファイルとサードパーティー表記を確認する](ThirdParty.md)

[MDHarbor](../../README.md) · [自作部分の利用条件 (MIT)](../../LICENSE)
