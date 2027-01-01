---
name: mdharbordev-profiling
description: MDHarbor の読み込み、編集、検索、プレビューの遅延や CPU 負荷を調査し、UE 5.9 の Unreal Insights で修正前後を比較する。重い操作が報告されたとき、または同じ試験で遅延が繰り返されるときに使う。日常の検証には計測を付けない。
---

# MDHarbor の CPU 計測

まず [開発手順](../mdharbordev-workflow/SKILL.md) で、遅い箇所がビルド、UE 起動、試験中、終了のどこかを分ける。ビルドや起動が主因なら、選択範囲と重複起動に加え、同じエンジンで別のビルドを実行していないか確認する。起動時にツール待ちがある試行は、他のビルドが完了した後に測り直す。編集中のエディタに接続して記録を開始したり、他のトレースを停止したりしない。

## MCP の待ち時間を切り分ける

[一括検証と参照検証](../../../Docs/Verification-ja.md) は同じ PID で別々に測る。`totalMs`、`connectMs`、工程の `elapsedMs` を分け、`result.successfulBatchesMs` と `result.inspectionMs` で UE 内の同期編集処理を照合する。`pacingRequests` は速度調整用。取り込みスクリプトの通信は直接の検査件数に含まれない。

バックグラウンドでのみ遅い場合は、同じ対象と言語で `-StandardPacing` を付けた場合と既定の時間を比較する。両方式とも待受 PID を毎回取得する。接続照合、セッション間の待ち、UE の明示的な処理待ちを区別し、検査項目、操作、拒否、セッション解放、参照の件数が一致することを先に確認する。日常の回帰試験で比較を繰り返す必要はない。

## 操作を一つ選ぶ

ルートで [計測スクリプト](scripts/Measure-MDHarborCpu.ps1) を実行する。既定は 1,024 節のシートを読み込み、本文、ブロックと原文位置を検証する。検索は `MDHarbor.Slate.SpecSearch`、表は `MDHarbor.Slate.TableControls`、プレビューは `MDHarbor.Slate.IndependentPreviews` を選べる。

```powershell
$measure = './.agents/skills/mdharbordev-profiling/scripts/Measure-MDHarborCpu.ps1'
& $measure -PlanOnly
$run = & $measure -Tests MDHarbor.Storage.Loading.LargeSheet -Repeat 3
$run.runs[0].timers | Select-Object -First 10
$run.summary | Select-Object name,samples,medianInclusiveMs,medianExclusiveMs,medianMaxMs
```

- 計画だけなら UE を起動しない。実行は新しい非表示の検証プロセスに限定し、同じチェックアウトが開いている場合は保存状態を確認する。ビルド済みでコードが同じときだけ `-SkipBuild`。試験を追加する場合は短い入力でも失敗条件を明示する。
- 計測は CPU チャンネルを有効にして、ローカルの Unreal Insights で集計する。既定では一時ファイルを解放する。詳細なタイムラインを調べるときだけ `-KeepArtifacts` で `.local` に残す。トレースやログにはローカルのパス等が含まれるため公開しない。
- `exclusiveMs` は子の計測区間を除いた合計、`inclusiveMs` は子を含んだ合計。呼び出し回数と最長時間も見る。入れ子を合算しない。ディスクや外部処理の待ち時間も含むので、CPU 使用率と区別する。計測対象はそのプロセス内の `MDHarbor::` で始まるスコープで、起動中にも呼ばれ得る。 `summary` は全試行に現れた同じ名前の区間を比べる。`medianMaxMs` は各回の最長時間の中央値。
- 対象を絞り、同じビルド構成・言語・試験・入力を使って `-Repeat 3` 等で差の再現性を調べる。遅い区間の処理回数やデータ量を確認してから修正する。計測なしでも機能を確認し、差がばらつきに埋もれる場合は改善と断定しない。
- CPU 解析の完了と試験の成否を両方確認する。UE 5.9 で CPU のみの記録を開いたとき、別の集計である `[MemAlloc] Invalid Tag` が出ることがある。スクリプトは該当件数を警告し、CPU 解析が完了した場合だけ結果を出す。メモリ統計には使わない。未完了、未知のエラー、必要な区間がない計測はやり直す。

## 計測点を追加する

`ProfilingDebugging/CpuProfilerTrace.h` と `TRACE_CPUPROFILER_EVENT_SCOPE(MDHarbor::ReadSheet);` のような固定名を使う。実際に重い処理を囲み、ループの各文字や待機中の Tick に付けない。タイトル、本文、パス、セッション ID を名前に含めない。非同期の処理は呼び出し元とワーカーの区間を分ける。
