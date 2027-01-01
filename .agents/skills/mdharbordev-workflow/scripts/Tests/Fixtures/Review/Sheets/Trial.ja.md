# パルスの射程を比べる

橋の中央に立つ。

| 比較項目 | 試す値 | 観察すること |
| :--- | ---: | :--- |
| パルスの半径 | 400 cm | 坂の手前から花が灯るか |
| ダッシュの距離 | 380 cm | 同じ位置から踏み切れるか |
| 移動速度 | 650 cm/s | 見張りをかわせるか |

## 調整データ

[パルスの半径](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/PulseRadius) <!-- mdharbor:card -->

[配達ロボのパルス](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/Pulse)で花を灯し、[点灯イベント](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/OnSignalChanged)で輪の回転が速くなることを確かめる。

- [x] 変更前の射程を記録する
- [ ] 同じ場所から2回試す
- [ ] 試遊後は元の値に戻す

[試遊チェックへ](mdharbor-sheet:Review/check-ja)
