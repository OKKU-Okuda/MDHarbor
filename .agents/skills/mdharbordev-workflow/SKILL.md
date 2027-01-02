---
name: mdharbordev-workflow
description: MDHarbor と Skyloom Relay のビルド、UE Automation、MCP 往復、ローカライズ、ソース・Win64 配布物検証を行う。開発リポジトリ専用。
---

# MDHarbor 開発

## 作業前

[作業ルール](../../../AGENTS.md)の初期確認はメインが作業場所ごとに一度行う。新しい環境では [設定例](../../../.codex/config.example.toml) をローカルの `.codex/config.toml` に統合する。既存の同名キーは更新し、権限と接続先を維持する。信頼した作業ツリーの新規チャットで [役割](../../../.codex/agents/) を確認する。

## 分担と統合

- メインは受け入れ条件、担当ファイル、前提、禁止操作を短く渡す。全履歴・ログは渡さない。まず独立した大きな作業を並列に進め、自分も別の作業を進める。サブは担当外の作業に広げない。再委任は親の指定と残りの深さ・枠を確認する。
- 同じ入力の比較、同じコマンドの条件違いは一括処理する。親が取得済みの根拠は使い回す。同じファイルの編集は直列にする。実装と試験を分けるならインターフェースと期待値を先に共有する。
- 一定の置換や既存パターンの試験追加は `md_patch`。設計判断が要る実装は `md_worker`、独自の再現条件やデータ保護の回帰試験は `md_tests`。例えば Slate の変更では `md_visual_impl` に表示部分を任せ、独立したテストファイルだけを試験担当に渡す。画像比較は解像度・言語・状態を揃える。
- サブの返答は結論、ファイルと根拠、実施した検査、残件に絞る。長い結果はまずローカルで集計し、別作業と並行できるときだけ `md_results` に渡す。未確認や失敗を省かない。
- メインは差分と根拠を照合し、担当間の矛盾や未確認のリスクに集中する。受け入れ条件と必要な検証を満たしたら完了し、範囲外の改善は提案に留める。

### 修正を依頼するとき

1. 修正箇所や不足している証拠が明確なら、元の担当に期待値と実際の差だけを返す。同じ失敗を繰り返す、または原因や設計の判断が割れる場合は、未解決の部分だけを一段上げて引き継ぐ。
2. モデルと推論量は一度に片方だけ変える。例えば通常実装は Astra 6.3 Medium → High、定型修正で設計判断が必要になった場合は Sol 6.2 High → Astra 6.3 High。見た目は Astra のまま、サブに Persistent と Terra は使わない。
3. 役割の設定は固定。元の担当の編集終了を確認し、別名の新規サブに `fork_turns="none"` で渡す。希望の設定と職務が一致する役割がなければ役割名を省き、元の TOML の指示・編集範囲とともにモデルと推論量を明示する。例えば `md_worker` の再検討は `model="gpt-6.3-astra"`、`reasoning_effort="high"`。読み取り専用の担当に修正はさせない。
4. 引き継ぐのは差分、再現条件、試したこと、未解決点。修正と波及先を再検証し、前提が崩れたら範囲を広げる。なお解決しなければ、メインが根拠と方針を見直す。

## 実装

C++、試験コード、ログ、翻訳を変更する前に [実装規約](references/implementation.md) を読む。既知の症状は [トラブル対応](../mdharbordev-troubleshooting/SKILL.md)、新機能は [往復](../mdharbordev-roundtrip/SKILL.md)・[表](../mdharbordev-table-qa/SKILL.md)・[画面](../mdharbordev-visual-qa/SKILL.md) から該当するものを使う。

## 検証を選ぶ

以下は作業段階。スクリプトの `-Suite` 名とは区別する。ユーザーが求めた検査と変更に必要な検査は、段階を問わず実施する。

