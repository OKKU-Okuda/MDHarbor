# レベル設計 ｜ 方位盤を帰り道にする

[ゲーム概要](mdharbor-sheet:Skyloom/play-ja) · [見張りの行動](mdharbor-sheet:Skyloom/encounters-ja) · [マップの実装](mdharbor-sheet:SkyloomEngineering/scene-ja)

**設計意図**　3本の道を中央から見渡せるようにする。近い花を順番に示すマーカーは迷ったときの助けとし、どの花を先に訪ねてもよい。中央は新しい目標を選べる立ち止まり場所にする。

![6つの島と橋、航路の外側に立つ2基の風車](../Attachments/Islands.png){width=580px align=center}

## 区間の役割

| 区間 | 目印 | ここでの判断 |
| :--- | :--- | :--- |
| 発着島 → 中央 | [水平な木橋](ueasset:/Game/Skyloom/Meshes/SM_LevelWalk.SM_LevelWalk)と2本の旗 | 安全な直線で移動やジャンプを試す |
| 中央の果樹園 | [大きな方位盤](ueasset:/Game/Skyloom/Meshes/SM_Compass.SM_Compass) | 左右の高台か、正面の敷石の道か |
| 西の杏の庭 | 左手の坂と風車 | 坂の上で点灯とカウンターをまとめる |
| 東のミントの庭 | 右手の坂と風車 | 西とは周期の違う見張りを読み直す |
| 北の渡り場 | [敷石](ueasset:/Game/Skyloom/Meshes/SM_Paver.SM_Paver)の列 | 横切る見張りに先に撃つか、奥の花まで寄るか |
| 太陽の門 | [上り坂](ueasset:/Game/Skyloom/Meshes/SM_RiseWalk.SM_RiseWalk)の先の大きな輪 | 最後の見張りにダッシュを残すか |

~~~mermaid
flowchart TD
    S[発着島] --> H[方位盤]
    L[西の杏] <--> H
    H <--> R[東のミント]
    H <--> N[渡り場]
    N --> G[太陽の門]
~~~

## 2つの走り方

**初見向け**　西、東、北の順で走る。西の花を点灯したら右へ切り返す。方位盤を横切って東を点灯し、中央へ戻って奥へ。西と東を逆にしても成立する。

**タイム狙い**　横道の坂では花の中心まで走らず、射程に入ったらすぐ折り返す。突進の予兆を見てカウンターを決めれば、行きに使ったダッシュを帰りにも使える。北を先に点灯すると最後の移動が長くなるが、帰路で見張りの周期を読みやすい人には選択肢になる。

:::note warn
[風車](ueasset:/Game/Skyloom/Blueprints/BP_Windmill.BP_Windmill)の小島や遠景に浮かぶ島には歩ける床がない。敷石は道を示す装飾。プレイ可能な島の間は徒歩で渡れ、ジャンプは見張りを避ける手段として使える。新しい装飾では、カメラの手前に大きな樹冠を置かない。
:::

[コース全体をレベルで確認する](ueasset:/Game/Skyloom/Maps/L_SkyloomRelay.L_SkyloomRelay)
