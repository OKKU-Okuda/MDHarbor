# 版本控制与外部修改

[MDHarbor](../../README.md) · [操作指南](Guide.md) · [Markdown 格式](Markdown.md) · [测试](Testing.md)

## 哪些文件需要共享

新文档库存放在项目根目录的 `MDHarborDocs/` 下。如果只有以前的文件夹，MDHarbor 会继续使用它。两个文件夹都存在时，优先使用 `MDHarborDocs/`。请在项目根目录运行以下命令，并根据实际使用的文件夹调整路径。

将 `spec.json`、`Sheets/*.md` 和引用的 `Attachments/` 一起提交。共享文件夹顺序时，请包含 `.mdharbor_folder.json`。共享模板存放在 `.mdharbor_templates/`。请与团队核对忽略规则。

将 `.mdharbor_drafts/`、`.mdharbor_cache/`、`.tmp/`、文档库根目录的 `*.lock` 以及临时文件 `.mdharbor-*.writing` 和 `.mdharbor-*.backup` 留在本地。忽略规则对已经纳入版本控制的文件无效。

## 查看 JSON 差异

保存时采用 UTF-8 编码和 LF 换行，每层缩进两个空格。每个字段和数组元素单独占一行。空数组和空对象保持紧凑。旧版单行 JSON 仍可正常读取，打开文件不会触发格式转换。

如需批量整理已有文件，请先结束编辑，签出需要修改的只读文件，再从项目根目录用 Windows PowerShell 5.1 或 PowerShell 7运行[格式化脚本](../../.agents/skills/mdharbor-references/scripts/Format-MDHarborJson.ps1)。第一次运行时请检查文件列表。确定后再运行带 `-Apply` 的命令。建议单独审查格式变化和内容变化。

```powershell
$format = './Plugins/MDHarbor/.agents/skills/mdharbor-references/scripts/Format-MDHarborJson.ps1'
& $format -Root ./MDHarborDocs
& $format -Root ./MDHarborDocs -Apply
```

脚本先检查全部已保存的文档元数据、文件夹元数据和模板，替换每个文件前再检查是否有并发修改。键的顺序、转义符、数字写法、自定义字段及 UTF-8 BOM 均会保留。如果中途失败，请先检查已完成的修改。脚本不会改动 Markdown、附件、草稿或缓存。

## Git 与 Perforce

初始化文档库时，编辑器会在 `MDHarborDocs/.gitignore` 和本地 Perforce 忽略文件中补齐缺少的规则，保留原有注释、规则及旧文件。修改客户端配置后，请重新打开项目。

- 编辑器从 `MDHarborDocs/` 向上查找 `P4CONFIG` 指定的配置文件。包含 `P4IGNORE` 的最近一份配置优先。编辑器也会读取进程环境变量、Windows 上的 Perforce 设置和 `P4ENVIRO`。
- 若多个候选名称以分号分隔，优先采用附近正在使用的安全文件名。未配置时会沿用上级目录的 `.p4ignore` 或 `p4ignore.txt`。新工作区默认使用 `.p4ignore`。 可以使用 `.p4ignore.local` 或 `team.ignore` 等本地文件名。
- 编辑器不会自动写入绝对路径、上级路径、子目录或不安全的文件类型。若仅指定了外部文件或文件为只读，请在相应客户端配置中手动添加规则。插件不会改写上级目录的文件。

运行适用于当前客户端的命令，检查实际匹配的规则。Perforce 忽略文件中的目录规则可写作 `/.mdharbor_drafts/`。

```powershell
git check-ignore -v -- MDHarborDocs/.mdharbor_drafts/Sample/Sheet.json
p4 -d (Resolve-Path -LiteralPath ./MDHarborDocs).Path ignores -i -v .mdharbor_drafts/Sample/Sheet.json
```

## Subversion 与 Mercurial

初始化 `MDHarborDocs/` 时，编辑器会在后台检查最近的工作副本，无需运行设置脚本。如果该目录属于多个版本控制系统，请手动检查规则。设置忽略规则时不会连接服务器，也不会提交更改。

- Mercurial 会将仅适用于此文档库的规则追加到仓库根目录的 `.hgignore` 中，并保留原有规则和语法设置。
- 对于已纳入 Subversion 管理的目录，编辑器使用受支持的本地 `svn` 客户端向 `svn:ignore` 属性补充条目。规则仅适用于直属子项，请另行检查子目录中的临时文件。Windows 支持 Program Files 下的标准安装，例如含命令行工具的 TortoiseSVN。Linux 使用 `/usr/bin/svn`。找不到兼容的客户端时，请在 SVN 客户端中设置该属性。修复权限后，可选择**重新加载列表**重试。

## 安全地重新加载工作表

- 点击齿轮打开**偏好设置**，切换**自动重新加载外部更改**。阅读没有本地修改的工作表时，编辑器会等磁盘写入暂时停止后刷新视图。草稿和正在编辑的内容会保留。
- 在主窗口打开 **… → 文件更新**。阅读时选择 **从磁盘重新加载** 或按 `F5` 读取本地文件。编辑时选择 **与磁盘文件比较** 或按 `F5`，若文件有更改则打开比较视图，否则会提示没有外部更改。当前输入会保留。
- 在[快速预览](Guide.md)中按 `F5`，只有该窗口会切换到已保存的版本。要查看同一工作表中未保存的修改，请点击 **显示主窗口内容**。
- 自动刷新只索引已登记的内容。要导入尚未登记的 Markdown，请使用文档树下方的刷新按钮。列表为空时，按钮显示为 **重新加载列表**。

## 检查工作表的版本更新

连接版本控制后，MDHarbor 会在打开工作表时检查更新。短时间内多次切换标签时，只检查最后选中的工作表。**偏好设置 → 常规与扩展 → 打开工作表时检查更新** 默认开启。检查时不会同步文件。

标签上的向下箭头表示有更新，警告表示存在冲突。可在 **相关内容 → 版本控制** 查看状态，或选择 **检查更新** 再次检查。

- Perforce 仅检查客户端 `View` 范围内已同步到工作区的文件。路径中含有 `*`、`#`、`@`、`%` 或 `...` 时，请在 Perforce 客户端中检查并同步。
- 使用 Perforce 或 Subversion 时，只有手动选择 **获取最新版工作表** 才会下载当前工作表的 Markdown 文件。文件必须已纳入版本控制且存在新版本。正在编辑、存在本地修改、草稿或冲突时，无法更新。**结束编辑** 会保留草稿。请先保存需要保留的内容并处理本地修改。
- 连接 Git 后，**检查更新** 会比较当前分支最新提交和上次获取的上游分支中的 Markdown 文件。如果二者不同，MDHarbor 会从共同祖先开始检查上游的修改。仅在本地提交的更改不会触发更新标记。比较在本地完成。要包含远程的最新更改，请先在 Git 客户端中执行 fetch。
- 比较使用 Windows 标准安装位置的 Git 或 Linux 上的 `/usr/bin/git`。如果文件未被跟踪、分支未设置上游、使用了部分克隆或找不到 Git 客户端，状态将保持未核实。标签显示最近一次检查的结果。获取新提交或切换分支后，请重新检查。
- 使用 Git 或一次修改涉及多张工作表、元数据或图片时，请在版本控制客户端更新整组文件，然后等待自动刷新或按 `F5`。

[离线测试](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/SourceControl/Test-SourceControl.ps1)验证 JSON 格式化，[编辑器测试](Testing.md)验证忽略规则。
