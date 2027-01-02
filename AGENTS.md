# MDHarbor の作業ルール

UE 5.9 エディタプラグイン MDHarbor の開発元。Skyloom Relay は独立した 3D アクションのサンプル。作業場所には `MDHarborSample.uproject` とこのファイルのあるリポジトリのルートを指定する。提示情報だけで完結する相談では環境を調べない。

## 作業の開始と保護

- メインは [構成と責務](PROJECT_OVERVIEW.md)、あれば `.local/DEVELOPMENT_HANDOFF.md` の冒頭と「次に取り組むこと」を読む。ルートで `git rev-parse --show-toplevel`、`git status --short --branch`、`git log -3 --oneline` をまとめ、開始時の HEAD を控える。初回と場所の変更時は [ワークスペース検査](.agents/skills/mdharbordev-workflow/scripts/Development/Test-Workspace.ps1) を実行する。以降は担当箇所の差分と必要な資料に絞る。
- 現在の依頼と実際の差分を優先する。ユーザーの変更・未保存文書・下書き・アセットを保護し、移行や素材生成を繰り返さない。Engine 配下、旧ゲーム、配布物の展開先へ開発変更を反映しない。
- 説明・確認・承認依頼は日本語。ローカルの PowerShell、Git、組み込みツールを使い、Content、Saved、Intermediate、Binaries、キャッシュ、ログ、大きなバイナリを一括探索しない。調査・検証はローカルで完結させる。コード、ログ、パス、個人情報、資格情報を外部に送らない。GitHub への push、タグ作成、アップロード、公開は個別の明示依頼の範囲に限り、[GitHub 運用](.agents/skills/mdharbordev-github/SKILL.md) に従う。

## 分担

- メインは [分担手順](.agents/skills/mdharbordev-workflow/references/delegation.md) に従い、独立した実質的な作業を毎回の指示を待たずに委任する。試験と独立レビューの枠を先に確保する。見た目の発想・実装は単独でも `md_visual_impl`、画像比較・視認性レビューは `md_visual`、保存・上書きのリスク評価と公開前の独立レビューは `md_review` に任せる。案だけの依頼に画像レビューを追加しない。
- 役割名と `fork_turns="none"` を指定する。全階層でサブに Persistent と Terra を使わない。見た目の作業は Astra に限定する。役割が使えなければ理由を伝え、分担手順の代替方法を使う。
- サブは担当範囲に限り、初期調査を共有する。調査とレビューは読み取り専用。再委任は明示された場合に限る。UE・MCP 操作、ビルド、P4 試験、Git の変更操作はメイン専任。根拠・変更・検証・残件を日本語で簡潔に返す。メインは差分と報告を照合し、整合性、重大なリスクと受け入れ条件を確認する。調査のやり直しは根拠の不足・矛盾や前提の変更がある範囲に絞る。

## 作業別の参照先

- 製品・サンプル・試験・スクリプトの実装とレビューの前に [コーディング規約](Docs/CodingStandards.md) の該当節を読む。UE の命名や改名には [UE API レビュー](.agents/skills/mdharbordev-ue-api-review/SKILL.md) を使う。
- 開発手順と専門スキルの入口は [ワークフロー](.agents/skills/mdharbordev-workflow/SKILL.md)。Markdown の取り込みは [取り込みスキル](.agents/skills/mdharbor-import/SKILL.md) を使い、[対応書式](Plugins/MDHarbor/Docs/ja/Markdown.md) と実在する参照先、プレビューと差分を確認してから書き込む。
- UE・MCP 操作の前に [エディタの照合と保護](.agents/skills/mdharbordev-workflow/references/editor.md) を読む。別プロジェクトを操作しない。強制終了・破棄は禁止。実装後は特に指示がなければこのサンプルを UE 5.9 で開き、MCP を確認する。接続できなければ原因を報告する。
- [検証手順](.agents/skills/mdharbordev-workflow/references/verification.md) で差分計画と専用検査を確認し、関連試験を実行する。`git diff`、`git diff --check` とステージ済み差分を点検し、変更を目的別に分ける。個人設定、認証情報、生成物、外部ランタイムを含めない。既存のローカル引き継ぎに重要な変更・検証結果・残件を反映し、実施した検証と未確認範囲を伝える。

## ルールの更新

規約は該当する原本だけを更新し、他の入口からリンクする。役割定義には職務と権限の境界、専門スキルには判断基準と手順を書く。開発専用の `mdharbordev-*` はルートの `.agents/skills/` に置く。利用者向け `mdharbor-*` は [原本から同期](.agents/skills/mdharbordev-release-review/SKILL.md#スキルを更新する場合) する。環境固有の記録、一時コピー、非公開資料は `.local/` に置く。
