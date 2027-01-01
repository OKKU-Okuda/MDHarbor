# 音の仕様 ｜ 一つの入力に一つの返事

[画面設計](mdharbor-sheet:Skyloom/hud-ja) · [見張りの行動](mdharbor-sheet:Skyloom/encounters-ja) · [サウンドの実装](mdharbor-sheet:SkyloomEngineering/locale-ja)

ポップな短い効果音を使う。花が点いたときは成功音を聞き取れるようにし、同時に起きた出来事は見た目で補う。ゲーム内の専用 BGM は設けていない。

## 発音する順序

<!-- mdharbor-table: width=100 fill=2 columns=76,214,166,126 -->
| 優先 | 条件 | 元の効果音 | ピッチ倍率 |
| ---: | :--- | :--- | ---: |
| 1 | ゲート通過、リザルト表示 | [SW_Crossing](ueasset:/Game/Skyloom/Sounds/SW_Crossing.SW_Crossing) | 1.00 |
| 2 | 新しい花の点灯 | [SW_Light](ueasset:/Game/Skyloom/Sounds/SW_Light.SW_Light) | 1.00 |
| 3 | ハートの減少 | [SW_Hit](ueasset:/Game/Skyloom/Sounds/SW_Hit.SW_Hit) | 1.00 |
| 4 | カウンター成功 | [SW_Light](ueasset:/Game/Skyloom/Sounds/SW_Light.SW_Light) | 1.25 |
| 5 | パルスを発射 | [SW_Pulse](ueasset:/Game/Skyloom/Sounds/SW_Pulse.SW_Pulse) | 1.00 |
| 6 | ダッシュ開始 | [SW_Dash](ueasset:/Game/Skyloom/Sounds/SW_Dash.SW_Dash) | 1.00 |
| 7 | 突進の予兆が出現 | [SW_Dash](ueasset:/Game/Skyloom/Sounds/SW_Dash.SW_Dash) | 0.65 |

上から最初に成立したものをプレイヤー更新1回につき一音だけ再生する。すでに鳴っている音を途中で切る仕様ではない。音量倍率は0.5。プレイヤーの近くで鳴る2D音として扱い、距離減衰や左右への定位に頼らない。

## 同時発生の例

**花と見張りを同時に捉える**　[点灯音](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode#property/BeaconSound)が通常の高さで鳴る。カウンターの成立はダッシュゲージと下中央の文字でも返す。

**狙いを受けた瞬間に走り抜ける**　ダッシュが発音の優先権を取っても破線と菱形で突進に気付けるようにする。

**最後のハートを失う**　再挑戦で時計が戻る。初期化に伴う変化を連続で鳴らさない。新しいハートと開始位置を視覚で示す。

### 確認項目

- [ ] 射程外で1回撃つ。点灯音と点灯成功の案内は出ない。
- [ ] 花のそばでカウンターを決める。通常の成功音が二重に鳴らない。
- [ ] 音量を変えず、映像だけ見ても同じ場面を区別できる。

[効果音の割り当て先](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode)
