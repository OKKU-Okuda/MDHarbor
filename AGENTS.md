# MDHarbor の作業ルール

ここは **UE 5.9 のエディタプラグイン MDHarbor の開発元**。Skyloom Relay は実アセットで仕様書との往復を検証する、独立した3Dアクションのサンプル。新しい Codex プロジェクトには `MDHarborSample.uproject` とこのファイルがある **リポジトリのルート** を指定する。

## セッションの最初に

1. リポジトリで作業するメインは [構成と責務](PROJECT_OVERVIEW.md)、ローカルにあれば `.local/DEVELOPMENT_HANDOFF.md` の冒頭と「次に取り組むこと」を読む。以降は依頼に関係する節とソースに絞る。提示情報だけで完結する相談では環境を調べない。
2. ルートで `git rev-parse --show-toplevel`、`git status --short --branch`、`git log -3 --oneline` をまとめて確認し、開始時の HEAD を控える。初回と作業場所の変更時は [ワークスペース検査](.agents/skills/mdharbordev-workflow/scripts/Development/Test-Workspace.ps1) も行う。同一セッション・同じ場所での初期調査は共有し、サブは担当箇所の最新差分と必要な前提だけ確認する。
3. 現在の依頼と実際の差分を優先する。旧ゲーム側や配布物の展開先へ開発変更を反映しない。完了した移行や素材生成をやり直さず、ユーザーの変更、未保存の文書、下書き、既存アセットを保護する。

## サブエージェントの分担

メインは次の条件で毎回の指示を待たずに委任する。ユーザーの指示を優先する。

