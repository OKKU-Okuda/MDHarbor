# MDHarbor · Skyloom Relay

<img align="right" src="Plugins/MDHarbor/Resources/Icon128.png" width="88" height="88" alt="MDHarbor">

[English](README.md) · [プラグイン](Plugins/MDHarbor/README.md) · [操作ガイド](Plugins/MDHarbor/Docs/ja/Guide.md) · [検証手順](Docs/Verification-ja.md) · [配布構成](Docs/Distribution-ja.md)

**MDHarbor** は Unreal Engine 5.9 で Markdown 仕様書を編集するプラグインです。仕様書から Blueprint や C++ の参照先へ移動でき、アセットからは仕様書の該当行を開けます。シートを開くと、接続中の Git や Perforce（P4）で更新の有無を自動確認します。

**Markdown の描画・編集からインポート／エクスポートまで、Unreal Engine の C++ で実装しています。** 本文や表は Slate で直接描画し、見たまま編集できます。[Mermaid 図のプレビュー](Plugins/MDHarbor/Docs/ja/ThirdParty.md)だけは、任意で導入できる JavaScript ライブラリを使います。

[![UEでプロパティと関数をリンクし、画像とMermaid図を追加して保存。アセットから仕様書に戻り、リンクにマウスを合わせて型や関数を確認する操作例](Docs/Showcase/MDHarbor.ja.gif)](Docs/Showcase/MDHarbor.ja.mp4)

**[70秒の操作デモを見る](Docs/Showcase/MDHarbor.ja.mp4)** · [English](Docs/Showcase/MDHarbor.en.mp4) · [チャプターと説明](Docs/Showcase/README.md)

