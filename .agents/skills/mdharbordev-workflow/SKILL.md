---
name: mdharbordev-workflow
description: MDHarbor と Skyloom Relay のビルド、UE Automation、MCP 往復、ローカライズ、ソース・Win64 配布物検証を行う。開発リポジトリ専用。
---

# MDHarbor 開発

## 作業前

[作業ルール](../../../AGENTS.md)の初期確認はメインが作業場所ごとに一度行う。新しい環境では [設定例](../../../.codex/config.example.toml) をローカルの `.codex/config.toml` に統合する。既存の同名キーは更新し、権限と接続先を維持する。信頼した作業ツリーの新規チャットで [役割](../../../.codex/agents/) を確認する。

独立して進められる作業は [分担手順](references/delegation.md) に従う。最初に担当範囲と試験・レビューの順序を決める。追加依頼は同じ担当を続ける条件を確認する。

## 実装

[コーディング規約](../../../Docs/CodingStandards.md) の該当節を読む。作業の判断に必要な専門手順だけを追加する。

| 作業 | 参照先 |
| --- | --- |
| UE の命名、公開 API と既存データの互換性 | [UE API レビュー](../mdharbordev-ue-api-review/SKILL.md) |
| 公開登録 API による機能追加 | [拡張](../mdharbordev-extensions/SKILL.md) |
| UI 文言と翻訳の変更 | [ローカライズ](../mdharbordev-localization/SKILL.md) |
| 不具合の切り分け、遅延の計測 | [トラブル対応](../mdharbordev-troubleshooting/SKILL.md)・[CPU 計測](../mdharbordev-profiling/SKILL.md) |
| 編集機能の受け入れ条件 | [往復](../mdharbordev-roundtrip/SKILL.md)・[表](../mdharbordev-table-qa/SKILL.md)・[画面](../mdharbordev-visual-qa/SKILL.md) |
| サンプルの挙動 | [プレイ試験](../mdharbordev-skyloom-playtest/SKILL.md) |
| 保存・上書きの危険、公開前の独立確認 | [敵対的レビュー](../mdharbordev-adversarial-review/SKILL.md) |

## 検証を選ぶ

[検証の段階と試験選択](references/verification.md) で差分計画・利用元・専用検査を照合する。UE 操作や MCP の前に [エディタの照合と保護](references/editor.md)、P4 の更新確認・取得・除外設定には [専用試験の選択](../mdharbordev-perforce/SKILL.md#試験を選ぶ) を読む。

規約・役割・開発スキルの参照は `& "$dev/Tests/Workflows/Test-DevelopmentRules.ps1"`、配布スキルの同期処理は `& "$dev/Tests/Workflows/Test-SkillCopies.ps1"` で確認する。`$dev` はルートから `./.agents/skills/mdharbordev-workflow/scripts`。

## 仕様書レビューの実演を再現する

隔離 Git と画像検証が必要な場合のみ [準備・撮影・後処理](references/review.md) を使う。

## 中間ファイルと記録

- 通常試験ではレビューコピーを作らない。Full と PublishedSheets では検査後に一時画像を消す。比較用の画像が必要な場合だけ `-Capture`、`-CaptureSheets` を明示する。
- レビューと P4 は開始時に7日以上経過した管理済みのコピーを再確認する。失敗・Showcase の調査中に残す場合は `-KeepArtifacts` を明示する。手動確認は `& "$dev/Verification/Remove-MDHarborReviewArtifacts.ps1"`、適用は同じ実行に `-Apply` を追加する。対象が不明、変更済み、保持指定、リンク、使用中なら触れない。旧形式は `-IncludeLegacy` でも確認のみ。
- 長く残すのは再現操作、入力の特徴、言語、検証した条件、観測値と未確認事項。再利用する知見は既存の [検証手順](../../../Docs/Verification-ja.md) かトラブル一覧、環境固有の結果は既存のローカル引き継ぎに追記する。実行ごとのフォルダやログの写しを増やさない。

## GitHub と配布物

- README や配布案内は `& "$dev/Tests/Distribution/Test-ReadmeLinks.ps1"` でローカル参照と見出しを調べる。`-SampleArchivePath` を指定するとサンプル ZIP 内も確認できる。
- 利用者向けスキルの同期、版の更新、公開候補と ZIP の検査は [配布レビュー](../mdharbordev-release-review/SKILL.md) に従う。
- PR・Actions・公開済み配布物の照合は [GitHub 運用](../mdharbordev-github/SKILL.md)、日英ページや動画の実表示は [GitHub 表示確認](../mdharbordev-github-visual-qa/SKILL.md)、初めて使う人の導入判断は [初見レビュー](../mdharbordev-first-visit/SKILL.md) を使う。
