# Skyloom Relay ｜ 空中庭園の配達便

<!-- mdharbor-text:line=150;after=10 -->
**ジャンル**　1人用 3D アクション　　**対象**　短い区間を繰り返し走って腕を上げたい人

雲海に浮かぶ庭から、三つの花の信号を太陽のゲートへ届ける。配達ロボは「パルス」で花と見張りの両方に働きかける。敵を止めるために今押すか、もう一歩だけ近づいて花と敵を一度に捉えるか。ここが一周のいちばん大事な判断になる。

<img src="../Attachments/Islands.png" alt="右下の発着島から中央の方位盤へ。左右の高台と正面の花を結び、左上のゲートへ抜ける俯瞰図" width="100%" data-mdharbor-size="fill" />

## 初めの一周

[空中庭園のマップ](ueasset:/Game/Skyloom/Maps/L_SkyloomRelay.L_SkyloomRelay) <!-- mdharbor:card -->

1. エディタで上のマップを開いて **プレイ** を押す。`W` で木の橋を渡って方位盤まで進む。上が奥、左右が庭。
2. 金色の花に近づき、`E` か左クリックで[パルス](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/Pulse)を撃つ。青い光柱が立てば次の花へ。
    1. 見張りが浮き上がったら、破線の横に逃げる。
    2. 射程内に入ったら、突進を止めてダッシュを回復できる。
3. 好きな順に3基すべてを点灯する。最後の坂を上り、光の交差が消えたゲートをくぐる。
4. 結果を見て`R`で再挑戦する。時間切れはない。まずは1回届けきる。

## 企画判断の基準

| 体験 | 画面で伝えること | 確認するシート |
| :--- | :--- | :--- |
| 迷わず一歩を踏み出せる | 島の旗と矢印、移動しても回らないカメラ | [操作と移動](mdharbor-sheet:Skyloom/controls-ja)・[島と動線](mdharbor-sheet:Skyloom/route-ja) |
| 逃げるか撃つかを選べる | 点灯、射程、止められる時間が分かる | [点灯と出口](mdharbor-sheet:Skyloom/signals-ja)・[見張りの行動](mdharbor-sheet:Skyloom/encounters-ja) |
| 失敗の理由を次の一周で試せる | 残りのハート、記録、挽回できる条件 | [被弾と復帰](mdharbor-sheet:Skyloom/recovery-ja)・[評価と再挑戦](mdharbor-sheet:Skyloom/results-ja) |
| 音量ゼロでも走れる | 意味を色・形・時間で重ねる | [造形と動き](mdharbor-sheet:Skyloom/parts-ja)・[画面設計](mdharbor-sheet:Skyloom/hud-ja)・[効果音](mdharbor-sheet:Skyloom/audio-ja) |
| 調整で何を変えたか追える | 初期値、比較条件、観察項目を残す | [バランス調整](mdharbor-sheet:Skyloom/tuning-ja)・[試遊設計](mdharbor-sheet:Skyloom/playtest-ja) |

---

**実装をたどる**　[BP_Courier](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier) のコンテンツブラウザのメニューから「関連する仕様書を開く」を選び、同じロボに触れる[エンジニア向けナレッジ](mdharbor-spec:SkyloomEngineering)へ。[WBP_RelayHUD](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD) や [DA_RelayTuning](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning) からも逆引きできる。

**編集を試す**　[レビュー用ワークショップ](mdharbor-spec:Workshop)で試遊手順を整え、不具合報告を再現できる形に直す。

*制作クレジット*　Skyloom Relay のサンプルプロジェクト一式（ゲーム、アセット、仕様書、技術資料）と、エディタプラグイン MDHarbor は Codex で生成しました。
