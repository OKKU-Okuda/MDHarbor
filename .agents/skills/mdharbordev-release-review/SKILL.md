---
name: mdharbordev-release-review
description: MDHarbor の配布準備とスキル更新をプロのリリース担当者の視点で監査する。ルートとプラグインのスキル差分、旧版認識、ZIP の構成、第三者表記、生成物・個人情報の混入を調べる。
---

# 公開する範囲を先に分ける

[配布方針](../../../Docs/Distribution-ja.md) と `MDHarbor.uplugin`、`Config/FilterPlugin.ini`、ルートの `.gitignore` と `.gitattributes` を照合する。Git 履歴、プラグイン単体のソース、サンプル同梱のソース、ビルド済みプラグインは公開範囲が異なる。ローカル生成と確認だけで完結できる手順を選ぶ。公開の権限は [作業ルール](../../../AGENTS.md#作業の開始と保護) に従う。

## スキルを更新する場合

1. 編集元は `Plugins/MDHarbor/.agents/skills/`。ルートの Codex 用コピーと、プラグイン・ルートの Claude 用本文は同期で更新する。開発用 `mdharbordev-*` と利用者の導入先は対象外。
2. 開発ツリーのルートで次のプレビューを実行する。原本の差分と更新先を確認し、反映する場合だけ同じコマンドに `-Apply` を付ける。編集済み・欠損・未追跡の宛先などで停止したら手元の変更を保護して差分を調べる。新しいファイルは配布一覧と全配置を別途レビューする。

```powershell
& './.agents/skills/mdharbordev-release-review/scripts/Sync-SkillCopies.ps1'
```

反映後は次の検査で配布対象、フォルダ名と呼び出し名、コピー、UTF-8、SHA-256 を照合する。出力を無条件で登録しない。

```powershell
& './.agents/skills/mdharbordev-release-review/scripts/Get-SkillFingerprints.ps1' |
    Format-List Path, SHA256, MatchesProject
```

3. `Plugins/MDHarbor/Source/MDHarbor/Private/Settings/Skills/MDHarborSkillPlan.cpp` の該当ファイルだけを更新する。旧配布版の指紋は同じクライアント、スキル、ファイルの `Previous` に残す。独自編集を既知の旧版と誤認させない。新しいスキルを加える場合は設定画面、8 言語のガイドと翻訳、パッケージの同梱リスト、除外規則も照合する。
4. `MDHarbor.Workspace.Skills.` を実行し、初回導入、既知の旧版、未導入時に通知しないこと、手元の編集、再確認までの変更、片方のクライアントだけの反映を確認する。配布する PowerShell は Windows PowerShell 5.1 と 7 で検証する。

## 版と ZIP の変更を判定する

- 版の入力元は `Plugins/MDHarbor/MDHarbor.uplugin` の `VersionName` と整数の `Version`。リポジトリのルートで `$dev = './.agents/skills/mdharbordev-workflow/scripts'` として `& "$dev/Distribution/Sync-ReleaseVersion.ps1"` を実行する。版を上げる場合だけ `-Apply` で設定、変更履歴の表題と日英 README を同期し、変更履歴の本文は自分で書く。対象エディタも変わる場合は実測した `BuildId` を `-EditorBuild` に渡す。公開前に直リンク先が公開済みか、同じリリースで提供されるか確認する。
- `$plan = & "$dev/Test-Skyloom.ps1" -Changed -BaseRef $base -PlanOnly` で比較する。PR なら分岐元、配布更新なら前回配布したタグを `$base` に指定する。`$plan.impact.archives` が再作成の候補。`$plan.impact.reasons | Select-Object path,archives,archiveReason` で根拠を確認する。
- `PluginSource` はプラグインソース、`PluginWin64` はビルド済み版、`SampleSource` はサンプル。変更が同梱範囲外でも `impact.checks` を確認する。配布一覧、除外規則、ビルド環境に不明点があれば全対象を見直す。新しいリリースでは3種すべてを候補コミットと照合する。公開済みの ZIP はそのタグで検証する。

## 配布前の敵対的チェック

- [公開前の検証](../mdharbordev-workflow/references/verification.md) は同じ候補のクリーンなツリーで行う。新しい仕様書やアセットを追加したら `SamplePayload.txt` を見直す。既に同じ条件で通した検査は使い回し、変更が入った箇所は再確認する。記録はテキストにまとめ、新しい検証フォルダを公開候補に残さない。
- [GitHub 運用](../mdharbordev-github/SKILL.md) に沿って公開 main、PR、必須チェックと配布タグの指すコミットを確認する。
- ZIP を作る前に、公開候補の完全なチェックアウトで `& './.agents/skills/mdharbordev-workflow/scripts/Tests/Distribution/Test-ReleaseArchives.ps1' -TreeOnly` を実行する。別の作業ツリーは `-RepositoryRoot` で指定できる。表示されたコミット ID と版を記録する。検査対象はそのコミットのファイル名と主要なテキスト形式で、未コミットの変更・以前の履歴・画像や音声の内容は別途確認する。
- `git ls-tree -r --name-only HEAD` で公開予定の一覧を点検する。配布 ZIP から除外したファイルも、タグが指すコミットには残り得る。ブランチやタグを一括で送信しない。
- `git status --short`、`git diff --check`、`git diff --cached --check` と追跡済みファイルを確認する。除外規則を追加しても追跡済みの内容や過去の履歴は消えない。資格情報、個人パス、ローカル文書、下書き、外部ランタイムを見つけたら内容を再掲せず対象と影響を明示する。
- 版とエンジン、対応プラットフォーム、必須 DLL とモジュール一覧、ライセンス、SHA-256 を検査する。ZIP 内の重複や意図しない親パス、展開後のフォルダ階層、隠しスキル、ボリューム名や日本語を含むパスでの再現性も確認する。
- 既存リリースを上書きせず、別の空ディレクトリで利用者の導入手順を試す。ビルド済み版での起動確認と、ソースから再ビルドして通った結果を区別する。失敗条件を削ったり、未確認の署名・実機・公開結果を成功と扱ったりしない。
- GitHub の配布ページや `main` 固定のガイドリンクが公開先でどの版を開くか確認する。リリースの下書きはアップロードの承認後に限る。公開タグの指すコミットと検証済みコミットが一致しない場合は中止し、同名のブランチで代用しない。
