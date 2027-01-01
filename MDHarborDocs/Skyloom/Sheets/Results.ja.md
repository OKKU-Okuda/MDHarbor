# リザルト ｜ クリア後にもう一周を誘う

[ゲーム概要](mdharbor-sheet:Skyloom/play-ja) · [見張りの行動](mdharbor-sheet:Skyloom/encounters-ja) · [計算と記録](mdharbor-sheet:SkyloomEngineering/scoring-ja)

成功条件は3基すべての点灯とゲート到達。<mark>ランクの条件を落としてもゴールできる。</mark> まず走り切り、結果を見て改善点を一つだけ選ぶ。

## 独立した三つの評価

| マーク | 条件 | 伸ばし方 |
| --- | --- | --- |
| 無傷 | 残りハートが初期値と一致 | 落下と接触を両方防ぐ。坂の端での切り返しに注意 |
| 速達 | 記録が [00:24.0](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/ParTime) 以下 | 花の中心に着く前に点灯し、最短で引き返す |
| 迎撃 | カウンター [2 回](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/CounterGoal) 以上 | 予兆を待ち、花と同時に見張りを止める |

<table>
<tr><th>達成数</th><td align="center">0</td><td align="center">1</td><td align="center">2</td><td align="center">3</td></tr>
<tr><th>評価</th><td align="center">C</td><td align="center">B</td><td align="center">A</td><td align="center" bgcolor="#196450"><strong>S</strong></td></tr>
</table>

[ゲート通過時の結果パネル](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#property/FinishPanel)

時計と判定はともに 0.1 秒単位で切り捨てる。`00:24.09` は `00:24.0` で速達を達成。`00:24.1` では届かない。[^start]

## カウンターの数え方

- パルスが当たった瞬間に、狙い中・突進中の見張りが停止すると1回。1発で2体止めれば2回。
- 巡回中に先制して止めるのも安全だが、加点とダッシュ回復はない。停止時間を延ばすだけの連射も同じ。
- 再び狙ってきた同じ個体はもう一度数えられる。待つ時間も記録に含まれる。

## 記録の扱い

結果画面で今回の時間とプレイ中の自己ベストを別々に表示する。自己ベストはランクにかかわらず最短の表示時間。初回完走は必ず更新。同じ表示時間は更新扱いにしない。[再挑戦](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/ResetRun)でも残り、プレイを終了すると消える。

## 読み方の例

<img src="../Attachments/Finish.ja.png" alt="ランク S、ベスト更新 00:14.9、被弾 0、カウンター 4/2、目標 00:24.0" width="100%" data-mdharbor-size="fill" />

**4/2 は成功数 / 目標数。** 「被弾」には落下で失ったハートも含む。 分母の 2 はSランクに必要な回数で、成功数には上限を設けない。この例は見張りを4回止め、無傷で目標より9.1秒早く通過したのでSランクになる。

[^start]: タイマーはプレイ開始時から進む。最初の移動入力や最初の点灯を待たない。
