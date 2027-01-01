---
name: mdharbordev-ue-naming-review
description: UE C++ の命名と API 設計をレビューする。反射名、Blueprint 表示名、アセット参照、継承コメント、制御構文やファイル専用名前空間を調べ、互換性に配慮した修正を示す。
---

# UE C++ の命名と互換性をレビューする

対象の `.Build.cs`、親の公開ヘッダ、差分と影響する呼び出し側を読む。規約の参照先は Epic の [C++ coding standard](https://dev.epicgames.com/documentation/en-us/unreal-engine/epic-cplusplus-coding-standard-for-unreal-engine) と [Recommended asset naming conventions](https://dev.epicgames.com/documentation/en-us/unreal-engine/recommended-asset-naming-conventions-in-unreal-engine-projects)。日常の検証はローカルの同じ UE バージョンで行う。

## 対象を確定する

`.uproject` の `Modules` とプラグインの `.uplugin` をたどり、対象の Runtime、Editor、テスト用モジュールを分ける。プロジェクト名とモジュール名が異なるときは、所有モジュールから `_API` マクロ、公開ヘッダの配置、ビルド依存を判断する。サブシステムや Gameplay Ability には実際の親型の接頭辞を使う。アセットの種別接頭辞は Epic の表と、そのプロジェクトの同種アセットの実例を照合する。

## 最初に確認する破壊的な変更

- 公開 API、UHT が扱う名前、シリアライズされたフィールド、Blueprint の親・ピン、設定キー、パッケージパス、文書の `ueasset:` を照合する。リネーム前に利用箇所と既存アセットの移行要否を特定する。レビュー依頼だけで名前やアセットを変更しない。
- 表示だけを改善する場合は既存の `DisplayName`、表示用 API、翻訳可能な `FText` を検討する。URL や反射検索には内部名を維持する。継承した契約、既存フォーマット、外部公開名を機械的に改名しない。

## 型と記述の確認

- Actor 派生は `A`、その他の UObject 派生は `U`、Slate は `S`、インターフェースは `I`、列挙は `E`、テンプレートは `T`、通常の構造体は `F`。インターフェースの U クラスと I 側を区別する。真偽値には `b` を付け、変数・引数・関数には大文字始まりの明確な語を使う。
- プロジェクトの規約に従い、単文の `if`、`else`、`for`、`while` も改行と波括弧で囲む。匿名名前空間は使わず、cpp 内だけの補助関数や型はファイル固有の `XxxPrivate` に置く。Unity ビルド時に同名衝突がないか確認する。
- 型が読み取れる場所では明示する。ラムダなど複雑な型に `auto` を使う際は、参照・所有権・寿命を明確にする。公開 UE API で同じ要件を満たせる処理はそちらを優先し、独自 Slate ウィジェットと共通テーマは維持する。
- ファイル、型、関数、コンストラクタに英語の Doxygen を付ける。オーバーライドは親の実際の契約、返り値、入力や呼び出し条件を反映する。コンストラクタは初期状態と必要な引数を説明する。実装の順序・理由や回避策は関数内部の `//` に書く。

重大度順にファイルと行、該当規約、既存資産への影響、修正候補と再検証方法を日本語で示す。Epic の推奨とこのリポジトリだけの約束を区別し、既知の意図的な例外は根拠を併記する。
