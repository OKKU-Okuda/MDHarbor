# 迎撃 AI ｜ 見えている相手の進路を一度だけ読む

[敵仕様](mdharbor-sheet:Skyloom/encounters-ja) · [移動の実装](mdharbor-sheet:SkyloomEngineering/motion-ja) · [回帰試験](mdharbor-sheet:SkyloomEngineering/tests-ja)

[ネイティブの見張りクラス](ueasset:/Script/MDHarborSample.RelaySentinel) <!-- mdharbor:card -->

この敵は巡回線を離れて短く直進し、必ず離脱点へ戻る。目的地までの経路探索は不要。`RelaySentinel.cpp` が行動の進行、`RelayCourse.cpp` が対象の提示と被弾処理を持つ。ナビメッシュのない既存マップでも使える。

~~~mermaid
stateDiagram-v2
    [*] --> Patrol
    Patrol --> Aim: sight
    Aim --> Charge: tell expires
    Charge --> Return: endpoint
    Patrol --> Stunned: pulse
    Aim --> Stunned: counter
    Charge --> Stunned: counter
    Return --> Stunned: pulse
    Stunned --> Return: wake
    Return --> Patrol: home
~~~

## 対象の決定

1. `CheckContacts` が接触を先に調べる。保護中またはダッシュ中は新しい捕捉をしない。すでに始まった攻撃は継続する。
2. `ObserveCourier` は [現在の行動](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/Action)が巡回で再捕捉待ちが終わった場合にのみ判定する。移動幅、水平面に投影した巡回軸、[索敵半径](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/SightRadius)、[防衛半径](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/GuardRadius)が無効なら追わない。通常の範囲は水平560 cm以内、足元の高さ差160 cm以内。
3. 相手速度の0.25秒分を水平145 cmに制限して足元へ足す。巡回中心と同じ高さにし、防衛半径で制限して [終点](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/InterceptPoint)の候補を作る。
4. 見張りから配達ロボと予測地点へそれぞれ高さ84 cmで `ECC_Visibility` を確認。本人とロボは無視。両方に遮蔽がなければここで終点を固定する。

## 時間と接触

`AdvanceAction` はフレーム時間の残りを、停止解除・狙い終了・突進到達・帰還完了の順に引き渡す。移動は `VInterpConstantTo`。巡回中だけ時刻を進め、振幅と周期を持つ正弦波から位置を決め直す。中断した場所を新たな巡回中心にしない。

| 落とし穴 | 対処 |
| --- | --- |
| 低フレームレートで突進がすり抜ける | 直近の突進区間と足元を同じ高さに揃え、水平距離を `PointDistToSegmentSquared` で確認 |
| 停止から目覚めて突然中央へ飛ぶ | 離脱点まで無害に帰還し、そこで巡回再開 |
| 2回目の短い停止で早く目覚める | `StunRemaining` は現在値と要求値の最大。無効値は拒否 |
| 連続で再捕捉する | 帰還後1.2秒は巡回のみ。[再初期化](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#function/ResetSentinel)では待ち時間を消す |

:::note warn
敵の瞬間移動を伴うリセット時は、直近の突進区間も無効にする。`Gameplay.GuardCharge` が再挑戦直後の架空の接触を検出する。
:::

[今回止めればカウンターになるか](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#function/CanCounter/parameter/ReturnValue)
