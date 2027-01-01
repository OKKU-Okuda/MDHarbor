# アセット生成 ｜ 既存データを保護する

[構成と起動](mdharbor-sheet:SkyloomEngineering/overview-ja) · [マップと負荷](mdharbor-sheet:SkyloomEngineering/scene-ja) · [BP グラフ](mdharbor-sheet:SkyloomEngineering/graphs-ja)

通常は配布された [マップ](ueasset:/Game/Skyloom/Maps/L_SkyloomRelay.L_SkyloomRelay) と [プリセット](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning) をそのまま使う。生成したメッシュ、Blueprint、音、レベルはコンテンツブラウザから編集できる。プレイ開始時に生成処理は走らない。

:::note warn
`SkyloomAuthor` は `Content/Skyloom` が存在しない空の別コピーを用意して初期生成を再現するときだけ使う。既存フォルダーが見つかったらその場で終了する。作業中のフォルダーを削除して通さない。
:::

## 生成順と終了コード

| コード | 段階 | 調査の起点 |
| ---: | --- | --- |
| 2 | 起動条件 | プロジェクト名、コマンドレット、作成フラグ |
| 3 | 出力先 | 同名のフォルダーが存在 |
| 4 | 素材 | マテリアル3、メッシュ37、効果音5 |
| 5 | BP | BP 6、Widget BP 1、データアセット1 |
| 6 | レベル | ゲームモード、配置、マップ保存 |
| 0 | 完了 | 依存アセット53点とレベル1点 |

~~~text
-run=SkyloomAuthor -CreateSkyloom -AllowCommandletRendering -RenderOffscreen -culture=en
~~~

`FCatalog::Package` で長いパッケージ名とディスク上・メモリ上の重複を検査。`Publish` は Asset Registry に通知し、`UPackage::SavePackage` で保存する。素材と BP の各段階で `FinishAllCompilation` を待つ。途中失敗時は生成済みのファイルが残るので、別の空コピーで再試行する。

## 発色が変わったら

頂点色に 2.2 乗をかけた色から発光を作る。全素材でインスタンス描画を許可。まずマテリアルの Pigment スロットと頂点カラーの有無を確認する。

| 素材 | ライティング | 発光係数 |
| --- | --- | ---: |
| [M_Sunwash](ueasset:/Game/Skyloom/Materials/M_Sunwash.M_Sunwash) | Default Lit、粗さ0.88、鏡面0.15 | 0.39 |
| [M_Horizon](ueasset:/Game/Skyloom/Materials/M_Horizon.M_Horizon) | Unlit、両面、空扱い | 1.18 |
| [M_Firefly](ueasset:/Game/Skyloom/Materials/M_Firefly.M_Firefly) | Unlit、信号とランプ | 3.4 |

`BuildFromMeshDescriptions` で作るメッシュのうち、[島](ueasset:/Game/Skyloom/Meshes/SM_FloatingGarden.SM_FloatingGarden)、[平橋](ueasset:/Game/Skyloom/Meshes/SM_LevelWalk.SM_LevelWalk)、[坂橋](ueasset:/Game/Skyloom/Meshes/SM_RiseWalk.SM_RiseWalk) に複雑な形状を単純コリジョンとして使う。橋の端だけ落ちる場合は [WalkableSurface 試験](mdharbor-sheet:SkyloomEngineering/tests-ja) と配置の両方を確認する。