| 段階 | 条件と実行内容 |
| --- | --- |
| Development | 日常の変更。下記の計画と利用元を確認し、同じ引数から `-PlanOnly` を外して実行する。専用検査を忘れない。 |
| Integration | 機能横断、共有処理、影響不明。変更を合わせた計画で依存先を検証する。未知・共通基盤は全自動試験と実プレイへ広げ、影響する実環境の試験も加える。 |
| Release | 公開・配布の判定。同じ候補で日英 `-Suite Full`、専用 Git・P4、必要な MCP・実描画・実 PIE・配布検証を [配布レビュー](../mdharbordev-release-review/SKILL.md) に沿って行う。 |

```powershell
$dev = './.agents/skills/mdharbordev-workflow/scripts'
$plan = & "$dev/Test-Skyloom.ps1" -Changed -PlanOnly
$plan | Select-Object processes,play,withoutFixture,@{n='count';e={$_.expected.Count}}
$plan.impact | Select-Object fallback,checks,archives
```

- コミット後は計画と実行の両方に `-BaseRef` で作業前の HEAD を渡す。個別の計画比較は `foreach` で `-ChangedPaths` を1パスずつ渡し、同じシェルで `expected` と選択理由を照合する。結合した実行と区別する。
- `impact.checks` は実行候補。文字列を自動実行しない。計画、`NoUESelected`、`withoutFixture` の専用環境は実行成功に数えない。同じ入力・ビルド・環境・言語で確認済みの検査は重複させない。失敗、中断、未開始を分ける。
- UE のビルドと新規起動は別コピーでも重ねない。起動待ちと試験時間を分ける。[実行手順と失敗時の確認](references/verification.md) は UE 実行・MCP・計測・専用検査の前に該当節を読む。通常は CPU トレースを無効にする。

## 仕様書レビューの実演を再現する

隔離 Git と画像検証が必要な場合のみ [準備・撮影・後処理](references/review.md) を使う。

## 中間ファイルと記録

- 通常試験ではレビューコピーを作らない。Full と PublishedSheets では検査後に一時画像を消す。比較用の画像が必要な場合だけ `-Capture`、`-CaptureSheets` を明示する。
- レビューと P4 は開始時に7日以上経過した管理済みのコピーを再確認する。失敗・Showcase の調査中に残す場合は `-KeepArtifacts` を明示する。手動確認は `& "$dev/Verification/Remove-MDHarborReviewArtifacts.ps1"`、適用は同じ実行に `-Apply` を追加する。対象が不明、変更済み、保持指定、リンク、使用中なら触れない。旧形式は `-IncludeLegacy` でも確認のみ。
- 長く残すのは再現操作、入力の特徴、言語、検証した条件、観測値と未確認事項。再利用する知見は既存の [検証手順](../../../Docs/Verification-ja.md) かトラブル一覧、環境固有の結果は既存のローカル引き継ぎに追記する。実行ごとのフォルダやログの写しを増やさない。

## Perforce の再現試験

P4 の自動確認・同期・除外規則を変更したら [mdharbordev-perforce](../mdharbordev-perforce/SKILL.md) を使う。日常は Quick で8件をまとめて試し、公開前は Full で CRLF と LF の隔離デポも検証する。通常の `Test-Skyloom.ps1 -Suite Full` には実デポ試験を含めない。

## GitHub と配布物

- README や配布案内は `& "$dev/Tests/Distribution/Test-ReadmeLinks.ps1"` でローカル参照と見出しを調べる。`-SampleArchivePath` を指定するとサンプル ZIP 内も確認できる。版とリンク先の同期は [配布レビュー](../mdharbordev-release-review/SKILL.md) に従う。
- PR・Actions・公開済み配布物の照合は [GitHub 運用](../mdharbordev-github/SKILL.md)、日英ページや動画の実表示は [GitHub 表示確認](../mdharbordev-github-visual-qa/SKILL.md)、初めて使う人の導入判断は [初見レビュー](../mdharbordev-first-visit/SKILL.md) を使う。

## 配布前

`Docs/Distribution-ja.md` に沿ってコミット済みのクリーンなツリーから `scripts/Distribution` のスクリプトでローカル生成する。SamplePayload.txt は新しい仕様書やアセットの追加時に見直す。SHA-256、展開先での動作、隠しスキル、私的ファイルの除外を確認する。タグ作成、push、外部アップロードにはそれぞれ明示依頼が必要。
