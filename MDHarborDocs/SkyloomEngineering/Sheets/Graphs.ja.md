# Blueprint ｜ グラフと部品のつながり

[造形の仕様](mdharbor-sheet:Skyloom/parts-ja) · [パルスの伝播](mdharbor-sheet:SkyloomEngineering/activation-ja) · [アセット生成](mdharbor-sheet:SkyloomEngineering/assets-ja)

[花の点灯イベント](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/OnSignalChanged) <!-- mdharbor:card -->

## 花の輪が止まるとき

1. [BP_Beacon](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon) の Event Graph を開く。イベントの [Active ピン](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/OnSignalChanged/parameter/bActive) が Branch の Condition、白い実行線が実行入力につながることを確認。
2. True の [SetOrbitSpeed()](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/SetOrbitSpeed) は [毎秒の角度](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/SetOrbitSpeed/parameter/DegreesPerSecond) に 168、False は 70 を渡す。[ネイティブの回転速度](ueasset:/Script/MDHarborSample.RelayDevice#property/OrbitSpeed) が変わる。
3. 点灯と再挑戦を続けて試す。数値だけ変わるときは Orbit コンポーネントの `Skyloom_Spin` タグと [VisualRoot](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#property/VisualRoot) への親子付けを調べる。

~~~mermaid
flowchart LR
  E[On Signal Changed] --> Q{Active?}
  Q -->|True| A[168 deg/s]
  Q -->|False| B[70 deg/s]
  A --> C[Orbit]
  B --> C
~~~

## 風車を比較対象にする

[BP_Windmill](ueasset:/Game/Skyloom/Blueprints/BP_Windmill.BP_Windmill) は毎フレーム Event Tick から [TurnBlades()](ueasset:/Game/Skyloom/Blueprints/BP_Windmill.BP_Windmill#function/TurnBlades) に [経過秒](ueasset:/Game/Skyloom/Blueprints/BP_Windmill.BP_Windmill#function/TurnBlades/parameter/DeltaSeconds) を渡す。[角速度](ueasset:/Script/MDHarborSample.RelayWindmill#property/DegreesPerSecond) を掛けて [羽根](ueasset:/Script/MDHarborSample.RelayWindmill#property/Blades) のローカル X 軸に回転を加える。[塔](ueasset:/Script/MDHarborSample.RelayWindmill#property/Tower) は固定。花と異なり、Tick から呼ぶ線と秒数を渡す線の両方が必要になる。

## 差し替え時に残すタグ

| 親 | 通常 | 切り替え |
| --- | --- | --- |
| [BP_Courier](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier) | CeramicShell、Lights、SeedRotor（`Skyloom_Spin`） | JetTrail は `Skyloom_Dash`、Broadcast は `Skyloom_Pulse` |
| 花 | Lotus、Orbit（`Skyloom_Spin`）、Waiting | Online |
| [BP_Sentinel](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel) | Shell、Threat | Resting |
| [BP_SunGate](ueasset:/Game/Skyloom/Blueprints/BP_SunGate.BP_SunGate) | Frame、Closed | Passage |

下3行は切り替え前に `Skyloom_Off`、切り替え後に `Skyloom_On` を使う。常設の部品はどちらにも含めない。見た目を足す場合も部品のコリジョンは NoCollision とする。

<details>
<summary>再生成のときだけ接続が消える</summary>

`SkyloomBlueprints.cpp` では K2 のノード生成後にピン名を検索する。スキーマの `TryCreateConnection` の結果と Blueprint のコンパイル結果を別々に確認する。グラフ手直し後に生成ツールだけを実行して既存の図を上書きする経路はない。

</details>

### 差し替え元のメッシュを開く

- 機体の [ランプ](ueasset:/Game/Skyloom/Meshes/SM_CourierLamps.SM_CourierLamps) は外殻と同じ移動をさせる。単体の回転はローターだけ。
- [花の台座](ueasset:/Game/Skyloom/Meshes/SM_LotusPost.SM_LotusPost) に [軌道](ueasset:/Game/Skyloom/Meshes/SM_Orbit.SM_Orbit) を残したまま、[待機中の結晶](ueasset:/Game/Skyloom/Meshes/SM_LotusIdle.SM_LotusIdle) と [点灯中の光柱](ueasset:/Game/Skyloom/Meshes/SM_LotusLit.SM_LotusLit) を切り替える。
- [見張りの本体](ueasset:/Game/Skyloom/Meshes/SM_Sentry.SM_Sentry) は見せ続け、[警戒中の棘](ueasset:/Game/Skyloom/Meshes/SM_SentryThreat.SM_SentryThreat) と [停止時の輪](ueasset:/Game/Skyloom/Meshes/SM_SentryRest.SM_SentryRest) を同時に見せない。
- [出口の枠](ueasset:/Game/Skyloom/Meshes/SM_SunGate.SM_SunGate) が隠れずに [開門の輪](ueasset:/Game/Skyloom/Meshes/SM_GateOpen.SM_GateOpen) に替わることを確認する。
- [塔](ueasset:/Game/Skyloom/Meshes/SM_Windmill.SM_Windmill) の軸受けと [羽根](ueasset:/Game/Skyloom/Meshes/SM_MillSails.SM_MillSails) の回転中心が一致するか、横から確認する。
