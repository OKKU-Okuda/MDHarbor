# 第三者のコンポーネント

[基準となる英語版](../../THIRD_PARTY_NOTICES.md) · [導入と操作](Guide.md)

OKKU-Okuda が作成した MDHarbor のソース、文書、翻訳、スキル定義、ツールには [MIT](../../LICENSE) ライセンスを適用します。外部コンポーネントにはそれぞれのライセンスが適用されます。

## Unreal Editor とツール

配布するソースは Unreal Editor 5.9 向けです。プラグインのソースとコンパイル済みの翻訳リソースを含みます。Unreal Engine、SDK、エディタの構成要素は別途入手します。エンジン本体、エンジンが生成したコード、エディタのバイナリや SDK は同梱しません。[MDHarbor.uplugin](../../MDHarbor.uplugin) にエディタ用の 5 モジュールを記載しています。依存先はそれぞれのビルドルールで確認できます。

[MDHarbor](../../Source/MDHarbor/MDHarbor.Build.cs) · [MDHarborMcp](../../Source/MDHarborMcp/MDHarborMcp.Build.cs) · [MDHarborTests](../../Source/MDHarborTests/MDHarborTests.Build.cs) · [MDHarborMermaid](../../Source/Mermaid/MDHarborMermaid/MDHarborMermaid.Build.cs) · [MDHarborMermaidTests](../../Source/Mermaid/MDHarborMermaidTests/MDHarborMermaidTests.Build.cs)

エディタは Slate や SourceControl などを使い、MCP 連携は ToolsetRegistry を使用します。CEF を有効にしたデスクトップ向けビルドでは Mermaid の描画モジュールだけが WebBrowser にリンクします。描画処理とそのテストは `Source/Mermaid/` 配下の別々のモジュールです。PowerShell、Git、各種バージョン管理クライアント、AI クライアントは同梱しません。

## 任意で導入する Mermaid

プラグインの [MDHarborMermaidPage.cpp](../../Source/Mermaid/MDHarborMermaid/Private/Preview/MDHarborMermaidPage.cpp) には、ローカルの Web ビューに図の原文を渡して SVG を表示する JavaScript が含まれます。**Mermaid の実行用ライブラリとバンドルされた依存先は、このソース配布から除外しています。** 照合した npm パッケージでは Mermaid 11.14.0 のライセンスは MIT、配布元のプロジェクトは `github.com/mermaid-js/mermaid` と記載されています。

[Install-Mermaid.bat](../../Install-Mermaid.bat) は [Install-Mermaid.ps1](../../Tools/Mermaid/Install-Mermaid.ps1) を使い、導入済みファイルに続いて必要に応じてローカル npm キャッシュを確認します。元の `mermaid-11.14.0.tgz` を直接指定することもできます。キャッシュにない場合、確認画面で許可するか `-AllowDownload` を明示した場合だけ `https://registry.npmjs.org/mermaid/-/mermaid-11.14.0.tgz` から取得します。リダイレクトは拒否し、ローカルパッケージの不一致があれば停止します。npm やパッケージ内のスクリプトを実行せず、仕様書の本文も送りません。`-Check`、`-FromCache`、ローカルアーカイブ指定、バッチの `-NoPause` 単独での実行はオフラインです。

## 検証したパッケージ

導入処理は展開前にアーカイブのサイズ 15,866,602 バイトと次の npm 整合性値を照合します。`Resources/ThirdParty/mermaid/` へ導入するのは表の 2 ファイルのみです。それぞれのサイズと SHA-256 を確認します。有効化前に [MDHarborMermaidRuntime.cpp](../../Source/MDHarbor/Private/Extensions/Optional/MDHarborMermaidRuntime.cpp) でも独立して両方のサイズと BLAKE3 値を照合します。

```text
sha512-GSGloRsBs+JINmmhl0JDwjpuezCsHB4WGI4NASHxL3fHo3o/BRXTxhDLKnln8/Q0lRFRyDdEjmk1/d5Sn1Xz8g==
```

| アーカイブ内の項目 | 導入後の名前 | バイト数 | SHA-256 |
| --- | --- | ---: | --- |
| `package/LICENSE` | `LICENSE` | 1089 | `ec9fb67dcb25eccc416ed56e1aab819222c805a2a4bfe4cb19e7556bf2ffde80` |
| `package/dist/mermaid.min.js` | `mermaid.min.js` | 3164970 | `217b66ef4279c33c141b4afe22effad10a91c02558dc70917be2c0981e78ed87` |

原本のライセンスと `Bundled license information` コメントを含む埋め込みの告知文を保持します。パッケージ内のソースマップには `.pnpm` 配下で 69 組のパッケージ名とバージョンがあり、別に `path-browserify` への参照があります。DOMPurify、js-yaml、Lodash、Cytoscape などのコードを含みます。この一覧は一部で、適用されるライセンス条件全体を網羅していません。ハッシュの一致は対象のバイト列を確認するもので、現在の安全性を保証するものではありません。

ローカル導入した 2 ファイルは Git の追跡、Git のアーカイブ、プラグインのパッケージから除外します。ソース配布に含めないでください。[Test-SourceArchive.ps1](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Distribution/Test-SourceArchive.ps1) でソース ZIP を検査できます。JavaScript バンドルそのものを再配布するための依存関係、条件、権利表示、ライセンス全文、必要なソースの確認は完了していません。
