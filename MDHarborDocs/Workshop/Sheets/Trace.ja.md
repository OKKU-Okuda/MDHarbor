# 不具合の切り分け ｜ 同じパルスで結果が違う

[前の演習](mdharbor-sheet:Workshop/workshop-ja) · [見張りの行動](mdharbor-sheet:Skyloom/encounters-ja) · [AI の実装](mdharbor-sheet:SkyloomEngineering/brain-ja) · [回帰試験](mdharbor-sheet:SkyloomEngineering/tests-ja)

<p align="center"><span style="color:#089883;font-size:130%">観察 → 仮説 → 再現 → 判定</span></p>

> **練習用の報告**　花を光らせてロボも止めた。ダッシュが戻る時と戻らない時がある。戻らない時も成功したように見える。

まず ~~カウンターのバグ~~ を *ダッシュが回復しない条件* と書き換えて、見る場所を決める。ここから先は実測結果を埋めるための手順。

## 1　同じ場所で操作を分ける

西の着地点で [同じ見張り](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel) に近づく。各回の直前にダッシュを使い、水色のゲージに空きがある状態を作る。1回ごとに R でやり直す。測る距離は見張りまで。花の距離マーカーとは違う。

1. A は敵がロックする前にダッシュで接近し、ダッシュ中に撃つ。見張りとの距離が400 cm以内か、まだ巡回中かを確認する。
2. B はダッシュが終わってから狙わせる。「今パルスを撃ってカウンター！」を合図に撃つ。
3. C は相手から400 cmを超え560 cm以内で止まり、回避案内が出た時点で撃つ。撃った直後は突進を横にかわす。

<!-- mdharbor-table: width=100 fill=3 columns=88,162,225,118 heights=34,44,44,44 -->
| ケース | パルスを撃つ瞬間 | 期待値 | 観察 |
| --- | --- | --- | --- |
| A | 巡回中・射程内 | 止まる。加点なし | 未記入 |
| B | 狙い中・射程内 | 1回加点し、ダッシュ全快 | 未記入 |
| C | 狙い中・射程外 | 狙いを続けて突進。加点なし | 未記入 |

## 2　実装と照合する

PIE で C++ デバッガを使い、`RelayCourse.cpp` の `ARelayRunner::Pulse` にブレークポイントを置く。リンクで型や引数を確認し、実行中の値はデバッガで読む。

- [半径](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/PulseRadius) と両者の位置を比べる。花と敵は別に判定する。
- [行動](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/Action)を示す `Sentinel->Action` と、[迎撃できるか](ueasset:/Script/MDHarborSample.RelaySentinel#function/CanCounter/parameter/ReturnValue)を記録した `bWasAttacking` は、[停止](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#function/Stun)を呼ぶ行で読む。射程外の C ではこの見張りの停止処理を通らない。
- 末尾の `UpdateObjectives()` を呼ぶ行で、[走行状態](ueasset:/Script/MDHarborSample.RelayRunner#function/GetRunView/parameter/ReturnValue)の元になる `State.Counters` と `State.DashReady` を読む。値が正しい場合は [充電バー](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#property/DashCharge) と [表示処理](mdharbor-sheet:SkyloomEngineering/screen-ja) を確認する。

<details>
<summary>判定を開く</summary>

即座にダッシュが全快するのは B だけ。A は攻撃前の停止、C は射程外で、どちらも通常の再充電が続く。C では狙いを定めるために見張りが一時静止する。発射直後から突進が終わるまでは頭上に水色の輪が出ず、破線に沿って突進する。帰還中はパルスを外していても輪が出る。B で回数が増えてもバーが戻らなければ、録画の時点、値、画面の順に記録する。

</details>

## 3　証拠を残す

<table>
<tr><th>画面の例</th><th>レビューに残す情報</th></tr>
<tr><td><img src="../Attachments/editor-example.png" alt="チェック欄に書き込む例" width="180" /></td><td>プレイ言語・島・ケース・時刻<br>点灯数・迎撃数・ゲージ<br>期待との差と再現率</td></tr>
</table>

再現直後に `Ctrl+Shift+P` を開く。本文中の関数を押して詳細を見たあと、編集中の表がそのままか確認する。再現した条件だけを [試遊記録](mdharbor-sheet:Skyloom/playtest-ja) に反映する。
