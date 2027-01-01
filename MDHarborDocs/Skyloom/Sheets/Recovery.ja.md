# 被弾と復帰 ｜ 落下しても学んだ地点へ

[操作と移動](mdharbor-sheet:Skyloom/controls-ja) · [見張りの行動](mdharbor-sheet:Skyloom/encounters-ja) · [初期化の範囲](mdharbor-sheet:SkyloomEngineering/scoring-ja)

途中の失敗で操作を止める時間を短くする。残りハートがあるうちは、<u>点灯した花と記録中の時間を維持する</u>。ハートは初期 [3 個](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/MaxHearts)。1回の接触か落下で1個減る。

## 接触したとき

- 足元と見張りの基準面の差が **132 cm 未満**、水平距離が [112 cm 以内](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/ContactRadius)で被弾。ジャンプで越すなら、頂点が見張りの上に重なるよう手前で跳ぶ。
- 当たると外側と上方へ弾かれ、ハート表示と機体が揺れる。[1.5 秒](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/Invulnerability)の保護中、別の見張りにも連続で削られない。
- ダッシュ中、停止中の見張りへの接触、帰還中の見張りへの接触は安全。充電中のゲージだけでは無敵にならない。

## 床から離れたとき

1. コースの床で速度が水平で毎秒60 cm以下のまま0.35秒立つと、その位置と向きが復帰候補になる。
    - 空中、ダッシュ中、被弾直後は更新しない。
    - 一度も条件を満たさずに落ちたら、スタート位置へ戻る。
2. 機体の中心が [Z = −480 cm](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/FallZ) より低くなると落下。ジャンプとダッシュの勢いを切り、記録した足場へ戻す。
3. 最後のハートを失った場合は全体をやり直す。見張りと花は開始状態、時計はゼロ。記録済みの自己ベストは残す。

:::note alert
接触への保護は被弾・落下・再挑戦の直後から1.5秒。保護中でも落下によるハート消費はある。縁のすぐ近くで被弾したときは、復帰後すぐに横方向の入力を離して足場を確認する。
:::

### 境界確認

| 条件 | 期待 |
| --- | --- |
| 落下前に花を2基点灯、残り2個 | 復帰後も2基点灯、残り1個 |
| 見張りの上で高さ差がちょうど132 cm | 接触ダメージなし |
| 残り1個で落下 | 最初の島で新しい試行 |
| 結果表示後に[再挑戦](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/ResetRun) | 全快し、自己ベストに挑める |

[被弾と最高評価の関係](mdharbor-sheet:Skyloom/results-ja)
