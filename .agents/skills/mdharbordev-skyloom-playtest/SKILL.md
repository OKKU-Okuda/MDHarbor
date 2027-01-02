---
name: mdharbordev-skyloom-playtest
description: Skyloom Relay のゲーム性、追跡 AI、移動、HUD、難度調整、チェックポイントやリトライを検証する。実装と調整値、プレイ試験、日英の仕様書と実アセットの整合性を保つ。
---

# 一周のプレイから変更点を評価する

`Source/MDHarborSample/` の実行コード、`Source/MDHarborSampleTests/` の自動プレイとゲーム試験、`Source/MDHarborSampleEditor/` のアセット試験を分ける。[コーディング規約](../../../Docs/CodingStandards.md) と [検証手順](../../../Docs/Verification-ja.md) を読む。ゲーム機能にエディタプラグインへの依存を加えない。既存マップや Blueprint を検証のために再生成しない。

## 比較するプレイ

- 初見の移動経路と、左右の順番を変えた経路を比べる。次の目的、どこから攻撃されるか、成功・被弾理由、失敗から復帰する方法を操作中に判別できるかを見る。
- AI は視界遮蔽、発見距離の境界、目標の移動予測、狙いの固定、突進後の隙、巡回への復帰を時系列で確認する。見た目の予告と実際の判定の開始・終了を同じ時刻で比較する。
- カウンターの直前・直後、落下、連続接触、リトライ直後、最後の目標とゴールが同時のケースを確認する。入力可能な時間、無敵、スコア、ベストタイム、画面表示のリセットを分けて扱う。
- 調整値は C++ の既定値と配置済みアセットの上書きを照合する。数値を変えたら同じ経路と同じ条件で結果を比較し、破綻したルートをテストから除外しない。

## 確認と記録

テストスクリプトは `$test = './.agents/skills/mdharbordev-workflow/scripts/Test-Skyloom.ps1'`。まず `& $test -Changed -PlanOnly` で影響する経路と起動数を確認する。未保存の作業を保護して対象エディタを通常終了し、目的に合う検証を選ぶ。

- 移動、AI、採点は `& $test -Suite Gameplay`。描画を省き一時ワールドの10件を確認する。特定の回帰は `& $test -Tests MDHarborSample.Gameplay.GuardSight,MDHarborSample.Gameplay.Counter` のように1回の起動へまとめる。個別指定でも Gameplay のみなら描画を省き、HUD などを含めた場合は描画を有効にする。
- HUD・翻訳は `-Suite UI`、アセット・仕様書は `-Suite Content`、保存されたコースの操作だけを再確認するときは `-Suite Play -Culture ja`。ビルド済みなら `-SkipBuild` を使う。
- ゲームの挙動変更では、差分の計画に含まれる自動試験とプレイをまとめて実行する。比較用の画像が必要なときだけ `-Capture` を付ける。公開前は `-Suite Full` を使う。標準操作の成否に加え、想定外の簡単な通過方法や回避不能条件を探す。自動プレイだけで面白さを断定しない。

`MDHarborDocs/Skyloom/spec.json` から関連シートを特定し、企画向けには予告、選択肢、成功・失敗条件、調整意図を書く。技術向けにはクラス、設定の優先順位、状態遷移、再現テストを示す。実在する UE 参照を使い、起動中の対象で `Test-SkyloomLinks.ps1` を実行して言語別の往復を確認する。
