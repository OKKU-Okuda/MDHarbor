# MDHarbor 文档

[English](../en/Index.md) · [日本語](../ja/Index.md) · **简体中文** · [한국어](../ko/Index.md) · [Français](../fr/Index.md) · [Deutsch](../de/Index.md) · [Español](../es/Index.md) · [Português (Brasil)](../pt-BR/Index.md) · [更新记录](../../CHANGELOG.md)

在 Unreal 资源和 Markdown 规格文档之间切换。一份文档可包含多个工作表，每张表都是能在外部编辑器中打开的文本文件。

## 创建第一份文档

1. 将插件放到 Unreal Engine 5.9 C++ 项目的 `Plugins/MDHarbor/` 中。启用插件并构建 **Development Editor**，通过“窗口”菜单打开 MDHarbor，或在控制台运行 `MDHarbor.Open`。
2. 使用左上角的 **+** 创建文档。进入编辑模式，在空行输入 `/table` 并确认。点击 `B2` 输入文字，再点击 **选择单元格**。从地址旁的 **行**、**列** 或 **单元格** 菜单选择操作。`Ctrl+S` 保存并返回阅读视图，`Ctrl+P` 查找工作表，`F5` 重新加载。
3. 单击齿轮图标打开偏好设置，可在其中启用 Mermaid 并安装经过验证的渲染文件。没有渲染器也能编辑和导出源代码。

## 按任务查找

- [整理工作表、嵌套列表、合并单元格和拖动填充柄](Guide.md)
- [查看支持的 Markdown、HTML、媒体、对齐方式和引用链接](Markdown.md)
- [管理 JSON 与 Markdown、配置忽略规则并安全更新工作表](SourceControl.md)
- [为 Codex 和 Claude Code 安装项目技能](Skills.md)
- [使用 Unreal MCP 导入文件、检查引用和重放操作](UnrealMcp.md)
- [开发带命令、预览与设置的编辑器扩展](Extending.md)
- [编辑翻译并重新生成本地化资源](Localization.md)
- [运行编辑器自动化测试与离线检查](Testing.md)
- [查看运行时文件和第三方声明](ThirdParty.md)

[MDHarbor](../../README.md) · [原创内容的许可条款 (MIT)](../../LICENSE)
