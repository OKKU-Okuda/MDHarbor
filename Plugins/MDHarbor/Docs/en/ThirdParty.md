# Third-party components

[Canonical notice](../../THIRD_PARTY_NOTICES.md) · [Setup and usage](Guide.md)

The [MIT](../../LICENSE) license covers the original MDHarbor source, documentation, translations, skill definitions and tools by OKKU-Okuda. External components retain their own licenses.

## Unreal Editor and tools

This source package targets Unreal Editor 5.9. It includes plugin source and compiled plugin translations. Obtain Unreal Engine, its SDKs and editor components separately. The package contains no engine installation, generated engine code, editor binaries or SDK. [MDHarbor.uplugin](../../MDHarbor.uplugin) declares five editor modules. Their build rules specify the dependencies.

[MDHarbor](../../Source/MDHarbor/MDHarbor.Build.cs) · [MDHarborMcp](../../Source/MDHarborMcp/MDHarborMcp.Build.cs) · [MDHarborTests](../../Source/MDHarborTests/MDHarborTests.Build.cs) · [MDHarborMermaid](../../Source/Mermaid/MDHarborMermaid/MDHarborMermaid.Build.cs) · [MDHarborMermaidTests](../../Source/Mermaid/MDHarborMermaidTests/MDHarborMermaidTests.Build.cs)

The editor uses Slate, SourceControl and other Unreal modules. MCP integration uses ToolsetRegistry. Only the Mermaid renderer links WebBrowser on desktop targets built with CEF. Its tests are in a separate module. Both modules live in `Source/Mermaid/`. PowerShell, Git, version control clients and AI clients are separate tools.

## Optional Mermaid runtime

The plugin’s [MDHarborMermaidPage.cpp](../../Source/Mermaid/MDHarborMermaid/Private/Preview/MDHarborMermaidPage.cpp) contains JavaScript that sends diagram text to a local web view and displays SVG. **The Mermaid runtime and its bundled dependencies are excluded from this source release.** The verified npm package identifies Mermaid 11.14.0 as MIT-licensed and names `github.com/mermaid-js/mermaid` as its upstream project.

[Install-Mermaid.bat](../../Install-Mermaid.bat) uses [Install-Mermaid.ps1](../../Tools/Mermaid/Install-Mermaid.ps1) to verify installed files, then check the local npm cache when needed. A user can supply the original `mermaid-11.14.0.tgz`. If the cache entry is absent, only a confirmed download or explicit `-AllowDownload` permits a request to `https://registry.npmjs.org/mermaid/-/mermaid-11.14.0.tgz`. Redirects are rejected. A mismatched local package stops the installation. The installer never runs npm or package scripts, and sends no document text. `-Check`, `-FromCache`, a local archive and the batch file’s `-NoPause` alone stay offline.

## Verified package contents

The installer checks the 15,866,602-byte archive against the npm integrity value below before decompression. Only the two listed files are installed in `Resources/ThirdParty/mermaid/`. Both are checked by length and SHA-256. Before activation, [MDHarborMermaidRuntime.cpp](../../Source/MDHarbor/Private/Extensions/Optional/MDHarborMermaidRuntime.cpp) independently checks both lengths and BLAKE3 digests.

```text
sha512-GSGloRsBs+JINmmhl0JDwjpuezCsHB4WGI4NASHxL3fHo3o/BRXTxhDLKnln8/Q0lRFRyDdEjmk1/d5Sn1Xz8g==
```

| Archive entry | Installed name | Bytes | SHA-256 |
| --- | --- | ---: | --- |
| `package/LICENSE` | `LICENSE` | 1089 | `ec9fb67dcb25eccc416ed56e1aab819222c805a2a4bfe4cb19e7556bf2ffde80` |
| `package/dist/mermaid.min.js` | `mermaid.min.js` | 3164970 | `217b66ef4279c33c141b4afe22effad10a91c02558dc70917be2c0981e78ed87` |

The original license and embedded notices, including the `Bundled license information` comment, are preserved. The package’s source map references 69 distinct package and version pairs under `.pnpm` plus a `path-browserify` path. The bundle includes work from DOMPurify, js-yaml, Lodash and Cytoscape, among others. This partial list does not establish all license obligations. Matching digests identify the checked bytes and cannot establish current security status.

The plugin excludes the locally installed pair from Git, Git archives and the plugin package. Keep the pair outside source distributions. [Test-SourceArchive.ps1](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Distribution/Test-SourceArchive.ps1) checks the source ZIP. The dependency terms, attributions, license texts and possible source requirements for redistributing the JavaScript bundle have not been fully reviewed.
