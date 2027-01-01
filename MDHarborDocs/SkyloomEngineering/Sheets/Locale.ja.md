# 翻訳と効果音 ｜ 変更をゲームに届ける

[画面仕様](mdharbor-sheet:Skyloom/hud-ja) · [サウンド仕様](mdharbor-sheet:Skyloom/audio-ja) · [回帰試験](mdharbor-sheet:SkyloomEngineering/tests-ja)

## 表示言語を増やす前に

`UI/RelayCaptions.cpp` が英語原文とキーを定義する。名前空間は `SkyloomRelay`、全23項目。`Config/DefaultEditor.ini` の各セクションが日本語・ドイツ語・スペイン語・フランス語・韓国語・ブラジルのポルトガル語・簡体字中国語を供給する。エディタの仕様書用言語ペアとは独立している。

~~~ini:DefaultEditor.ini
[SkyloomRelay.HUD.ja]
ResultGrade="ランク {0}    ·    {1}"
TrialSummary="被弾 {0}    カウンター {1}/{2}    目標 {3}"
~~~

:::note alert
書式のある値は全体を半角の二重引用符で囲む。括弧が読み込み時に消えると表示は「ランク 0 ・ 1」のようになる。`ResultGrade` の第2引数は既に時間を埋めた自己ベストの文字列。
:::

1. 原文と7つの翻訳を対で直す。引数の並べ替えは可能。キー名・番号・引数の集合を揃える。
2. サンプルの Editor ビルド後、プロジェクトを指定して `-run=SkyloomLocale -CompileSkyloom -culture=en` を実行。
3. 件数、空欄、置換文字、書式が正常なら `Content/Localization/SkyloomRelay` に8言語分の locres と locmeta を出力。終了コード8は引数や書式の不一致。
4. `UI.Captions` がコンパイル結果の原文ハッシュ・文言・引数の展開を調べる。`UI.RunState` は [実際の HUD](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD) に値を流し、完走・再挑戦を確認する。

## 効果音の配線

| [ゲームモード](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode) の既定値 | 参照先 | 秒 |
| --- | --- | ---: |
| [DashSound](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode#property/DashSound) | [SW_Dash](ueasset:/Game/Skyloom/Sounds/SW_Dash.SW_Dash) | 0.235 |
| [PulseSound](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode#property/PulseSound) | [SW_Pulse](ueasset:/Game/Skyloom/Sounds/SW_Pulse.SW_Pulse) | 0.350 |
| [BeaconSound](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode#property/BeaconSound) | [SW_Light](ueasset:/Game/Skyloom/Sounds/SW_Light.SW_Light) | 0.520 |
| [ImpactSound](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode#property/ImpactSound) | [SW_Hit](ueasset:/Game/Skyloom/Sounds/SW_Hit.SW_Hit) | 0.210 |
| [GateSound](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode#property/GateSound) | [SW_Crossing](ueasset:/Game/Skyloom/Sounds/SW_Crossing.SW_Crossing) | 0.950 |

44,100 Hz のモノラル波形を生成して保存してある。再生には `UGameplayStatics::PlaySound2D` を使う。同じフレームに点灯とカウンターを発生させ、優先順位の高い通常ピッチの点灯音だけが選ばれるか確認する。オフスクリーン試験では音を無効にしているため、実際の聴感は音声ありのプレイで判断する。
