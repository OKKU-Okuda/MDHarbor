# Codex 和 Claude Code 的项目技能

[MDHarbor](../../README.md) · [Markdown 格式](Markdown.md) · [Unreal MCP](UnrealMcp.md)

## 选择技能

| 技能 | 用途 |
| --- | --- |
| [`mdharbor-import`](../../.agents/skills/mdharbor-import/SKILL.md) | 准备 Markdown，在导入前预览新文档或工作表。 |
| [`mdharbor-export`](../../.agents/skills/mdharbor-export/SKILL.md) | 导出已发布的 Markdown 并检查要包含的附件。 |
| [`mdharbor-mcp`](../../.agents/skills/mdharbor-mcp/SKILL.md) | 连接 Unreal MCP，在隔离会话中试验编辑。 |
| [`mdharbor-references`](../../.agents/skills/mdharbor-references/SKILL.md) | 查找资产、C++ 成员和蓝图引脚，双向验证链接。 |

## 安装到当前项目

1. 在仅含一个 `.uproject` 文件的项目根目录下，将插件放到 `Plugins/MDHarbor/`。保留隐藏目录 `.agents` 和 `.claude`。
2. 在 MDHarbor 中点击齿轮，选择 **偏好设置 → AI 技能 → 检查状态**。此操作只读取项目文件，列出每个文件的预期变更。
3. 每张卡片对应一项技能。展开**文件**查看目标路径，然后选择 Codex、Claude Code 或两者。如果一方有本地修改，仍可单独更新另一方。之后在项目根目录开启新的助手会话。

安装仅复制项目文件。编辑前请用 UE 5.9 打开目标项目，启用 MDHarbor 和 Unreal MCP，并在提交正文前确认项目身份。MCP 导出返回 Markdown 和附件名称。需要包含媒体的文件夹时，请使用编辑器导出已保存版本。

## 编辑器启动时检查更新

默认启用启动检查。若希望手动检查，可在同一 AI 技能页面关闭此选项。偏好仅对当前用户和项目生效。只比较本机文件，不会自动下载或安装更新。

已安装的技能与受支持的旧版匹配且可更新时，UE 右下角会显示通知。点击**查看 AI 技能**重新检查。尚未安装的技能不触发通知。校验采用 UTF-8 的 SHA-256，将 CRLF 统一为 LF。若插件文件已更改、本地有自定义编辑、路径受阻或预览已过期，将停止所选更新。请先比较文件并手动合并必要的改动。

## 手动安装与比较

从插件将所需技能目录复制到项目根目录下的相同相对路径，保留 Codex 元数据、辅助脚本及子目录。个人技能目录不会更改。示例直接使用插件中的 PowerShell 脚本，请保留隐藏目录。

- [Codex](../../.agents/skills/mdharbor-import/agents/openai.yaml) · `.agents/skills/<skill>/`
- [Claude Code](../../.claude/skills/mdharbor-import/SKILL.md) · `.claude/skills/<skill>/`

在项目根目录比较文件。将下方路径替换为卡片显示的目标路径。Git 退出码 1 表示存在差异。

```powershell
$file = '.agents/skills/mdharbor-import/SKILL.md'
git diff --no-index -- $file "./Plugins/MDHarbor/$file"
```

## 在新会话中试用

> `$mdharbor-import` 预览 `Incoming/Building.md` 的导入计划，列出文档 ID 和附件。不要应用更改。

> `/mdharbor-export` 预览已发布文档的导出结果，列出需要的图片。保留草稿。
