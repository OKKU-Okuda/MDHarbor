# 操作設計 ｜ 曲がるのはロボだけ

[ゲーム概要](mdharbor-sheet:Skyloom/play-ja) · [移動の実装](mdharbor-sheet:SkyloomEngineering/motion-ja) · [落下したとき](mdharbor-sheet:Skyloom/recovery-ja)

**ねらい**　画面上の行きたい方向と入力を一致させる。庭から方位盤へ戻るとき、歩いている方向に合わせてカメラが反転すると道を覚えにくい。左右の庭を直線で結べる視点を保つ。

<!-- mdharbor-table: width=100 fill=2 columns=104,180,166,220 first-row-header=true first-column-header=true -->
| 行動 | キーボード／マウス | ゲームパッド | 入力の扱い |
| :--- | :--- | :--- | :--- |
| 走る | WASD または矢印 | 左スティック | 上が奥、右が右。斜め移動可 |
| 跳ぶ | Space | フェイスボタン下 | 押すとジャンプ、離すと入力解除 |
| [ダッシュ](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/Dash) | 左右どちらかの Shift | フェイスボタン右 | 押した時点の水平入力を優先 |
| [パルス](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/Pulse) | E または左クリック | フェイスボタン左 | 足元から全方向。照準操作は不要 |
| [やり直す](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/ResetRun) | R | フェイスボタン上 | 走行中も結果表示中も有効 |

画面の操作欄はキーボードとマウスの表記で固定。ゲームパッドでは上表の対応ボタンを使う。

## ダッシュを切る場所

通常走行の上限は毎秒 [650 cm](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/RunSpeed)。ダッシュは開けた平地で [0.18 秒](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/DashDuration)かけて約 [380 cm](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/DashDistance) 進む。入力がなければ直前の移動入力、次にロボの向きを使う。

- **橋の中央**　前入力と同時に使うと直線を短縮できる。ダッシュは壁で止まり、縁では落ちる。
- **空中**　上昇と下降は続く。ジャンプの高さをダッシュで取り戻せない。
- **突進の直前**　すり抜ければ接触を防げる。パルスを温存して次の花に使いたい場合に有効。

:::note info
ダッシュ中にカウンターを決めると、ゲージはすぐ満タンになる。今のダッシュが終わってからもう一度押す。押しっぱなしによる連続発動や予約はない。
:::

### 操作テスト

- [ ] 左の庭で立ち止まり、右入力だけで中央へ戻れる。
- [ ] 方位盤で横入力とダッシュを重ね、ロボが前を向いていても横に出る。
- [ ] クリア後に移動・ジャンプ・パルスを押しても記録が変わらない。

[パルスの届く範囲](mdharbor-sheet:Skyloom/signals-ja)
