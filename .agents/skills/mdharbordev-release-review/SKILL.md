---
name: mdharbordev-release-review
description: MDHarbor の配布準備とスキル更新をプロのリリース担当者の視点で監査する。ルートとプラグインのスキル差分、旧版認識、ZIP の構成、第三者表記、生成物・個人情報の混入を調べる。
---

# 公開する範囲を先に分ける

[配布方針](../../../Docs/Distribution-ja.md) と `MDHarbor.uplugin`、`Config/FilterPlugin.ini`、ルートの `.gitignore` と `.gitattributes` を照合する。Git 履歴、プラグイン単体のソース、サンプル同梱のソース、ビルド済みプラグインは公開範囲が異なる。ローカル生成と確認だけで完結できる手順を選ぶ。push、タグ、外部へのアップロードは個別の明示依頼がある場合だけ行う。

## スキルを更新する場合

1. 利用者向けの `mdharbor-*` はプラグインの `.agents/skills` と `.claude/skills` が原本。ルートにも同じ相対パスで置く。開発用の `mdharbordev-*` はルートの `.agents/skills` だけに置く。
2. 下の検査でフォルダ名と呼び出し名の一致、配布対象、ルートのコピー、UTF-8、SHA-256 を確認する。差分があれば手元の編集を保護し、内容を先にレビューする。出力されたハッシュを無条件で登録しない。

```powershell
& './.agents/skills/mdharbordev-release-review/scripts/Get-SkillFingerprints.ps1' |
    Format-List Path, SHA256, MatchesProject
```

3. `Plugins/MDHarbor/Source/MDHarbor/Private/Settings/Skills/MDHarborSkillPlan.cpp` の該当ファイルだけを更新する。旧配布版の指紋は同じクライアント、スキル、ファイルの `Previous` に残す。独自編集を既知の旧版と誤認させない。新しいスキルを加える場合は設定画面、8 言語のガイドと翻訳、パッケージの同梱リスト、除外規則も照合する。
4. `MDHarbor.Workspace.Skills.` を実行し、初回導入、既知の旧版、未導入時に通知しないこと、手元の編集、再確認までの変更、片方のクライアントだけの反映を確認する。配布する PowerShell は Windows PowerShell 5.1 と 7 で検証する。

## 配布前の敵対的チェック

- 日常の差分検証と公開前の検証を分ける。公開前は [検証手順](../../../Docs/Verification-ja.md) の日英 Full、専用 Git・P4、対象の MCP・配布物検査を同じソースで実施する。既に同じ条件で通した検査は使い回し、変更が入った箇所は再確認する。記録はテキストにまとめ、新しい検証フォルダを公開候補に残さない。
- ローカルの開発ブランチ、過去の候補、公開済みの履歴を区別する。既存の参照を移動・削除しない。公開済みのブランチがある場合は公開履歴を継承する。公開先の履歴が未確認なら、独立候補の準備とローカル照合までにとどめる。
- 初回公開用に履歴を分離した場合だけ、対象のチェックアウトで `& './.agents/skills/mdharbordev-workflow/scripts/Development/Test-Workspace.ps1' -InitialRelease` を実行する。親コミットの有無を調べ、著者とコミッターの公開名・メールも確認する。通常の更新では既存の公開履歴を保つ。
- ZIP を作る前に、公開候補の完全なチェックアウトで `& './.agents/skills/mdharbordev-workflow/scripts/Tests/Distribution/Test-ReleaseArchives.ps1' -TreeOnly` を実行する。別の作業ツリーは `-RepositoryRoot` で指定できる。表示されたコミット ID と版を記録する。検査対象はそのコミットのファイル名と主要なテキスト形式で、未コミットの変更・以前の履歴・画像や音声の内容は別途確認する。
- `git ls-tree -r --name-only HEAD` で公開予定の一覧を点検する。配布 ZIP から除外したファイルも、タグが指すコミットには残り得る。ブランチやタグを一括で送信しない。
- `git status --short`、`git diff --check`、`git diff --cached --check` と追跡済みファイルを確認する。除外規則を追加しても追跡済みの内容や過去の履歴は消えない。資格情報、個人パス、ローカル文書、下書き、外部ランタイムを見つけたら内容を再掲せず対象と影響を明示する。
- 版とエンジン、対応プラットフォーム、必須 DLL とモジュール一覧、ライセンス、SHA-256 を検査する。ZIP 内の重複や意図しない親パス、展開後のフォルダ階層、隠しスキル、ボリューム名や日本語を含むパスでの再現性も確認する。
- 既存リリースを上書きせず、別の空ディレクトリで利用者の導入手順を試す。ビルド済み版での起動確認と、ソースから再ビルドして通った結果を区別する。失敗条件を削ったり、未確認の署名・実機・公開結果を成功と扱ったりしない。
- GitHub の配布ページや `main` 固定のガイドリンクが公開先でどの版を開くか確認する。リリースの下書きはアップロードの承認後に限る。公開タグの指すコミットと検証済みコミットが一致しない場合は中止し、同名のブランチで代用しない。