[配布ページ](https://github.com/OKKU-Okuda/MDHarbor/releases) · [企画仕様書](MDHarborDocs/Skyloom/spec.json) · [エンジニア向けナレッジ](MDHarborDocs/SkyloomEngineering/spec.json) · [編集演習](MDHarborDocs/Workshop/spec.json)

付属のゲーム **Skyloom Relay** では、見張りが進行方向を先読みして突進します。予兆を見てパルスで迎撃するとダッシュが回復します。結果画面で被弾数、カウンター回数、ランク、自己ベストを確認し、左右の庭を巡る順序を変えてみてください。

## 目的に合わせて始める

| やりたいこと | 入口 |
| --- | --- |
| ゲームで遊び、仕様書との連携を試す | サンプル一式を展開して [Start-Skyloom.bat](.agents/skills/mdharbordev-workflow/scripts/Start-Skyloom.bat) を実行 |
| UEを開かずに設計を読む | [遊び方](MDHarborDocs/Skyloom/Sheets/Play.ja.md)・[見張りの行動](MDHarborDocs/Skyloom/Sheets/Encounters.ja.md)・[BP グラフ](MDHarborDocs/SkyloomEngineering/Sheets/Graphs.ja.md)・[画面設計](MDHarborDocs/Skyloom/Sheets/Hud.ja.md) |
| 既存プロジェクトに導入する | [導入ガイド](Plugins/MDHarbor/README_ja.md)で Win64 ビルド済み版またはソース版を選択 |

## 初回起動

Windows 64ビット版、Unreal Engine **5.9**、そのUEに対応したC++ビルド環境とWindows SDKを用意してください。ソース配布のため、初回のコンパイルとシェーダーの準備には時間がかかります。書き込み可能でパスの短いローカルフォルダに一式を展開します。

1. [Start-Skyloom.bat](.agents/skills/mdharbordev-workflow/scripts/Start-Skyloom.bat) を実行します。Windows標準のPowerShell 5.1でUEを探し、Editorターゲットをビルドして `MDHarborSample.uproject` を開きます。
2. **MDHarbor** で **Skyloom Relay → 01 ゲーム概要** を選びます。閉じた場合は **ウィンドウ → MDHarbor** またはエディタのコンソールで `MDHarbor.Open Skyloom` を実行すると開けます。
3. レベルの画面に戻って **プレイ** を押します。起動マップは `/Game/Skyloom/Maps/L_SkyloomRelay` です。エディタ内のプレイは **Esc** で終了します。

UEが見つからない場合は、環境変数 `UE_5_9_ROOT` にインストール先を設定するか、[Start-Skyloom.ps1](.agents/skills/mdharbordev-workflow/scripts/Start-Skyloom.ps1) に `-EngineRoot` で指定します。ビルド後にゲーム画面を直接開くときはプロジェクト直下で実行します。

```powershell
.\.agents\skills\mdharbordev-workflow\scripts\Start-Skyloom.ps1 -Mode Game -SkipBuild -Culture ja
```

## 仕様書を読む・編集する

既定の保存先は `MDHarborDocs/` です。企画12組、実装12組、演習2組の計52シートを収録しています。初めて開いたときは UE の表示言語が優先されます。下部の **JA / EN** で対訳へ移動できます。翻訳ごとに Markdown、下書き、元に戻す履歴が分かれています。編集モードでシート追加の **＋** 横のメニューを開くと、新しい日英ペアを作れます。

[見張りの予兆から迎撃までの3秒間](MDHarborDocs/Skyloom/Attachments/Counter.ja.mp4)を見てから、[遭遇の仕様](MDHarborDocs/Skyloom/Sheets/Encounters.ja.md)、[AI の実装](MDHarborDocs/SkyloomEngineering/Sheets/Brain.ja.md)、[再現手順を作る演習](MDHarborDocs/Workshop/Sheets/Trace.ja.md)を順にたどってみてください。

## 浮島を駆け抜ける

橋を渡った先の方位盤が目印です。左右の庭を好きな順で巡り、飛び石の先にある3基目を点灯します。パルスは近くのビーコンを灯すと同時に、赤い見張りを一時停止させます。ジャンプやダッシュで見張りをかわして太陽のゲートへ向かいましょう。

| 移動 | ジャンプ | ダッシュ | パルス | 再挑戦 |
| --- | --- | --- | --- | --- |
| WASD・矢印 | Space | Shift | E・左クリック | R |
| 左スティック | 右側ボタンの下 | 右側ボタンの右 | 右側ボタンの左 | 右側ボタンの上 |

![日本語のHUDと実際に遊べるコース](Docs/Images/Play-ja.png)

## パルスを1回撃ったときの処理を追う

1. **Skyloom Engineering → 07 BP グラフ** の **BP_Beacon** を開きます。[イベントグラフの実例](Docs/Images/Beacon-ja.png)で **On Signal Changed → Branch → Set Orbit Speed** の配線を追います。点灯時は毎秒168度、再挑戦時は毎秒70度で輪が回ります。
2. コンテンツブラウザの **Skyloom / Blueprints** で **BP_Courier** を右クリックし、**MDHarbor** から関連する仕様書を開きます。日本語と英語の両方から同じアセットを参照しています。
3. **Skyloom / Data** の **DA_RelayTuning** を開き、`PulseRadius` の初期値400 cmを控えます。550 cmに変え、どこから点灯できるようになったか比較したら400に戻します。
4. **Skyloom / UI** の **WBP_RelayHUD** を開き、UMGデザイナーでハートの表示を確認します。[HUD の実装](MDHarborDocs/SkyloomEngineering/Sheets/Screen.ja.md)で入力データを、[効果音](MDHarborDocs/Skyloom/Sheets/Audio.ja.md)で音を鳴らす条件を確認できます。

![エンジニア向けナレッジの実画面。UE 参照カード、文中の参照、日英切り替え](Docs/Images/Sheet-ja.png)

### 編集を試す

Hubで [Workshop](MDHarborDocs/Workshop/Sheets/Workshop.ja.md) を開き、**Ctrl+Shift+E** で編集します。画像の全幅表示、**Tab** でのリストのネスト、表の範囲選択と結合を試せます。**Ctrl+S** で保存して閲覧に戻ります。

`MDHarborDocs` の内容はMarkdownとJSONです。通常のMarkdownリーダーでもリンクの表示名を読めます。`ueasset:`、`mdharbor-spec:`、`mdharbor-sheet:` の参照先はUE内で開きます。

## さらに詳しく

- [Markdown対応形式](Plugins/MDHarbor/Docs/ja/Markdown.md) と [拡張の作り方](Plugins/MDHarbor/Docs/ja/Extending.md)
- [ゲームの実装](Source/MDHarborSample) と [オリジナル素材の生成処理](Source/MDHarborSampleEditor/Private/Authoring)
- [検証手順](Docs/Verification-ja.md)・[症状別のトラブル一覧](Docs/Troubleshooting-ja.md)
- [CodexとClaude Code用のスキル](Plugins/MDHarbor/Docs/ja/Skills.md) は **個人設定 → AIスキル** で導入
- [配布の考え方](Docs/Distribution-ja.md)・[MITライセンス](LICENSE)・[同梱物の説明](THIRD_PARTY_NOTICES.md)

ゲームと仕様書はオフラインで使えます。AIアカウント、MCPクライアント、Mermaid描画環境はいずれも任意です。

MDHarbor プラグインと Skyloom Relay サンプルプロジェクト一式は OpenAI Codex で生成しました。第三者のライブラリと権利表記は[同梱物の説明](THIRD_PARTY_NOTICES.md)をご覧ください。
