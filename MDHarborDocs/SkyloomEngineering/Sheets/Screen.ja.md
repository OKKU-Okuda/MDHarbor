# HUD 実装 ｜ 座標と更新頻度を分離する

[画面仕様](mdharbor-sheet:Skyloom/hud-ja) · [翻訳](mdharbor-sheet:SkyloomEngineering/locale-ja) · [回帰試験](mdharbor-sheet:SkyloomEngineering/tests-ja)

[Update Run の View ピン](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#function/UpdateRun/parameter/View) <!-- mdharbor:card -->

## スナップショットを渡す側

[ARelayPlayerController](ueasset:/Script/MDHarborSample.RelayPlayerController) はローカルプレイヤーがいるときだけ画面を作り、`PlayerTick` で [GetRunView()](ueasset:/Script/MDHarborSample.RelayRunner#function/GetRunView) を呼ぶ。返された値を [UpdateRun()](ueasset:/Script/MDHarborSample.RelayHUDWidget#function/UpdateRun) に渡す。`EndPlay` で親から外す。テスト用の空マップでは画面を生成できなくても進行する。

## 同じ値を何度も描き直さない

| 同期対象 | キャッシュ | 変更時の表示 |
| --- | --- | --- |
| 時計 | `LastTenths` | [時計](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#property/RunClock)と[クリア時間](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#property/FinishTime)を同じ文字列にする |
| 目的 | `LastLit`、`LastTotal` | [個数](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#property/BeaconCount)と[目的文](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#property/RouteGoal)を切り替える |
| 充電 | ProgressBar の現在値 | [ダッシュ](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#property/DashCharge)と[パルス](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#property/PulseCharge)を0～1に制限 |
| 案内 | `LastHint` | 対象なしでキーを消す。動的な目標は表示時に整形 |
| 結果 | `bResultShown` | `FinishBanner` と `TrialSummary` を完走時に一度だけ整形 |

`NativeOnInitialized` は保存済みの `FinishStack` に `TrialSummary` がない場合だけ、`FinishTime` の下へ追加する。実行中インスタンスに閉じ、元の WBP を保存し直さない。デザイナー側で同名のテキストを用意した場合はそちらを使う。

## 2種類の投影

- **目標**　`ProjectWorldLocationToWidgetPosition` のプレイヤー相対座標を使う。[マーカー](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#property/TargetPanel)はアンカーも配置も中央。投影点を上に32ずらし、上下154、左右80の余白を持つ矩形の外側なら、中央からの線との交点へ寄せる。カメラ後方はヨーだけを使った相対方向から求める。
- **攻撃予告**　複数の攻撃があれば水平方向で最も近い見張りを選ぶ。始点と終点をそれぞれ18 cm上にずらして投影。両方投影できれば `NativePaint` が破線と菱形を重ねる。菱形の半径は32から12へ縮む。非表示に戻るフレームにも描画を無効化して線の残像を消す。

### ハートだけがずれるとき

[ハートの更新](ueasset:/Script/MDHarborSample.RelayGlyph#function/SetVitality)の [残数](ueasset:/Script/MDHarborSample.RelayGlyph#function/SetVitality/parameter/Remaining)と [最大数](ueasset:/Script/MDHarborSample.RelayGlyph#function/SetVitality/parameter/Maximum)を比較する。上限を変えた直後は図形の描画だけでなく必要な横幅も変わる。Slate の ComputeDesiredSize と描画時の枠数を揃える。
