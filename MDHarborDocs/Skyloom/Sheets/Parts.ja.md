# 造形仕様 ｜ 遠くから分かる状態変化

[画面設計](mdharbor-sheet:Skyloom/hud-ja) · [グラフの読み方](mdharbor-sheet:SkyloomEngineering/graphs-ja) · [アセット生成](mdharbor-sheet:SkyloomEngineering/assets-ja)

白い配達ロボと赤い甲虫、金色の花、丸いゲートの4つを走りながら見分ける。機体の小さな動きは遊び心を足し、長い光柱や交差した光は遠くの状態を示す。

## 配達ロボ

[BP_RelayGameMode](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode) が [BP_Courier](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier) を出す。親の [ARelayRunner](ueasset:/Script/MDHarborSample.RelayRunner) で当たり判定と見た目を分ける。[白い外殻](ueasset:/Game/Skyloom/Meshes/SM_Courier.SM_Courier)を基準に、頭の葉を回し、ダッシュ時に噴射を伸ばす。回転や左右の揺れで世界の上下は変えない。

| 部品 | 通常 | 変化と意図 |
| --- | --- | --- |
| [葉のローター](ueasset:/Game/Skyloom/Meshes/SM_SeedRotor.SM_SeedRotor) | 毎秒300度 | ダッシュ中は毎秒900度。加速が分かる |
| [ジェット](ueasset:/Game/Skyloom/Meshes/SM_Jet.SM_Jet) | 非表示 | ダッシュで現れ、終了と同時に消える |
| [パルスの輪](ueasset:/Game/Skyloom/Meshes/SM_SignalWave.SM_SignalWave) | 非表示 | 発射地点に残り、0.35秒で外へ広がる |
| [発光材](ueasset:/Game/Skyloom/Materials/M_Firefly.M_Firefly) | ランプの色を保つ | 空に重なっても輪郭を拾えるようにする |

## 花とゲートの切り替え

1. [BP_Beacon](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon) が信号を受けて [点灯済み](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#property/bLit) になる。[状態変更イベント](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/OnSignalChanged)の [Active ピン](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/OnSignalChanged/parameter/bActive)を確認する。
2. [軌道の速度設定](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/SetOrbitSpeed)に渡す [毎秒の角度](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/SetOrbitSpeed/parameter/DegreesPerSecond)は待機中70度、点灯中168度。[実行時の速度](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#property/OrbitSpeed)が合い、光柱が残ること。
3. [開門](ueasset:/Game/Skyloom/Blueprints/BP_SunGate.BP_SunGate#property/bOpen)時は[交差光](ueasset:/Game/Skyloom/Meshes/SM_GateLocked.SM_GateLocked)が消えて通路が見え、アーチが軽く膨らむ。目的地が画面の端でも音を待たずに変化を読めるようにする。

## 背景が語る風向き

[BP_Windmill](ueasset:/Game/Skyloom/Blueprints/BP_Windmill.BP_Windmill) の [羽根を回す関数](ueasset:/Game/Skyloom/Blueprints/BP_Windmill.BP_Windmill#function/TurnBlades)は [フレーム秒数](ueasset:/Game/Skyloom/Blueprints/BP_Windmill.BP_Windmill#function/TurnBlades/parameter/DeltaSeconds)と [回転速度](ueasset:/Game/Skyloom/Blueprints/BP_Windmill.BP_Windmill#property/DegreesPerSecond)を使う。西は毎秒24度、東は31度。左右で同じ位相を繰り返さない。風車は目印であり、乗れる足場には使わない。

[照明と遠景を確認する](mdharbor-sheet:SkyloomEngineering/scene-ja)