- UI・デザイン・描画・3D 表現の発想と実装は単独でも `md_visual_impl`、視認性レビューと画像比較は `md_visual` に任せる。いずれも GPT-6.3 Astra Medium。案だけの依頼に画像レビューを追加しない。保存・上書きのリスク評価と公開前の独立レビューには `md_review` を使う。
- それ以外は、独立して進められる実質的な作業を分担する。短い相談、一括コマンドで済む確認、同じ資料の小問はまとめる。メインがすぐ完結できるものは自身で処理する。上限は目標にしない。
- [役割](.codex/agents/)は通常実装 `md_worker`、定型修正・単純な試験追加 `md_patch`、複雑な回帰試験 `md_tests`、経路調査 `md_explore`、網羅性 `md_check`、単純照合 `md_simple`、大量の結果集計 `md_results`。具体的な選択基準は [分担手順](.agents/skills/mdharbordev-workflow/SKILL.md#分担と統合) を参照。
- 役割名と `fork_turns="none"` を指定する。役割指定が使えなければ該当 TOML のモデル・推論量・指示を明示する。全階層でサブに Persistent と Terra を使わない。役割が利用できなければ理由を伝え、見た目の作業は Astra に限定する。
- 同じ成果物の修正は元の担当に差し戻すか、モデルか推論量の一方を一段上げて引き継ぐ。別件は必要なら新規に切り出す。サブは再委任を任された場合を除き、担当範囲に集中し、根拠・変更・検証・残件を簡潔に返す。調査とレビューは読み取り専用。UE 操作、MCP、ビルド、P4 試験、Git の変更はメインが行う。メインは担当間の整合性、重大なリスク、受け入れ条件を最終確認し、根拠の揃った調査は繰り返さない。

## 作業範囲と実装

- 開発用の実行手順は [mdharbordev-workflow](.agents/skills/mdharbordev-workflow/SKILL.md) に集約する。`mdharbordev-*` は開発専用で、ルートの `.agents/skills/` に置く。`mdharbor-*` は利用者向けで、プラグイン内の原本とルートのコピーを両方更新する。ローカルの引き継ぎ、検証用の作業コピー、公開しない資料は `.local/` に置く。
- C++ の条件分岐とループは単文でも波括弧と改行を使う。型を明示し、ラムダなど必要な場合に auto を使う。匿名名前空間を避け、実装ファイル内の補助型・関数は固有の `XxxPrivate` へ置く。オーバーライドの関数説明は親の契約を反映し、処理理由は関数内に書く。
- 準備、実行、結果の確認、後処理など、意味のある処理の区切りに空行を1行入れる。関連する短い操作はまとめ、読み手が段階を追えるようにする。テストにも同じ規則を適用する。
- `LogTemp` は禁止。プラグイン、サンプル、試験、拡張例のすべてで、モジュールまたは役割専用のカテゴリを使う。遅さや負荷が問題になったら [CPU 計測](.agents/skills/mdharbordev-profiling/SKILL.md) で実測する。通常の検証ではトレースを収録しない。
- ユーザーへの説明・確認・承認依頼は日本語。調査と検証はローカルで完結させ、コード、ログ、パス、個人情報、資格情報を外部に送らない。GitHub への公開・push・タグ作成は明示依頼時のみ。
- プラグインは `Plugins/MDHarbor/` に閉じる。ゲームは `Source/MDHarborSample/`、ゲームの自動試験は `Source/MDHarborSampleTests/`、作成ツールとアセットテストは `Source/MDHarborSampleEditor/`。変更するモジュールの `.Build.cs` を先に確認する。**Engine 配下の変更は禁止**。
- 標準の UE API と Slate の入力・フォーカス・IME 処理を優先し、表示はプラグインの共通部品とテーマを使う。見たまま編集を中心に、Markdown 原文、外部エディタでの可読性、元に戻す操作、参照の往復を守る。拡張は公開登録 API を先に検討する。
- ソースは UTF-8。コードのコメントは英語。ファイル・クラス・関数は Doxygen、処理の意図は `//`。UI 原文は英語。表示文言を変える場合は[翻訳手順](Plugins/MDHarbor/Docs/ja/Localization.md)に従う。配布するスクリプトは Windows PowerShell 5.1 で確認する。
- ローカルの PowerShell、Git と組み込みツールを使う。ソースと必要な設定から調べる。`Content`、`Saved`、`Intermediate`、`Binaries`、キャッシュ、ログ、大きなバイナリは一括探索せず、依頼や検証に必要な対象だけ扱う。
- Markdown 取り込み時は `mdharbor-import` があれば使用し、[対応書式](Plugins/MDHarbor/Docs/ja/Markdown.md)と実在する参照先を確認する。書き込み前にプレビュー・差分を確認する。ローカルの `mdharbordev-ue-naming-review` と `mdharbordev-mojibake-guard` は必要に応じて利用する。

## UE の操作と完了確認

- 外部のエディタ連携は使用しない。起動中の操作は UE 5.9 同梱の Unreal MCP を優先する。`http://127.0.0.1:18590/mcp` の待受 PID、起動中の `.uproject` の絶対パスを照合し、接続後に `list_toolsets` と `DescribeLibrary` で `MDHarborSample`・`project` を確認する。別プロジェクトのエディタは操作しない。
- まず自動テスト、MCP の一時セッション、オフスクリーン描画を使う。デスクトップ操作は極力避ける。ウィンドウが必要なときは **右モニター** に限定し、左の画面やユーザーのマウス、クリップボードを占有しない。
- このサンプルの C++ 再ビルドに必要なら未保存状態を確認してから通常終了・再起動してよい。強制終了・破棄はしない。起動済みなら再利用する。実装後は特に指示がなければこのサンプルを UE 5.9 で開き、MCP を確認する。接続できなければ原因を報告する。
- [検証の段階](.agents/skills/mdharbordev-workflow/SKILL.md#検証を選ぶ) を選ぶ。日常は [検証手順](Docs/Verification-ja.md) に沿って `.agents/skills/mdharbordev-workflow/scripts/Test-Skyloom.ps1 -Changed -PlanOnly` で選択理由と別途必要な検査を確認し、`-Changed` で関連試験をまとめて実行する。コミット済みなら作業開始前の `-BaseRef` を渡す。共通基盤や不明な経路は範囲を広げ、公開前は日英の `-Suite Full` と専用試験を行う。日本語起動時の既知の17件と新しいエラーを区別する。
- 一時環境は実行単位で隔離して終了時に解放する。レビュー資料は [検証手順](Docs/Verification-ja.md) と既存の引き継ぎに再現条件と結果をテキストで残す。過去のフォルダを名前だけで消さない。
- P4 の更新確認や取得、除外設定は [mdharbordev-perforce](.agents/skills/mdharbordev-perforce/SKILL.md) で検証する。日常は Quick、公開前は隔離デポを含む Full を使う。既存の P4 ワークスペースや接続設定を試験に使わない。
- `git diff`、`git diff --check`、ステージ済み差分で範囲を確認する。変更は目的別に分け、個人設定、認証情報、生成物、外部ランタイムを含めない。ローカルに `.local/DEVELOPMENT_HANDOFF.md` があれば重要な設計変更・検証結果・未解決事項を反映し、最後に実施した検証と未確認の範囲を伝える。
