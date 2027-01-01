---
name: mdharbordev-extensions
description: MDHarbor のスラッシュコマンド、コード言語、ライブプレビュー、設定操作、ショートカット、転送フックを公開 API から追加・改修する。拡張の登録、無効化、解放を含めて設計する。
---

# 拡張の境界を決める

[公開 API](../../../Plugins/MDHarbor/Source/MDHarbor/Public/Extensions/MDHarborExtensions.h) と [拡張例](../../../Plugins/MDHarbor/Docs/ja/Extending.md) を先に読む。実装するモジュールの `.Build.cs` と記述子を確認し、プラグインの配布物にサンプル型への依存を持ち込まない。拡張からホストの Private ヘッダを参照しない。

| 目的 | 入口と契約 |
| --- | --- |
| ブロック・行内・セルへの挿入 | `RegisterCommand`。文書、行内、セルの許可を別々に判断し、一覧の検索で生成処理を走らせない |
| コード色分けとプレビュー | `RegisterLanguage` と `RegisterRenderer` を分ける。プレビュー停止・構文エラー・拡張無効時にフェンス原文を編集可能に保つ |
| 設定のボタンやショートカット | `RegisterAction`、`RegisterShortcut`。明示操作前に外部処理を起動しない。切り替え後に古い操作が実行されないようにする |
| 取り込みと書き出しの変換 | `RegisterTransfer`。ImportSheet、ExportSheet、ExportBundle を区別し、プレビューを再実行しても副作用を起こさない。拒否時に原文と添付を保持する |

## 登録と解除

プロバイダー ID は翻訳語から独立させる。同一設定で管理する機能は 1 つの `RegisterProvider` 配下に置き、個別に返るハンドルと登録失敗時の戻し方を決める。一括成功が要件なら `Register` のまとめ登録を検討する。コールバック中の登録変更を避け、弱い参照と解除処理を使う。モジュール終了時はホストが利用可能なうちに `Unregister` する。

## 確認

`MDHarbor.Extensions.` に、重複 ID・エイリアス、対象外の編集面、無効化中の原文、古いプレビューの通知、反映失敗時の復元から該当するケースを加える。検証で `SetEnabled` を使う際は `bRemember=false` とし、前の有効状態を戻す。表示ラベルは共通テーマとローカライズ手順を使い、外部 Markdown リーダーでの意味も説明する。 [差分の計画](../mdharbordev-workflow/SKILL.md#検証を選ぶ) と照合し、登録と解除の両方を同じ起動で確認する。ログは拡張専用カテゴリを宣言し、`LogTemp` を使わない。
