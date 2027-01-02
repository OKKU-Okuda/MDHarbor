# MDHarbor のインストールと配布手順

[English](Distribution.md) · [ホーム](../README_ja.md) · [検証方法](Verification-ja.md)

## 配布するものを選ぶ

[ダウンロード一覧](../README_ja.md#mdharbor-を導入する)で、対応するエディタのビルド ID と ZIP の名前を確認できます。

| 目的 | 推奨する配布物 | 展開したときの入口 |
| --- | --- | --- |
| 対応する Win64 エディタですぐ試す | ビルド済みプラグイン（Win64） | `MDHarbor/MDHarbor.uplugin` |
| 既存のUE 5.9 C++プロジェクトで使う | プラグインのソース | `MDHarbor/MDHarbor.uplugin` |
| アセット連携や見たまま編集を試す | サンプルのソース（プラグイン同梱） | `MDHarborSample/.agents/skills/mdharbordev-workflow/scripts/Start-Skyloom.bat` |
| ソースと作り方を調べる | 同じサンプルZIP | `Source/`、`MDHarborDocs/`、`.agents/skills/mdharbordev-workflow/scripts/` |

サンプルとプラグインのソース版には UE 5.9 と C++ のビルド環境が必要です。サンプルにはプラグインが入っています。既存のプロジェクトに導入する場合は、エディタを閉じてから `Plugins` に展開し、`Plugins/MDHarbor/MDHarbor.uplugin` があることを確認します。

ビルド済み版では、プロジェクト内の `Plugins/MDHarbor/Binaries/Win64/UnrealEditor.modules` と UE のインストール先の `Engine/Binaries/Win64/UnrealEditor.modules` を開き、`BuildId` を比べます。一致しない場合は、ビルド済み版をフォルダごと退避してソース版を展開します。ソース版ではプロジェクトの Editor ターゲットをビルドしてください。

## 同梱するファイル

- プラグインの全ソースとリソースは [Plugins/MDHarbor](../Plugins/MDHarbor) に収めます。ゲームモジュールからエディタのクラスは参照しません。
- ゲームと関連する仕様書は [MDHarborDocs/Skyloom](../MDHarborDocs/Skyloom) に、実装資料は [SkyloomEngineering](../MDHarborDocs/SkyloomEngineering) に、操作練習は [MDHarborDocs/Workshop](../MDHarborDocs/Workshop) に置きます。非公開プロジェクトの履歴、レベルや本番仕様書を含めません。
- リリース用ツールはコミット済みファイルだけを読みます。プラグイン単体のZIPを検査してから、内容を変えずにサンプルの `Plugins` へ入れます。エディタの個人設定、接続情報、チャット、下書き、ログ、ビルド生成物を除外します。
- プラグインには `mdharbor-*` で始まる[利用者向けスキル4件](../Plugins/MDHarbor/Docs/ja/Skills.md)を同梱し、リポジトリのルートにも同じものを置きます。`mdharbordev-*` で始まる開発用スキルはルート専用です。サンプル ZIP には開発用ツールのうち必要なスクリプトだけを含めます。
- MCP の自動起動設定や AI クライアントごとの個人設定は ZIP に含めません。
- SVGはUEの着色用の白い形状を保持し、ブラウザ表示ではスタイル指定で色を変えます。[Edgeの実表示一覧](Images/EdgeIcons.png) で錨、太字、本を含む全95点を確認できます。プラグイン一覧には[128ピクセルのアイコン](../Plugins/MDHarbor/Resources/Icon128.png)を使います。

サンプルのゲーム素材、シート、添付、`Docs` 以下の資料は [SamplePayload.txt](../.agents/skills/mdharbordev-workflow/scripts/Distribution/SamplePayload.txt) に記載したファイルだけを入れます。`Docs/`、`MDHarborDocs/`、`Content/Skyloom/` に一覧外のファイルをコミットすると、許可済みのライブラリ設定、テンプレート、開発用の `Docs/CodingStandards.md` を除き、公開前検査が失敗します。コーディング規約は開発専用スキルを参照するため、Git だけで公開します。個人用メモや作業中の素材は `.local/` に置いてください。配布対象を増やしたら内容と由来を確認し、一覧に追加します。Windows用の `Start-Skyloom.bat` はZIPでもCRLFになります。

リポジトリとサンプル ZIP の `Docs/Showcase` に[操作デモとチャプター](Showcase/README.md)を収録しています。プラグイン単体に動画やゲームは含めません。Windows がダウンロードしたファイルの実行を制限する場合は、[ZIP の検証](Verification-ja.md)と内容の確認を先に行ってください。実行ポリシーを変更せず、手動でもビルドできます。

## ローカルでの作成

変更をレビューしてコミットした後、差分のないリポジトリのルートで PowerShell を開きます。配布 ZIP には Git の履歴が含まれません。タグを付ける前に `git ls-tree -r --name-only HEAD` でも公開範囲を確認してください。ZIP から除外したファイルも、コミットに含まれていればタグから参照できます。

リポジトリで版を上げるときは、まず `Plugins/MDHarbor/MDHarbor.uplugin` の `VersionName` と整数の `Version` を更新します。次に下の `Sync-ReleaseVersion.ps1` に `-Apply` を付けて、プロジェクト設定、変更履歴の表題、日英の README を同期します。ビルド済み版の対象が変わる場合は、検証した `BuildId` を `-EditorBuild` に渡します。変更履歴の本文を追記し、差分をレビューしてコミットしたら、次のコマンドで検査します。

```powershell
& .\.agents\skills\mdharbordev-workflow\scripts\Development\Test-Workspace.ps1
& .\.agents\skills\mdharbordev-workflow\scripts\Distribution\Sync-ReleaseVersion.ps1
& .\.agents\skills\mdharbordev-workflow\scripts\Tests\Distribution\Test-ReadmeLinks.ps1
& .\.agents\skills\mdharbordev-workflow\scripts\Tests\Distribution\Test-ReleaseArchives.ps1 -TreeOnly
$plugin = & .\.agents\skills\mdharbordev-workflow\scripts\Distribution\New-SourceArchive.ps1 -OutputDirectory .\Packages
$sample = & .\.agents\skills\mdharbordev-workflow\scripts\Distribution\New-SampleArchive.ps1 -ArchivePath $plugin.archive -OutputDirectory .\Packages
$sample | Select-Object version, files, pluginFiles, assets, verified
& .\.agents\skills\mdharbordev-workflow\scripts\Tests\Distribution\Test-ReadmeLinks.ps1 -SampleArchivePath $sample.archive
$release = './.agents/skills/mdharbordev-workflow/scripts/Distribution'
$binary = & "$release/New-BinaryArchive.ps1" -BuildRoot D:\MDHarborBuild -ArchivePath $plugin.archive -OutputDirectory ./Packages
& "$release/Sync-ReleaseVersion.ps1" -EditorBuild $binary.editorBuild
& "$release/New-ReleaseDraft.ps1" -Directory ./Packages
```

同名ファイルが存在すると中断します。再検証では `Packages` の下に新しい出力フォルダを指定します。各ZIPと同じ場所に `.sha256` ができます。検査にはパッケージの展開、UEアセットと翻訳のヘッダ、文書の添付一覧、秘密情報のパターン、プラグインのファイル照合が含まれます。

## 公開を判断する前に

1. 空のフォルダでサンプルを展開し、[検証手順](Verification-ja.md) を実行します。
2. 文書、添付画像、バイナリの由来、ライセンス表示、作者表記を目視でも確認します。機械的な検査だけで権利関係や個人情報の完全な判定はできません。
3. プラグインだけを公開する場合は、プラグイン単体のZIPを使います。サンプルの公開範囲と、履歴を含むリポジトリの公開範囲は別途判断します。

上記の処理はローカルのファイル作成で完結します。リモート登録、タグ付け、push、GitHub Releaseの作成は行いません。

## GitHub Releases

DLL に開発者のパスが残らないよう、`-BuildRoot` はローカル固定ドライブ直下の `MDHarborBuild` を指定します。例の `D:` は利用できるドライブに読み替えてください。作業ディレクトリは検証用に残ります。

最初に `New-SourceArchive.ps1` がコミット済みのプラグインを選びます。`New-BinaryArchive.ps1` は検証済み ZIP を新規フォルダに展開し、UE 5.9 の `RunUAT BuildPlugin` で Win64 Editor 用 DLL をビルドします。同じ UE バージョンでもビルド ID が違う場合にはソース版を使います。成果物にはプラグインのソース、各 DLL とモジュール情報、翻訳、ガイド、配布用スキルを含めます。PDB、開発中の中間ファイル、Mermaid ランタイムは除外します。

`New-ReleaseDraft.ps1` は既定ではオフラインで 3 種類の ZIP と SHA-256 の組を確認します。サンプルと Win64 版に含まれるプラグインをソース版に照合し、入力ファイルと配布一覧が同じコミットのものかを検査します。公開用コミットと同じ `vX.Y.Z` タグが既に GitHub にあり、アップロードの承認を得た場合だけ `-Upload` を指定します。GitHub CLI で下書きに 6 ファイルを添付します。公開は GitHub 上の別操作です。公開時または手動で [MDHarbor release audit](https://github.com/OKKU-Okuda/MDHarbor/actions/workflows/verify-release.yml) がハッシュと内容を読み取り専用で再検査します。ビルド機を公開リポジトリのランナーに登録する必要はありません。

旧版を手動で再検査するときは、その版の信頼できるワークフローを選び、同じ版のタグを指定してください。照合に使う画像やアイコンのハッシュは、版によって異なることがあります。
