# 信号処理 ｜ 入力からゲート更新まで

[構成と起動](mdharbor-sheet:SkyloomEngineering/overview-ja) · [進行仕様](mdharbor-sheet:Skyloom/signals-ja) · [Blueprint 側の演出](mdharbor-sheet:SkyloomEngineering/graphs-ja)

`RelayCourse.cpp` の [Pulse()](ueasset:/Script/MDHarborSample.RelayRunner#function/Pulse) が判定の入口。対象は `DiscoverCourse` で集めたワールド内の弱参照。通常は1枚の非ストリーミングマップを想定し、開始時と再挑戦時に列挙する。実行中に追加したポストは次の再挑戦で拾う。破棄済みの対象は飛ばす。

## 1回の呼び出し

~~~mermaid
sequenceDiagram
    participant R as Runner
    participant B as Beacon
    participant S as Sentinel
    participant G as Gate
    R->>B: ActivateBeacon
    B-->>R: changed
    R->>S: CanCounter
    R->>S: Stun
    R->>G: SetOpen
~~~

1. 開始前・完走後・未充電なら無処理。足元と半径を確定し、ゲージと演出値を更新する。
2. 到達した [ARelayBeacon](ueasset:/Script/MDHarborSample.RelayBeacon) ごとに [ActivateBeacon()](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/ActivateBeacon) を呼ぶ。[戻り値](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/ActivateBeacon/parameter/ReturnValue)が真ならその花は今回初めて点灯。`bLitThisPulse` に論理和で集約し、複数の花でも後続の偽で失わない。
3. [迎撃可能か](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#function/CanCounter)を記録して [Stun()](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#function/Stun) を呼ぶ。[Seconds](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#function/Stun/parameter/Seconds) には [StunDuration](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/StunDuration) を渡す。今回停止した攻撃だけを加算し、ダッシュを満充電にする。
4. `UpdateObjectives` は生存している花を数え直す。総数が正かつ全点灯なら [ARelayGate](ueasset:/Script/MDHarborSample.RelayGate) の `SetOpen` を呼んで開く。未達なら閉じる。

## マーカーとの整合

`IsInReach` は水平距離の二乗と高さ差を比較する。案内と判定で同じ関数を使う。標準の [PulseRadius](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/PulseRadius) は400 cm、高さの許容差は250 cm。目標選択の距離は水平のみ。描画点は対象より210 cm上にずらし、距離表示は足元間のcmを100で割る。出口付近の案内は340 cmと[ゴール半径](ueasset:/Game/Skyloom/Blueprints/BP_SunGate.BP_SunGate#property/FinishRadius)の大きい方を使う。

<details>
<summary>空振り後に成功メッセージが出たら</summary>

すでに1基点灯した状態で、その場に戻ってもう一度撃つ。総点灯数が正でも今回増えていないなら成功案内を出さない。`Gameplay.Counter` の再発射ケースと、HUD の `OnlineHint` 条件を併せて確認する。
</details>

[停止と迎撃の境界](mdharbor-sheet:SkyloomEngineering/brain-ja)
