# 画面設計 ｜ 走行中に必要な情報

[ゲーム概要](mdharbor-sheet:Skyloom/play-ja) · [効果音](mdharbor-sheet:Skyloom/audio-ja) · [UMG の実装](mdharbor-sheet:SkyloomEngineering/screen-ja)

[ゲーム中の情報表示](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD) <!-- mdharbor:card -->

**優先する視線**　ロボの足元、次の目標、次に使うボタン。画面中央を空け、視線を奪う情報は動作に影響する瞬間にだけ出す。

## 配置

<table>
<tr><th>左上</th><th>中央</th><th>右上</th></tr>
<tr><td>ハート・目的<br>点灯数</td><td rowspan="2" align="center">ロボと道<br>距離マーカー<br>突進の予告線</td><td align="right">経過時間</td></tr>
<tr><td>移動・再挑戦</td><td align="right">ダッシュ<br>パルス</td></tr>
<tr><td colspan="3" align="center">下中央の操作案内は1行ずつ切り替える</td></tr>
</table>

[ゲームモードの表示クラス](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode#property/DisplayClass)から画面を作る。[ハート列](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#property/LifeStrip)は被弾時に少し大きくなる。使った枠は薄く残す。マーカーは直線の水平距離を整数メートルで示す。未点灯の花の射程内、または開門後の通過案内の範囲内に入ると消える。

## 操作案内の優先順位

1. 完走後は案内も目標も消し、結果を見せる。
2. 見張りの狙い・突進中は回避を案内する。パルスが届いて満充電ならカウンターを促す。
3. カウンター成功後は最長0.85秒間、ダッシュの回復を知らせる。次の花へすぐ撃てる場合は点灯案内を優先。
4. 花のそばでは点灯操作か再充電中の案内。門のそばでは通過か残数確認を促す。
5. 新しく点灯し、次の花があるときだけパルス演出中の最長0.35秒間、成功を知らせる。初めの6秒は消灯中なら基本操作、自己ベストがある再挑戦ではS条件を出す。

:::note info
狭いウィンドウでは移動操作のパネルを隠し、目標・アクション・案内・結果を80%に縮める。基準は画面の実ピクセルではなく、UMG のローカル幅900未満。
:::

## 表示からゲームをたどる

[現在の状態](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/GetRunView)の[戻り値](ueasset:/Script/MDHarborSample.RelayRunner#function/GetRunView/parameter/ReturnValue)が [URelayHUDWidget](ueasset:/Script/MDHarborSample.RelayHUDWidget) に届く。[画面更新](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#function/UpdateRun)の [View ピン](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#function/UpdateRun/parameter/View)を起点に、数値と演出の元を照合できる。

## 実画面 ｜ 最初の点灯直後

<img src="../Attachments/Counter.ja.png" alt="見張りを止め、最初の花を点灯した瞬間。ダッシュは全快、パルスは再充電中" width="100%" data-mdharbor-size="fill" />

画面下の「カウンター成功！　ダッシュ回復」と右下の水色のゲージを照らし合わせる。黄色のゲージはまだ短い。次の花は16 m先。橋の端を見ながら、回復したダッシュで方位盤へ戻る。
