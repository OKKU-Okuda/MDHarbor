# 資料の保守 ｜ 仕様と実装を同じ変更で追う

[ゲーム仕様書](mdharbor-spec:Skyloom) · [実装マップ](mdharbor-sheet:SkyloomEngineering/overview-ja) · [編集演習](mdharbor-sheet:Workshop/workshop-ja)

## 例題　パルスの半径を変える

1. `Ctrl+P` で「点灯」を検索し、[点灯と出口](mdharbor-sheet:Skyloom/signals-ja) を開く。`Ctrl+Shift+P` でクイックプレビューを出し、`F5` で保存版に切り替える。判定の順番にある [400 cm 以内](ueasset:/Game/Skyloom/Data/DA_RelayTuning.DA_RelayTuning#property/PulseRadius) を押して **参照元を検索** を選ぶ。[調整表](mdharbor-sheet:Skyloom/tuning-ja) と [判定の説明](mdharbor-sheet:SkyloomEngineering/activation-ja) に同じ値が出るか調べる。
2. プレビューで参照元を開いたら `Alt+←` で元のシートに戻る。メイン画面で同じシートを `Ctrl+Shift+E` で編集し、メモを1行加える。プレビューに現れる **メインの内容を表示** で下書き、`F5` で保存版を確認する。練習用のメモはメイン画面で `Ctrl+Z` で戻す。
3. 本文の外の **JA / EN** で切り替える。同じ場所にある `Signals.ja.md` と `Signals.en.md` が一組。エディタの言語で開く初期表示と、シートを指定して開くリンクを両方試す。翻訳を各言語で入力して個別に保存する。
4. Git または Perforce に接続していれば、シートを開くと既定で更新の有無を確認する。**関連情報 → リビジョン → 更新を確認** で再確認できる。Git は前回フェッチした追跡先と比較する。リモートの新着も含めるには Git クライアントで先にフェッチする。未追跡ファイルや追跡先がないブランチでは判定できない。競合時は下書きを保ち、先に差分を確認する。

## 参照の点検

[C++ のパルス](ueasset:/Script/MDHarborSample.RelayRunner#function/Pulse)

[配達ロボのパルス](ueasset:/Game/Skyloom/Blueprints/BP_Courier.BP_Courier#function/Pulse) <!-- mdharbor:card -->

同じ操作でも所有元が異なる。原文表示は `Ctrl+E`。表示名を変えても `ueasset:` のオブジェクトパスとメンバー名はそのまま保つ。関数名を変更したらピンへの深いリンクも検索する。

### Unreal MCP で参照を一括確認する

サンプルの初回ビルドを終えたら、プロジェクト直下で PowerShell を開く。このエディタで Unreal MCP がすでに起動していれば、次の起動コマンドは省く。通常起動で待受がない場合は作業を保存し、このプロジェクトのエディタを終了してから実行する。

~~~powershell
.\.agents\skills\mdharbordev-workflow\scripts\Start-Skyloom.ps1 -Mode Editor -SkipBuild -Mcp -Culture ja
~~~

起動完了後に次の検査を実行する。`-Open ja` を外すと現在のシートを切り替えずに検査できる。

~~~powershell
$tools = './.agents/skills/mdharbordev-workflow/scripts'
& "$tools/Test-SkyloomLinks.ps1" -Open ja
~~~

検査スクリプトはローカルポート `18590` の待受 PID と起動中のプロジェクトの絶対パスを照合し、`list_toolsets` と `DescribeLibrary` で `MDHarborSample` の `project` セッションを確認する。`ValidateLinks` の失敗時は `ListReferences` と `ResolveReference` で所有元を調べ、`ListMembers` でメンバーや引数を照合する。

## 共有単位

- 共同編集には `spec.json`、`Sheets`、参照する `Attachments` をまとめる。下書きとキャッシュは作業端末に残す。
- 閲覧用には **保存済みの版を書き出す** を使う。書き出し先の Markdown と添付を一緒に渡す。別の場所で開き、画像とリンクを確認する。
- `Ctrl+,` で設定、`F1` でショートカットを確認。作業目的に合う AI スキルだけを選ぶ。

[MDHarbor](<https://github.com/OKKU-Okuda/MDHarbor> "プラグインとサンプルの配布元") <!-- mdharbor:card -->
