# Editing a playtest plan in MDHarbor

[Download English MP4 (21 MB)](https://github.com/OKKU-Okuda/MDHarbor/raw/refs/heads/main/Docs/Showcase/MDHarbor.en.mp4) · [日本語版 MP4 をダウンロード（20 MB）](https://github.com/OKKU-Okuda/MDHarbor/raw/refs/heads/main/Docs/Showcase/MDHarbor.ja.mp4) · [Project](../../README.md) · [日本語トップ](../../README_ja.md)

Offline, open [MDHarbor.en.mp4](MDHarbor.en.mp4) in this folder. オフラインでは同じフォルダの [MDHarbor.ja.mp4](MDHarbor.ja.mp4) を開いてください。

Change the trial radius in the playtest plan, add a diagram and follow the tuning asset back to the edited sheet.

テスト用の半径を変えて図を追加し、調整用アセットから仕様書の該当行へ戻ります。

## Before changing Pulse · パルスの仕様を変える前に

[Download the illustrated AI workflow (21s, English MP4)](https://github.com/OKKU-Okuda/MDHarbor/raw/refs/heads/main/Docs/Showcase/MDHarbor-agent.en.mp4) · [Offline copy](MDHarbor-agent.en.mp4)

Which playtest notes should you revisit when the range changes? The clip combines Unreal Editor footage with an illustrated `FindBacklinks` lookup. In the Skyloom design document, the three English links are in [Controls](../../MDHarborDocs/Skyloom/Sheets/Controls.en.md), [Play](../../MDHarborDocs/Skyloom/Sheets/Play.en.md) and [Playtest](../../MDHarborDocs/Skyloom/Sheets/Playtest.en.md). Try the [read-only prompt](../../README.md#pulse-review) with Unreal MCP.

射程を変える前に、どのテスト項目を見直すかを調べます。UE の操作映像に、Skyloom の企画仕様書の英語版にある3つの参照を使った検索例を重ねました。AI への依頼と結果は図解です。[日本語の依頼例](../../README_ja.md#pulse-review)も試せます。

## Chapters for the full 70-second demo · 本編（70秒）のチャプター

| Time | In Unreal Editor | UE での操作 |
| --- | --- | --- |
| 0:00 | Type “Fire one pulse.” and make “one pulse” bold. | 「パルスを1回撃つ。」と入力し、「パルス」を太字にします。 |
| 0:04 | Set the trial radius to 550 cm and open the split view. | 表の半径を 400 cm から 550 cm に変更し、原文とプレビューを並べます。 |
| 0:08 | Add a row for dash recovery and check off a task. | 表に「ダッシュ回復」の行を追加し、試遊項目にチェックを入れます。 |
| 0:14 | Open `Ctrl+K` and pick `DA_RelayTuning → Pulse Radius` as a property card. | `Ctrl+K` の「参照」で `DA_RelayTuning` のプロパティ `Pulse Radius` を選び、カードを挿入します。 |
| 0:20 | Change the card to an inline link. | カードを選び、表示形式をインラインに変えます。 |
| 0:22 | Link the words “courier’s pulse” to the `Pulse` function on `BP_Courier`. | 文中の「配達ロボのパルス」に `BP_Courier` の関数 `Pulse` をリンクします。 |
| 0:28 | Use `/h2` to insert a heading. | `/h2` で「点灯の流れ」という見出しを作ります。 |
| 0:32 | Insert a map with `/image` and drag the handle to halve its width. | `/image` で地図を挿入し、ハンドルをドラッグして幅を半分にします。 |
| 0:36 | Use `/mermaid` and write both branches of a range check. | `/mermaid` で、射程内なら点灯し、届かなければ近づく分岐を書きます。 |
| 0:44 | Switch to Markdown source and add the radius to the heading. | Markdown 原文で見出しに「550 cm」を書き足し、見たまま編集に戻ります。 |
| 0:48 | Save and read the finished sheet. | 保存してそのまま同じシートを読みます。 |
| 0:51 | Follow a link in Quick Preview. | クイックプレビューでリンクをたどります。 |
| 0:54 | Right-click `DA_RelayTuning` and choose the entry for `PulseRadius`. | アセットを右クリックし、「関連する仕様書を開く」から半径の記載へ移動します。 |
| 1:00 | Hover over both links to see `float` and `void Pulse()`. | 2つのリンクに順にマウスを合わせ、型 `float` と関数の宣言 `void Pulse()` を確認します。 |
| 1:06 | Open the playtest checklist and watch the Git status update in the sidebar. | 「試遊チェック」を開くと、右側に Git の更新状況が表示されます。 |

Both silent clips run for 70 seconds at 1920 × 1080 and 30 fps. The opening edits play at double speed. An automated Unreal Editor session captured the editing states, tooltips and revision status. Zoom, pointer motion and focus highlights were added in editing. The image was supplied directly to the import command. Table edits change the plan only. Diagram previews use the optional [Mermaid extension](../../Plugins/MDHarbor/Docs/en/Guide.md).

日英ともに70秒、フルHD、30fps、音声なしです。冒頭の編集操作は2倍速です。UE の自動操作で編集画面、ツールチップ、更新状況を収録し、拡大表示、ポインター、強調枠を加えました。画像は取り込み処理に直接渡しています。表の変更は仕様書だけに反映されます。図の表示には任意の [Mermaid 拡張](../../Plugins/MDHarbor/Docs/ja/Guide.md)を使っています。

The recording uses a disposable Git repository. The check compares with the last fetched upstream. Fetch in your Git client first to include newer commits. With [Perforce](../../Plugins/MDHarbor/Docs/en/SourceControl.md), opening a synced sheet checks depot status. Getting the latest revision is a separate action.

実演は一時的な Git リポジトリで行いました。Git は最後に取得した追跡先と比較するため、最新の変更を含めるには先に Git クライアントでフェッチします。[Perforce（P4）](../../Plugins/MDHarbor/Docs/ja/SourceControl.md)では同期済みのシートとデポの版を照合します。最新版の取得は利用者が選んだときだけ行います。
