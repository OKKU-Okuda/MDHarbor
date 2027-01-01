# バランス台帳 ｜ 一つの変更から波及先を読む

[操作と移動](mdharbor-sheet:Skyloom/controls-ja) · [試遊設計](mdharbor-sheet:Skyloom/playtest-ja) · [レビューを練習する](mdharbor-sheet:Workshop/workshop-ja)

**基準**　[配達ロボに設定したプリセット](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#property/Tuning)は [DA_RelayTuning](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning)。型は [URelayTuning](ueasset:/Script/MDHarborSample.RelayTuning)。表の標準値はこのコースの比較用とし、変更案の数値とは区別する。個々の見張りの調整は[見張りの行動](mdharbor-sheet:Skyloom/encounters-ja)を参照。

## 移動と行動

| 項目 | 標準値 | 比較の観点 |
| --- | ---: | --- |
| [RunSpeed](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/RunSpeed) | 650 cm/s | 上げると最初の予告から接触までが短くなる |
| [JumpSpeed](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/JumpSpeed) | 740 cm/s | 低いと見張りを飛び越せる時間が減る |
| [DashDistance](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/DashDistance) | 380 cm | 坂を下りた後、反対側の縁まで何歩残るか |
| [DashDuration](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/DashDuration) | 0.18 s | 接触を防ぐ長さと瞬間的な速度が一緒に変わる。落下は防げない |
| [DashCooldown](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/DashCooldown) | 1.25 s | 長くするほどカウンターの回復価値が上がる |
| [PulseRadius](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/PulseRadius) | 400 cm | 1発で花と見張りを捉えられる領域 |
| [PulseCooldown](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/PulseCooldown) | 0.65 s | 空振り後、次の接触までに撃ち直せるか |
| [StunDuration](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/StunDuration) | 3.0 s | 庭に入るときと引き返すときで敵の状態が変わるか |

クールダウンは発動時から数える。ダッシュの通常回復には設定した時間と継続時間の長い方がかかる。カウンター成功でこの待ち時間を飛ばせる。

## リスクと目標

| 項目 | 標準値 | 変更後に見る場所 |
| --- | ---: | --- |
| [MaxHearts](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/MaxHearts) | 3 | 左上に表示する枠の数 |
| [Invulnerability](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/Invulnerability) | 1.5 s | 被弾・落下・再挑戦後、再び接触ダメージを受けるまで |
| [FallZ](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/FallZ) | −480 cm | 縁を越えてから復帰まで |
| [ParTime](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/ParTime) | 24.0 s | クリア時の速達評価、再挑戦時の目標 |
| [CounterGoal](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/CounterGoal) | 2 | 結果に表示する分母と評価条件 |

<details open>
<summary>設計メモ　パルス半径を広げると何が変わるか</summary>

坂を真っすぐ毎秒650 cmで走り、西の花へ向かう。半径を400 cmから550 cmに広げると、理論上は片道150 cm、往復約0.46秒短くなる。助走、勾配、折り返しの減速は含まない。先に見張りを止めてカウンター機会が減る可能性もある。
</details>

:::note warn
比較は作業用コピーで1項目ずつ。試行を変える前にプレイを終了し、自己ベストを分ける。記録欄には実測か計算値かも書く。
:::
