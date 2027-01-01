# 記録と再挑戦 ｜ 一度だけ確定させる値

[評価仕様](mdharbor-sheet:Skyloom/results-ja) · [被弾仕様](mdharbor-sheet:Skyloom/recovery-ja) · [HUD の実装](mdharbor-sheet:SkyloomEngineering/screen-ja)

[ランのスナップショット](ueasset:/Script/MDHarborSample.RelayRunner#function/GetRunView/parameter/ReturnValue)

`FRelayRunView` はプレイヤーの動作を決めるデータと表示の共通境界。画面からキャラクターの生ポインターやコース配列をたどる必要がない。`State` はキャラクターが保持し、表示側には値で渡す。

## 初期化の範囲

| 対象 | 接触 | 落下 | 再挑戦 | 新しいプレイ |
| --- | --- | --- | --- | --- |
| 位置 | ノックバック | 最後の安全姿勢 | 生成姿勢 | 生成姿勢 |
| ハート | −1 | −1 | 満タン | 満タン |
| 点灯数・迎撃数 | 維持 | 維持 | 0 | 0 |
| 時間 | 継続 | 継続 | 0 | 0 |
| 自己ベスト | 維持 | 維持 | 維持 | 未設定 |

接触・落下で残りが0になったら、上表の「再挑戦」に移る。`RecoverAt` はダッシュ、ジャンプ、移動入力、蓄積力、速度を解除し、物理テレポート後に歩行へ戻す。姿勢は要求した PlayerStart の値ではなく `BeginPlay` での初期化済みの値を記録する。

## 成績の確定

1. `UpdateObjectives` が開いた出口への到達を検出したフレームで動きを止める。`bFinished` を立て、`ScoreFinish` を呼ぶ。
2. `ClockTenths` は経過秒を10倍し切り捨てる。初回の `BestTime` は負。前回と同じ 0.1 秒なら更新しない。記録自体は秒の値を保持。
3. [目標時間](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/ParTime)以内、ハート満タン、[必要迎撃数](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/CounterGoal)以上の各条件を1点とし、合計で C・B・A・S を選択。
4. [再挑戦](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/ResetRun)で `StartAttempt` が新しい構造体を作る。`BestTime` だけを前から戻し、初期ハート・目標時間・迎撃ノルマは設定から読み直す。

~~~cpp:RelayRunView.h
return FMath::Max(0, FMath::FloorToInt(Seconds * 10.f));
~~~

:::note info
記録の寿命はこの配達ロボの寿命と同じ。マップ・プリセットごとの保存やオンライン順位はない。異なる条件を比較する場合はプレイを開き直す。
:::

[Gameplay.Result と Gameplay.Survival](mdharbor-sheet:SkyloomEngineering/tests-ja)
