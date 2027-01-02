# MDHarbor コーディング規約

UE 5.9 向けの MDHarbor、サンプルの Skyloom Relay、試験、拡張例に共通する規約。実行手順と試験の選び方は [開発ワークフロー](../.agents/skills/mdharbordev-workflow/SKILL.md) を参照する。

## 変更先と依存関係

変更前に `.uproject` と `.uplugin` で所有モジュールを特定し、その `.Build.cs`、親の公開ヘッダ、呼び出し側、既存テストを読む。[構成と責務](../PROJECT_OVERVIEW.md) に沿って Runtime、Editor、テストの依存を分ける。**Engine 配下は読み取り専用**。

| 変更先 | 責務 |
| --- | --- |
| `Plugins/MDHarbor/` | プラグイン本体、拡張 API、プラグインの試験。ゲーム固有の型やアセットに依存しない。 |
| `Source/MDHarborSample/` | エディタプラグインから独立して動くゲーム本体 |
| `Source/MDHarborSampleTests/` | ゲームの自動試験 |
| `Source/MDHarborSampleEditor/` | 作成ツールとアセットテスト |

公開ヘッダの配置と `_API` マクロは所有モジュールに合わせる。公開契約に必要な依存は Public、実装だけで使う依存は Private に置く。例えば [MDHarbor.Build.cs](../Plugins/MDHarbor/Source/MDHarbor/MDHarbor.Build.cs) では、公開ショートカット登録で使う Slate と InputCore が Public、UnrealEd が Private にある。

同じ契約を満たす公開 UE API を優先する。機能を拡張するときは、まず [公開登録 API](../Plugins/MDHarbor/Docs/ja/Extending.md) で実現できるか確認する。

## UE の命名と互換性

命名の参考は Epic の [C++ coding standard](https://dev.epicgames.com/documentation/en-us/unreal-engine/epic-cplusplus-coding-standard-for-unreal-engine) と [Recommended asset naming conventions](https://dev.epicgames.com/documentation/en-us/unreal-engine/recommended-asset-naming-conventions-in-unreal-engine-projects)。アセットの接頭辞は同種の既存例とも照合する。

- Actor 派生は `A`、その他の UObject 派生は `U`、Slate ウィジェットは `S`、列挙型は `E`、テンプレートは `T`、通常の構造体は `F`。UE インターフェースは反射用の `U` クラスと実装側の `I` を区別する。サブシステムや Gameplay Ability も実際の親型に合わせる。
- 変数・引数・関数には大文字始まりの明確な語を使う。真偽値の変数や引数は `bIsDirty` のように `b` を付ける。
- 継承した名前、外部公開名、既存の形式識別子は機械的に改名しない。例えば `mdharbor-sheet:` は文書リンクの一部。表示だけを変える場合は `DisplayName`、表示用 API、翻訳可能な `FText` を検討し、URL や反射検索の内部名を保つ。

公開 API、反射名、保存フィールド、Blueprint の親やピン、設定キー、パッケージパス、文書の `ueasset:` に関わる改名は、事前に利用元と移行の要否を [UE API レビュー](../.agents/skills/mdharbordev-ue-api-review/SKILL.md) で確認する。

## C++ の書き方

- `if`、`else`、`for`、`while` は単文でも改行し、波括弧で囲む。
- 通常は型を明示する。ラムダや複雑なイテレータなど、型を明示すると読みにくい場合は `auto` を使い、参照・所有権・寿命を明確にする。
- 匿名名前空間は使わない。`.cpp` 内の補助型・関数はファイル固有の `XxxPrivate` 名前空間に置き、Unity ビルドでの同名衝突を避ける。
- 入力の確認、計算、状態変更、結果の通知など、処理の段階を空行 1 行で区切る。同じ目的の代入や短い連続操作はまとめる。テストにも適用する。

コードのコメントは英語で書く。ファイル、型、関数、コンストラクタに Doxygen を付ける。コンストラクタは必要な引数と初期状態、オーバーライドは親が定める呼び出し条件、入力の扱い、戻り値を説明する。処理順の理由や回避策は関数内の該当箇所に `//` で書く。

```cpp
namespace SheetIndexPrivate
{
    /** Return the next sheet index, or INDEX_NONE if the selection cannot advance. */
    int32 GetNextIndex(int32 CurrentIndex, int32 SheetCount)
    {
        // Keep an empty selection from advancing to the first sheet.
        if (CurrentIndex < 0 || CurrentIndex >= SheetCount)
        {
            return INDEX_NONE;
        }

        const int32 NextIndex = CurrentIndex + 1;
        return NextIndex < SheetCount ? NextIndex : INDEX_NONE;
    }
}
```

## ログと診断

プラグイン、サンプル、試験、拡張例のすべてで **`LogTemp` 禁止**。既存のモジュール別・役割別カテゴリを優先する。

- 複数ファイルで共有する場合はヘッダに `DECLARE_LOG_CATEGORY_EXTERN`、実装 1 か所に `DEFINE_LOG_CATEGORY` を置く。例は `LogMDHarborStorage` と `LogMDHarborTests`。
- 単一ファイルで完結する場合は `DEFINE_LOG_CATEGORY_STATIC` を使う。
- 診断に文書本文、個人パス、認証情報を含めない。ログで成否を判定する場合は、判定側の条件と実際の出力を照合する。

再描画や入力などの遅延が疑われる場合は、比較できる操作と計測箇所を決めて [CPU 計測](../.agents/skills/mdharbordev-profiling/SKILL.md) で実測する。通常の検証ではトレースを収録しない。

## 編集操作と表示

- 見たまま編集を中心に、Markdown 原文、外部エディタでの可読性、Undo、文書とアセットの参照の往復を守る。
- 入力・フォーカス・IME は Slate 標準の処理を優先する。既存の入力操作と独自ウィジェットを維持し、プラグインの共通部品とテーマを使う。
- UI 原文は英語。表示文言を変えるときは [翻訳手順](../.agents/skills/mdharbordev-localization/SKILL.md) に従い、翻訳表の全言語を更新してコンパイルと照合を行う。
- サンプルの 3D 表現はカメラ、ライティング、動き、シルエットを考慮し、プレイ中に対象を判別できるようにする。

## 試験コード

受け入れ条件から、修正前に失敗する最小の再現例と正常例を作る。前提条件、入力、期待値、失敗理由を明記する。例えば保存を拒否する試験では、拒否の結果と、変更されずに残るべき元の内容を確認する。試験を通すために製品の契約や期待値を変えない。

準備・操作・検証・後処理を空行で区切る。共有データや固定待ちを避け、自分の一時資材だけを失敗時にも解放する。同じ結果を短時間で確認できる入力を選ぶ。実時間や実描画そのものが契約に含まれる試験は維持する。

## 文字コードと PowerShell

ソースは UTF-8。既存ファイルの BOM と `.gitattributes` の改行指定に注意する。配布スクリプトは Windows PowerShell 5.1 で確認し、日本語を直接書く場合は先頭 BOM の扱いも確かめる。表示が崩れた場合は [文字化けの切り分け](../.agents/skills/mdharbordev-mojibake-guard/SKILL.md) に従い、表示と保存済みのバイト列を区別する。
