# UE 5.9 と Unreal MCP

## 操作前に対象を確認する

保護チェックではローカルの PowerShell と Unreal MCP を優先し、Computer Use は極力使わない。ウィンドウを閉じた後も、対象のプロセスと待受が残っていないか再確認する。PID や MCP の応答だけでは未保存の変更の有無は分からない。保存状態が確認できない場合はエディタを閉じず、可能な範囲で隔離コピーでの試験に切り替える。

1. 起動中のサンプルを再利用する。外部のエディタ連携は使わず、UE 5.9 同梱の Unreal MCP を優先する。起動前の確認とビルド手順は [検証の詳細](verification.md#ue-起動と結果の読み方) に従う。
2. `http://127.0.0.1:18590/mcp` の待受 PID とプロセスのコマンドラインにある `.uproject` の絶対パスを、今の作業ツリーの `MDHarborSample.uproject` と照合する。不一致や所有者不明なら操作しない。
3. [Unreal MCP の接続手順](../../../../Plugins/MDHarbor/Docs/ja/UnrealMcp.md) に従い、接続後は `list_toolsets` と `DescribeLibrary` で `MDHarborSample`・`project` を確認する。再起動時は再照合する。待受、対象プロジェクト、ツール、ライブラリのどの段階で失敗したか報告する。

## 編集中の作業を守る

- 自動試験、MCP の一時セッション、オフスクリーン描画を優先する。ウィンドウが必要なら右モニターに限定し、左画面・マウス・クリップボードを占有しない。
- サンプルの C++ 再ビルドに必要なら、未保存の作業を確認したうえで通常終了・再起動できる。保存状態が不明な場合は終了させない。利用者の文書・下書きを勝手に保存、破棄しない。

## 一括検証

ルートで `$dev = './.agents/skills/mdharbordev-workflow/scripts'` とする。未起動なら右モニターで `& "$dev/Start-Skyloom.ps1" -Mode Editor -SkipBuild -Mcp`。参照確認は `& "$dev/Test-SkyloomLinks.ps1"`。編集の一括検証は下記のいずれかを選ぶ。接続時のプロジェクトと各工程の PID を照合し、一時セッションを順番に解放する。言語指定で変わるのは試験用の文言。詳細と日本語起動時の既知の診断は [検証手順](../../../../Docs/Verification-ja.md) を参照。

通常は一括検証の該当スイートを1回実行する。Full があれば各工程の単独実行を重ねない。背景での応答間隔を検証中だけ調整し、PID を工程ごとに再取得する。読み取り権限だけの参照検証や速度比較では `-StandardPacing` を指定できる。遅延を調べるときは[計測手順](../../mdharbordev-profiling/SKILL.md)を参照する。

```powershell
$dev = "./.agents/skills/mdharbordev-workflow/scripts"
& "$dev/Verification/Invoke-MDHarborLiveChecks.ps1" -Suite Quick -Language ja
& "$dev/Verification/Invoke-MDHarborLiveChecks.ps1" -Suite Full -Language Both
```
