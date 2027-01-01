# 試遊計画 ｜ 最初の戸惑いを言葉にする

[ゲーム概要](mdharbor-sheet:Skyloom/play-ja) · [自動試験の対応表](mdharbor-sheet:SkyloomEngineering/tests-ja) · [不具合の記録用シート](mdharbor-sheet:Workshop/trace-ja)

**問い**　操作を説明されずに最初の花を見つけられるか。2周目でロボを守る手段を自分で選べるか。[L_SkyloomRelay](ueasset:/Game/Skyloom/Maps/L_SkyloomRelay.L_SkyloomRelay) の初期配置と [DA_RelayTuning](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning) の標準値で実施する。

## 進行役の台本

> あなたは配達ロボです。三つの花の信号を門へ届けてください。最初は時間を気にせず、何に気付いたか声に出してください。

1. **初回**　操作の説明は画面に任せる。最初に止まった場所、最初に押したボタン、迷った分岐を控える。
    1. 30秒以上進まなければ一度だけ「画面のメートル表示を探してください」と伝え、介入ありと記録する。
    2. パルスを撃った直後に「今、何が変わりましたか」と聞く。
2. **再挑戦**　本人に改善したい項目を一つ選んでもらう。選んだ理由と優先した行動を記録する。
3. **振り返り**　破線、青い輪、ゲージ回復の意味を尋ねる。聞く前に答えを見せない。

## 観察票

| 試行 | 最初の点灯まで | 経路 | 失ったハート | 迎撃 | 完走時間・評価 |
| :--- | ---: | :--- | ---: | ---: | :--- |
| 初回 | | | | | |
| 再挑戦 | | | | | |
| 別の入力機器 | | | | | |

空欄は未実施。未完走なら「中断」と場所を書き、時間をゼロにしない。参加者名やアカウント名は不要。

## 見直しの基準

- [ ] **優先度 高**　何度やっても点灯の案内と実際の射程が違う。[発射](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/Pulse)と[案内](ueasset:/Game/Skyloom/UI/WBP_RelayHUD.WBP_RelayHUD#property/HintLabel)を実装側で照合する。
- [ ] **優先度 高**　回避したのに突進が後から曲がったように見える。予告時と突進後で終点を比較する。
- [ ] **優先度 中**　自己ベストを更新したのにランクが下がった理由が分からない。被弾・迎撃・目標時間の3項目を読めたか確認する。

---

[エンジニア向けナレッジ](mdharbor-spec:SkyloomEngineering)
