# 回帰試験 ｜ どこまで通ればよいか

[試遊設計](mdharbor-sheet:Skyloom/playtest-ja) · [不具合の切り分け](mdharbor-sheet:Workshop/trace-ja) · [資料の保守](mdharbor-sheet:SkyloomEngineering/library-ja)

## ローカルで走らせる

UE 5.9 と C++ のビルド環境を用意し、リポジトリのルートで PowerShell を開く。同じチェックアウトのエディタが起動中なら、編集内容を保存して通常終了してから実行する。最初に英語でサンプルとプラグインを、次に日本語でサンプルを検査する。どちらも続いて実コースを撮る。2回の間に C++ を修正したら `-SkipBuild` を外す。

~~~powershell
$test = './.agents/skills/mdharbordev-workflow/scripts/Test-Skyloom.ps1'
& $test -IncludePlugin -Capture
& $test -SkipBuild -Culture ja -Capture
~~~

Automation の接頭辞は `MDHarborSample.`。ゲームのテストは `MDHarborSampleTests`、アセットと画面は `MDHarborSampleEditor` にある。

| 分類 | 事例 | 守るもの |
| --- | --- | --- |
| Gameplay | Movement、InputMappings | 入力、ダッシュ、ジャンプ |
| Gameplay | SignalRoute、Survival、Result | 門、復帰、ランクと自己ベスト |
| Gameplay | VisualStates、PresetAndPatrol | タグ、変更した設定値、巡回と停止の延長 |
| Gameplay | GuardSight、GuardCharge、Counter | 遮蔽と予測、突進時の接触、帰還、反撃 |
| UI | DesignerTree、RunState、Captions | 実アセット、案内の優先、翻訳 |
| Content | SceneBlueprints、WalkableSurface、BilingualLibrary | BP、足場、対訳と添付 |

`Gameplay.SignalRoute` と `Gameplay.Result` は2基の花を置いた小さなテストワールドを使う。実コースの3基は後段の通し試験で確認する。`Gameplay.Result` は初回のSと、目標時間を1秒に変えた次のCを検査する。A・Bや同タイムの再挑戦は、別途リザルト仕様と照合する。

## 操作の通し試験

[実レベル](ueasset:/Game/Skyloom/Maps/L_SkyloomRelay.L_SkyloomRelay) に `-game -Unattended -SkyloomProof` で入り、サンプルの入力を送る。ウィンドウ外のキー操作は発生しない。`-SkyloomCapture` では `Saved/SkyloomProof` の実行ごとのフォルダーに7枚の PNG が残る。

完走してやり直した後、試験は停止状態から D と右 Shift を同じフレームに送る。0.18秒経過時に右へ260 cm以上、前後のずれが25 cm以内、ダッシュゲージを消費済みなら合格。撮影時は再び R で初期位置に戻ってから全景を撮る。

- [ ] Approach と Grove でキャラクター、床、誘導の重なりを見る。
- [ ] Broadcast で最初の花と見張りを比較。カウンターの案内とダッシュ回復が揃う。
- [ ] Gate と Finish で3基、門、ランク、目標時間を確認。最後に `Skyloom: PASS.` を確認する。
- [ ] Islands と Courier は HUD を外した全景と造形の比較用。再生音や人間の操作感は別途 [試遊](mdharbor-sheet:Skyloom/playtest-ja) する。

:::note warn
この UE 環境で日本語起動時の試験開始前にのみ、Core の条件失敗を計17回観測した。内訳は `FUnifiedErrorTest_CreateErrorMessage` が7回、`FUnifiedErrorTest_CreateErrorMessageWithContext` が4回、`FStructuredLogFormatTest` が6回。0件なら正常。発生した場合は名前・時点・内訳まで照合し、他の失敗は個別に調べる。
:::

<details>
<summary>Verse の利用可否を調べる</summary>

`Content.SceneBlueprints` が出す `Skyloom: Verse compiler` の行で、コンパイラ、ネイティブ VM、エンジン環境登録を個別に確認する。コンパイラだけが有効でも、このプロジェクトのゲームロジックを読み込める根拠にはならない。現在のプレイ経路は C++ と Blueprint。

</details>

### 動画用のフレーム

次の例はサンプルの Editor ビルド完了後に、上の試験スクリプトと同じ場所で実行する。`-SkyloomClip` は UE に直接渡す。固定60 Hz、経過3.75秒から1フレームおきに90枚を撮る。`Frame000.png` から `Frame089.png` を30 fpsで並べると、[西の橋の映像](mdharbor-sheet:Skyloom/encounters-ja) になる。保存先は毎回別のフォルダー。連番そのものは公開しない。

~~~powershell
$start = './.agents/skills/mdharbordev-workflow/scripts/Start-Skyloom.ps1'
$plan = & $start -Mode Build -SkipBuild
$flags = @(
    '-game', '-Unattended', '-RenderOffscreen', '-NoSound', '-NoLiveCoding',
    '-windowed', '-ResX=1280', '-ResY=720', '-culture=ja',
    '-SkyloomProof', '-SkyloomClip', '-benchmark', '-fps=60', '-benchmarkseconds=68',
    '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False'
)
$argsForGame = @('"' + $plan.Project + '"') + $flags
$proof = Start-Process -FilePath $plan.Editor -ArgumentList $argsForGame -WindowStyle Hidden -Wait -PassThru
if ($proof.ExitCode -ne 0) { throw "Route proof failed ($($proof.ExitCode))" }
~~~

英語版では `-culture=en` に替える。実行後は UE のログで `Skyloom: PASS.` と今回の出力先を確認し、連番90枚を数える。MP4への変換は別工程。
