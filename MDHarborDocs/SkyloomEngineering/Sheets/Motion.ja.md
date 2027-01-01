# 移動実装 ｜ カプセル、視点、ダッシュ

[構成と起動](mdharbor-sheet:SkyloomEngineering/overview-ja) · [入力仕様](mdharbor-sheet:Skyloom/controls-ja) · [位置の復元](mdharbor-sheet:SkyloomEngineering/scoring-ja)

[ダッシュの入口](ueasset:/Script/MDHarborSample.RelayRunner#function/Dash) <!-- mdharbor:card -->

`MDHarborSample/Private/Gameplay/RelayRunner.cpp` が入力と移動、`RelayFlight.cpp` が演出を持つ。足元の計算は `UCharacterMovementComponent::GetActorFeetLocation()` に統一する。カプセルの大きさを変えてもパルス・接触・目標の基準点がずれない。

## 初期値の分担

| 所有元 | 値 | デバッグの視点 |
| --- | --- | --- |
| [ARelayRunner](ueasset:/Script/MDHarborSample.RelayRunner) | 半径39、半高74 cm | 物理の位置を読む。見た目のルートは上下動する |
| 移動コンポーネント | 重力倍率1.5、空中制御0.78、最大加速度4,800 | 走行上限だけで跳躍中の旋回性能を判断しない |
| カメラブーム | 長さ945、俯角27度、遅延速度13 | 回転は絶対、カメラ衝突テストは無効。前景の遮蔽は配置で解く |
| [Tuning](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#property/Tuning) | [走行](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/RunSpeed)と[跳躍](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/JumpSpeed)の速度 | 試行開始時に移動コンポーネントへ反映 |

## ダッシュの追跡

1. `RelayDash` の押下時、`GetInputAxisValue` で同じフレームの `RelayForward` と `RelayRight` を読み、水平に正規化する。軸入力がなければ、未消費の移動入力、直前の移動入力、ロボの正面の順に使う。
2. `FRootMotionSource_ConstantForce` に距離 ÷ 時間の速度を渡す。既定で約 2,111 cm/s。優先度200、上書き、`IgnoreZAccumulate`。上下はジャンプと重力に委ねる。
3. `ApplyRootMotionSource` の戻りIDが有効な場合だけゲージを空にする。終了速度は歩行上限で制限する。通常終了は移動コンポーネント、途中の復帰と完走は `StopDash` が解除を担当。
4. 再入力待ちは [設定クールダウン](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/DashCooldown)・継続時間・0.05秒の最大値。カウンターがゲージを戻しても、`BurstRemaining` が正なら次の発動は拒否する。

~~~cpp:RelayRunner.cpp
Source->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
Source->Duration = Duration;
Source->Force = Direction * Speed;
~~~

:::note warn
UE 5.9 では押下の処理が軸のコールバックより先に走る。未消費の移動入力だけを読むと、停止中に D と Shift を同時に押したときに前へ飛ぶ。`Gameplay.Movement` は横入力を先に与えるため、同時押しは実コースで検査する。
:::

壁での停止と通常ジャンプは `Gameplay.Movement` で検査する。空中ダッシュ時の上下速度はジャンプ直後と下降中の両方で別途確認する。

[テスト一覧](mdharbor-sheet:SkyloomEngineering/tests-ja)
