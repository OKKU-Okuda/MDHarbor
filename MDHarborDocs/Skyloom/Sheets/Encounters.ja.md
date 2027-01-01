# 敵仕様 ｜ 読める一撃、横に逃げる余白

[島と動線](mdharbor-sheet:Skyloom/route-ja) · [評価と再挑戦](mdharbor-sheet:Skyloom/results-ja) · [状態機械と判定](mdharbor-sheet:SkyloomEngineering/brain-ja)

**赤い見張り**は侵入者の少し先へ突進する。攻撃の予告が出た時点で進路が固定される。見てから横に曲がれば避けられ、思い切って近づけばカウンターを取れる。

[見張りの Blueprint](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel) <!-- mdharbor:card -->

## 状態を読む

<table>
<tr><th>状態</th><th>見た目</th><th>接触</th><th>パルスの結果</th></tr>
<tr><td>巡回</td><td>赤い棘と床の輪、左右への移動</td><td rowspan="3" bgcolor="#8D392E" align="center">危険</td><td>停止</td></tr>
<tr><td>狙い</td><td>背を反らせて上昇。破線の先の菱形が縮む</td><td rowspan="2" bgcolor="#196450">停止＋カウンター</td></tr>
<tr><td>突進</td><td>体を前に倒し、予告した地点へ直進</td></tr>
<tr><td>帰還</td><td>棘を閉じ、頭上に水色の輪を出しながら元の軌道に戻る</td><td rowspan="2" align="center">安全</td><td>停止</td></tr>
<tr><td>停止</td><td>頭上に水色の輪が出て、機体が低く沈んだまま動かない</td><td>残りが3秒未満なら3秒に戻す</td></tr>
</table>

## 読み合いの時間

`AI-01`　水平距離 [560 cm](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/SightRadius) 以内、高さの差 160 cm 以内でロボと予測地点の両方に視線が通ればロック。ダッシュ中と被弾・再挑戦後の保護中は新たに狙われない。照準は移動の 0.25 秒先、先読みは最大 145 cm。巡回中心から [340 cm](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/GuardRadius) を越える地点までは出てこない。

`AI-02`　[0.55 秒](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/AimDuration)の予兆後、毎秒 [1,200 cm](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/ChargeSpeed) で直進する。見張りがこちらを向いたら停止せず横へ。戻る速度は毎秒 430 cm。巡回再開から 1.2 秒は再び狙わない。この間も巡回中の接触には注意。

:::note warn
予兆の間も本体への接触は危険。向かって走る場合、射程に入ったら迷わず撃つ。パルスが充電中ならすり抜けるか横にずれる。
:::

### 企画確認用の場面

1. 西の坂の途中で止まり、菱形が表示された位置を覚える。
2. 足場の縁に注意しながら、破線から横に112 cmを超えて離れる。カメラが動いても、橋の板に対する菱形の位置が変わらず、見張りがその地点で引き返すこと。
3. 次は東へ向かい、坂の手前でダッシュを消費する。ダッシュが終わり、見張りが狙い始めたら射程内で撃つ。[カウンター可能](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#function/CanCounter)な時間内なら、パルスとダッシュのゲージが逆向きに変わる。

[ジャンプで避ける高さと被弾後の保護](mdharbor-sheet:Skyloom/recovery-ja)

**デバッグの目印**　[停止フラグ](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/bStunned)が解除されても、巡回位置から離れていれば帰還動作が先に入る。[巡回軸](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/PatrolAxis)に沿って再び動き出すまでを確認する。

## 実機映像 ｜ 西の橋で迎撃する

<video controls src="../Attachments/Counter.ja.mp4" title="橋で進路を予告され、パルスで花と見張りを同時に捉える様子" width="100%" align="center"></video>

3秒の無音映像。再生開始から約1.2秒で破線と菱形が現れる。見張りが近づき、案内が「今パルスを撃ってカウンター！」に替わったところで1発。約1.6秒で花に光柱が立ち、見張りの頭に輪が出る。

この走行では発射前からダッシュが満タン。チャージの回復量を比べるときは [切り分け演習](mdharbor-sheet:Workshop/trace-ja) のように、先にダッシュを使っておく。
