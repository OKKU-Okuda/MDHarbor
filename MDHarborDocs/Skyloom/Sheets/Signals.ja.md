# 進行仕様 ｜ 一発で何が起きるか

[操作と移動](mdharbor-sheet:Skyloom/controls-ja) · [見張りの行動](mdharbor-sheet:Skyloom/encounters-ja) · [実装の順序](mdharbor-sheet:SkyloomEngineering/activation-ja)

`SIG-01`　パルスは押した瞬間の足元を基準に判定する。輪は結果を伝える演出であり、広がる途中で追いついた相手には届かない。ジャンプ中でも発射できる。

## 判定の順番

1. プレイ中でパルスが満充電なら、ゲージを空にして輪を出す。外れても再充電まで [0.65 秒](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/PulseCooldown)。
2. 水平距離が [400 cm 以内](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/PulseRadius)、足元の高さの差が 250 cm 以内にあるすべての花と見張りへ信号を送る。対象ごとに距離を判定し、間の障害物は調べない。
    1. 消灯中の[花](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon)は点灯し、上に光柱が伸びる。同じ花の二度目は数えない。
    2. [見張り](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel)は [3 秒](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/StunDuration)停止する。狙い中か突進中ならカウンターも成立。
3. すべて点灯すると[ゲート](ueasset:/Game/Skyloom/Blueprints/BP_SunGate.BP_SunGate)が開き、距離マーカーが出口へ移る。追加のボタン操作は不要。

<img src="../Attachments/Broadcast.png" alt="手前の輪は発射地点に残る。左の花から光柱が伸び、低く沈んだ見張りの頭上に水色の輪が浮かぶ。" width="100%" data-mdharbor-size="fill" />

## 境界の例

<!-- mdharbor-table: width=100 fill=4 columns=90,120,120,260 cell-align=A2:center,A3:center,A4:center,A5:center -->
| ケース | 水平 | 高さ差 | 結果 |
| :---: | ---: | ---: | :--- |
| A | 400 cm | 250 cm | 花と見張りの両方に届く |
| B | 401 cm | 0 cm | 届かない |
| C | 10 cm | 251 cm | 届かない |
| D | 0 cm | 0 cm | 再充電中の入力なら何も変化しない |

`SIG-02`　出口は点灯数が総数に達し、かつ総数が1以上のときに開く。開いた状態で水平距離が [160 cm](ueasset:/Game/Skyloom/Blueprints/BP_SunGate.BP_SunGate#property/FinishRadius) 以内、高さ差が 250 cm 以内なら成功。閉じている間に水平340 cm以内、高さ差250 cm以内まで近づくと、緊急の案内がない限り残りの花の点灯を促す。

<details>
<summary>仕様変更時の落とし穴</summary>

近くの花を表示する条件と実際に点灯する条件を一緒に変更する。表示距離はメートルに丸めるため、4 m と出ても射程外の場合がある。操作の案内とゲージを優先する。
</details>

[点灯と消灯を切り替える入力ピン](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/OnSignalChanged/parameter/bActive) <!-- mdharbor:card -->

### 実装との照合

[発射処理](ueasset:/Script/MDHarborSample.RelayRunner#function/Pulse)から [花の点灯](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon#function/ActivateBeacon)と [停止命令](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#function/Stun)をたどる。「判定の順番」にある停止時間のリンクから `DA_RelayTuning` を開き、`StunDuration` を確認する。この値を受け取るのが [Seconds 入力ピン](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#function/Stun/parameter/Seconds)。
