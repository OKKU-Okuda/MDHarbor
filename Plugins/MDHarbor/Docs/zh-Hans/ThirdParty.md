# 第三方组件

[英文原始声明](../../THIRD_PARTY_NOTICES.md) · [安装与使用](Guide.md)

OKKU-Okuda 创作的 MDHarbor 源码、文档、翻译、技能定义和工具采用 [MIT](../../LICENSE) 许可。外部组件各自适用其原有许可。

## Unreal Editor 和工具

此源码包面向 Unreal Editor 5.9，包含插件源码和已编译的插件翻译。需单独获取虚幻引擎、SDK 和编辑器组件。包内没有引擎安装文件、引擎生成的代码、编辑器二进制文件或 SDK。[MDHarbor.uplugin](../../MDHarbor.uplugin) 声明了五个编辑器模块，其构建规则列出了依赖项。

[MDHarbor](../../Source/MDHarbor/MDHarbor.Build.cs) · [MDHarborMcp](../../Source/MDHarborMcp/MDHarborMcp.Build.cs) · [MDHarborTests](../../Source/MDHarborTests/MDHarborTests.Build.cs) · [MDHarborMermaid](../../Source/Mermaid/MDHarborMermaid/MDHarborMermaid.Build.cs) · [MDHarborMermaidTests](../../Source/Mermaid/MDHarborMermaidTests/MDHarborMermaidTests.Build.cs)

编辑器使用 Slate、SourceControl 等虚幻模块。MCP 集成使用 ToolsetRegistry。在启用 CEF 的桌面构建中，仅 Mermaid 渲染模块链接 WebBrowser。它与测试模块分别位于 `Source/Mermaid/` 下。PowerShell、Git、版本控制客户端和 AI 客户端均需单独提供。

## 可选的 Mermaid 运行库

插件的 [MDHarborMermaidPage.cpp](../../Source/Mermaid/MDHarborMermaid/Private/Preview/MDHarborMermaidPage.cpp) 包含将图表文本传给本地网页视图并显示 SVG 的 JavaScript。**本源码包不含 Mermaid 运行库及其捆绑的依赖项。** 已验证的 npm 包注明 Mermaid 11.14.0 采用 MIT 许可，上游项目为 `github.com/mermaid-js/mermaid`。

[Install-Mermaid.bat](../../Install-Mermaid.bat) 通过 [Install-Mermaid.ps1](../../Tools/Mermaid/Install-Mermaid.ps1) 先校验已安装的文件，再按需检查本地 npm 缓存。也可指定原始 `mermaid-11.14.0.tgz` 文件。如果缓存缺失，只有在用户确认下载或明确指定 `-AllowDownload` 后才会从 `https://registry.npmjs.org/mermaid/-/mermaid-11.14.0.tgz` 获取。安装程序拒绝重定向，发现本地包不匹配时会停止。它不运行 npm 或包内脚本，也不发送文档正文。使用 `-Check`、`-FromCache`、指定本地压缩包或批处理单独使用 `-NoPause` 均不会联网。

## 已验证的包内容

解压前，安装程序检查归档大小为 15,866,602 字节并核对以下 npm 完整性值。仅将表中两个文件安装到 `Resources/ThirdParty/mermaid/`，逐一验证长度和 SHA-256。激活前，[MDHarborMermaidRuntime.cpp](../../Source/MDHarbor/Private/Extensions/Optional/MDHarborMermaidRuntime.cpp) 独立核对这两个文件的长度和 BLAKE3 摘要。

```text
sha512-GSGloRsBs+JINmmhl0JDwjpuezCsHB4WGI4NASHxL3fHo3o/BRXTxhDLKnln8/Q0lRFRyDdEjmk1/d5Sn1Xz8g==
```

| 压缩包条目 | 安装后文件名 | 字节数 | SHA-256 |
| --- | --- | ---: | --- |
| `package/LICENSE` | `LICENSE` | 1089 | `ec9fb67dcb25eccc416ed56e1aab819222c805a2a4bfe4cb19e7556bf2ffde80` |
| `package/dist/mermaid.min.js` | `mermaid.min.js` | 3164970 | `217b66ef4279c33c141b4afe22effad10a91c02558dc70917be2c0981e78ed87` |

安装保留原始许可证和所有内嵌声明，包括 `Bundled license information` 注释。源码映射在 `.pnpm` 下引用了 69 组不同的包名和版本，另有一个 `path-browserify` 路径。捆绑文件包含 DOMPurify、js-yaml、Lodash、Cytoscape 等项目的代码。此列表只列出部分组件，无法覆盖全部许可条件。摘要匹配只确认字节内容，无法保证当前安全性。

本地安装的两个文件已从 Git 跟踪、Git 归档和插件打包中排除。请勿将它们加入源码分发包。使用 [Test-SourceArchive.ps1](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Distribution/Test-SourceArchive.ps1) 可检查源码 ZIP。针对重新分发 JavaScript 捆绑包所需的依赖条款、署名、许可全文及必要源码，尚未完成全面核查。
