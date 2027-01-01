# 実装ガイド ｜ レベルを開いてから1フレームまで

**対象**　UE 5.9、Win64、ローカル1人用。仕様側の入口は [ゲーム概要](mdharbor-sheet:Skyloom/play-ja)。コード中のファイル名は `Source/` を起点にたどる。仕様と実装が食い違った場合は設定値・マップ上の上書き・実行時スナップショットを順に照合する。

## モジュールの依存

| モジュール | 責務 | 入口 |
| --- | --- | --- |
| `MDHarborSample` | 実行時の移動・進行・敵・表示 | `Private/Gameplay`、`Run`、`UI` |
| `MDHarborSampleEditor` | 作成コマンドレット、保存済みアセット・翻訳・UI の試験 | `Private/Authoring`、`Art`、`Tests` |
| `MDHarborSampleTests` | Editor ターゲットの隔離ワールド試験、無人の `-game` 入力検証 | `Private/Tests` |
| `MDHarbor` | 仕様書の閲覧・編集・逆引き | ゲームモジュールに依存しないエディタプラグイン |

## 最初のフレーム

1. `Config/DefaultEngine.ini` のゲーム用とエディタ用の既定マップはともに [L_SkyloomRelay](ueasset:/Game/Skyloom/Maps/L_SkyloomRelay.L_SkyloomRelay)。マップの World Settings が [BP_RelayGameMode](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode) を指定する。別の空レベルではネイティブの [ARelayGameMode](ueasset:/Script/MDHarborSample.RelayGameMode) が既定になる。
2. マップ用のゲームモードは [BP_Courier](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier) を生成し、[ARelayPlayerController](ueasset:/Script/MDHarborSample.RelayPlayerController) が操作する。ゲームモードの [Display Class](ueasset:/Game/Skyloom/Blueprints/BP_RelayGameMode.BP_RelayGameMode#property/DisplayClass) は [WBP_RelayHUD](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD)。
3. [ARelayRunner](ueasset:/Script/MDHarborSample.RelayRunner) は `BeginPlay` で実際の生成姿勢を保存し、コースのアクターと演出用部品を索引化する。表示側は [読み取り専用の状態](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/GetRunView)を受け取る。

~~~mermaid
flowchart LR
    Map --> GameMode
    GameMode --> Courier
    GameMode --> Controller
    Courier --> Devices
    Devices --> Courier
    Courier --> Snapshot
    Snapshot --> Controller
    Controller --> HUD
    Controller --> Audio
~~~

## 症状から引く

- 動けない、ダッシュが戻らない → [移動の実装](mdharbor-sheet:SkyloomEngineering/motion-ja) · [記録と初期化](mdharbor-sheet:SkyloomEngineering/scoring-ja)
- 花が点灯しない、見張りが停止しない → [パルスの伝播](mdharbor-sheet:SkyloomEngineering/activation-ja) · [AI の実装](mdharbor-sheet:SkyloomEngineering/brain-ja)
- 輪が回らない、数字・訳文・音がおかしい → [BP グラフ](mdharbor-sheet:SkyloomEngineering/graphs-ja) · [HUD の実装](mdharbor-sheet:SkyloomEngineering/screen-ja) · [翻訳と効果音](mdharbor-sheet:SkyloomEngineering/locale-ja)
- 足場・空・植生が欠ける → [アセット生成](mdharbor-sheet:SkyloomEngineering/assets-ja) · [マップと負荷](mdharbor-sheet:SkyloomEngineering/scene-ja)
- 変更後の確認と運用 → [回帰試験](mdharbor-sheet:SkyloomEngineering/tests-ja) · [資料の保守](mdharbor-sheet:SkyloomEngineering/library-ja)

:::note info
サンプル一式と MDHarbor プラグインはいずれも Codex で生成した。ゲーム側は独立した例として動作し、仕様書リンクの解決に使う実アセットはこのサンプルのもの。
:::
