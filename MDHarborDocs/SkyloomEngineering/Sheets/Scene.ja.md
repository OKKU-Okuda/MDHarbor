# マップ ｜ 位置と負荷を切り分ける

[コース設計](mdharbor-sheet:Skyloom/route-ja) · [AI の実装](mdharbor-sheet:SkyloomEngineering/brain-ja) · [アセット生成](mdharbor-sheet:SkyloomEngineering/assets-ja)

[L_SkyloomRelay](ueasset:/Game/Skyloom/Maps/L_SkyloomRelay.L_SkyloomRelay) <!-- mdharbor:card -->

## 位置合わせの基準

ワールド座標は cm。+X がゲート方向、+Y がミント側。数値は `SkyloomMap.cpp` で配置したアクター原点。床の高さやキャラクターの足元とは異なる。

| 役割 | X | Y | Z |
| --- | ---: | ---: | ---: |
| PlayerStart | −1700 | 0 | 90 |
| [アプリコットの花](ueasset:/Game/Skyloom/Blueprints/BP_Beacon.BP_Beacon) | 0 | −1390 | 123 |
| ミントの花 | 0 | 1390 | 123 |
| 交差点の花 | 1210 | 0 | 6 |
| [出口](ueasset:/Game/Skyloom/Blueprints/BP_SunGate.BP_SunGate) | 2430 | 0 | 126 |

直進して届かない場合は `02 Gameplay` の実体と [着地点の装飾](ueasset:/Game/Skyloom/Meshes/SM_Landing.SM_Landing) を区別する。島の中心はアプリコットで Y = −1545。花は坂側に155 cm寄っている。レベルの Kill Z は −1980。[復帰高度](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/FallZ) をこれより上に保つ。

## 個体差

[軸](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/PatrolAxis) は配置したときのローカル方向。初期回転を適用して水平面に投影する。[振幅](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/PatrolSpan) は片側の cm、[周期](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/PatrolPeriod) は秒、[位相](ueasset:/Game/Skyloom/Blueprints/BP_Sentinel.BP_Sentinel#property/PatrolPhase) は1周を1とした開始位置。

| 見張り | 原点 | 軸 | 振幅 | 周期 | 位相 |
| --- | --- | --- | ---: | ---: | ---: |
| 正面 | 727, 0, 4 | Y | 312 | 4.1 | 0.16 |
| 西 | 0, −1197, 122 | X | 225 | 4.7 | 0.42 |
| 東 | 0, 1197, 122 | X | 235 | 5.2 | 0.81 |
| 出口 | 2167, 0, 124 | Y | 227 | 3.9 | 0.67 |

## 描画調査の順序

1. 同じカメラ位置で `stat unit` と `stat gpu` の基準値を取る。霧の密度0.061、固定露出、ブルーム0.14、モーションブラー0。事前計算ライティングは無効。
2. `04 Horizon` を一時非表示にして遠景による差を見る。遠くの島24、[雲](ueasset:/Game/Skyloom/Meshes/SM_Cumulus.SM_Cumulus)42群に加え、手前に3群を配置。
3. `03 Garden` を比較。草花や樹木は衝突のない `UInstancedStaticMeshComponent` にまとめている。影とインスタンス数を別々に評価する。
4. 計測後は表示状態を戻す。庭の生成シードは `20261106`。乱数の呼び出し順が変わると同じシードでも配置が変わる。

[初見プレイで見るべき地点](mdharbor-sheet:Skyloom/playtest-ja)

### 背景の差し替えで守る読みやすさ

| まとまり | 見ること |
| --- | --- |
| 道 | [矢印](ueasset:/Game/Skyloom/Meshes/SM_Chevron.SM_Chevron)、[旗](ueasset:/Game/Skyloom/Meshes/SM_Flag.SM_Flag)、[灯籠](ueasset:/Game/Skyloom/Meshes/SM_Lantern.SM_Lantern) が橋の入口を挟んでいるか |
| 樹木 | 左の [アプリコット](ueasset:/Game/Skyloom/Meshes/SM_ApricotTree.SM_ApricotTree) と右の [ミント](ueasset:/Game/Skyloom/Meshes/SM_MintTree.SM_MintTree) を [針葉樹](ueasset:/Game/Skyloom/Meshes/SM_Cypress.SM_Cypress) が遮っていないか |
| 足元 | [茂み](ueasset:/Game/Skyloom/Meshes/SM_Bramble.SM_Bramble)、[草](ueasset:/Game/Skyloom/Meshes/SM_Grass.SM_Grass)、[花畑](ueasset:/Game/Skyloom/Meshes/SM_Daisies.SM_Daisies) で予告線が読みにくくなっていないか |
| 島の端 | [滝](ueasset:/Game/Skyloom/Meshes/SM_Cascade.SM_Cascade) と [岩](ueasset:/Game/Skyloom/Meshes/SM_Rubble.SM_Rubble) が着地できる足場に見えないか |
| 空 | [空のグラデーション](ueasset:/Game/Skyloom/Meshes/SM_PaintedSky.SM_PaintedSky) と [日輪](ueasset:/Game/Skyloom/Meshes/SM_Daylight.SM_Daylight) に信号の光柱が埋もれないか |
