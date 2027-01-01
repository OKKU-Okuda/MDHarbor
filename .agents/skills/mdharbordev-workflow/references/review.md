# 仕様書レビューの実演を再現する

Windows PowerShell 5.1 または PowerShell 7、Git for Windows 64 ビットと UE 5.9 の Win64 Development Editor ビルドを使う。未ビルドなら保存状況を確認して対象エディタを通常終了し、`& "$dev/Start-Skyloom.ps1" -Mode Build` を実行する。

まずルートで次を実行する。`-PrepareOnly` はコピーとローカル Git の準備までを検証する。UE は起動しない。`IncomingFiles` に日英の `Check` シートだけが並び、`EditorRan` が偽であることを確認する。

```powershell
$review = './.agents/skills/mdharbordev-workflow/scripts/Verification/Test-MDHarborReviewWorkflow.ps1'
$plan = & $review -Culture ja -PrepareOnly
$plan | Select-Object Prepared,EditorRan,IncomingFiles,ArtifactsRetained,CleanupAction
```

描画できる環境で次を実行すると、`MDHarbor.Slate.ReviewWorkflow` が編集、保存、言語切替、プレビュー、参照先の確認、Git 比較をオフスクリーンで試す。MCP 接続は不要。英語版は `-Culture en` に変更する。UE の場所を指定する場合は `-EngineRoot` にインストール先を渡す。

```powershell
$result = & $review -Culture ja
$result | Select-Object EditorRan,Images,ExpectedImages,ArtifactsRetained,CleanupAction
```

専用履歴が必要なときだけ `.local/review-<ID>/Project` に [日英の実演用文書](../scripts/Tests/Fixtures/Review) と公開サンプルの必要なファイルを複製する。コピー内の `local` で同じリポジトリの `review` を追跡し、リモート、本人の Git 設定と元の文書には触れない。

成功時は射程 550 cm、入力した文の強調、PNG の枚数（日本語24枚、英語31枚）を検証する。通常と `-PrepareOnly` では成功後にコピーを解放し、`ArtifactsRetained=False` と `CleanupAction=Removed` を返す。失敗時は `ReviewWorkflow.log` の最初の異常と操作段階を調べる。画像を比較したい場合だけ `-KeepArtifacts` を指定する。

拡張実演の自動確認は `-Culture ja -Showcase -VerifyOnly` と `-Culture en -Showcase -VerifyOnly` を使う。日本語158枚と英語165枚を検証し、成功したコピーを解放する。動画制作や目視用の出力が必要な場合だけ `-VerifyOnly` を外す。

`-Showcase` を追加すると、検証済みローカル Mermaid を使って、`Ctrl+K` からプロパティと関数の挿入、カードからインラインへの変更、`/h2`・`/image`・`/mermaid`、画像のドラッグ、分岐ごとの実描画、保存後の閲覧、実アセットから該当行への移動も撮影する。`Images` と `ExpectedImages` を照合する。`PropertyResult` と `FunctionResult` で選んだメンバーが `HoverProperty` と `HoverFunction` で同じ型・関数宣言を示すか確認する。`FlowDecision`・`FlowYes`・`FlowReady` で図が進むこと、`Raw` で原文、`VisualAgain` で変更した見出し、`PreviewTarget` と `PreviewLink` でシート間の遷移、`AssetPage` で目的行が見えることを確認する。画像選択は取り込み処理に公開用ファイルを直接指定する。OS のファイルダイアログ、デスクトップ、個人の下書きは撮影しない。
