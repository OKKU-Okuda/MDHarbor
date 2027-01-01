# 验证 MDHarbor

[操作指南](Guide.md) · [Unreal MCP](UnrealMcp.md) · [版本控制](SourceControl.md) · [语言列表](../../README.md)

> 开发脚本位于 MDHarbor 仓库根目录。请获取完整仓库，在 `Plugins/MDHarbor` 下运行脚本示例。 [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

## 运行编辑器自动化测试

构建 UE 5.9 项目的 **Development Editor** 目标。[MDHarborTests](../../Source/MDHarborTests/Private) 在 `PostEngineInit` 阶段注册。使用 Session Frontend 或在编辑器控制台中运行以下命令。

```text
Automation RunTests MDHarbor.
```

要在独立进程中无人值守运行，将插件安装到 `Plugins/MDHarbor/`，并将 `UE_ROOT` 设为包含 `Engine` 的 UE 安装目录。保存工作并关闭该项目的交互式编辑器。在同一个 PowerShell 会话中运行以下命令。

```powershell
$projects = @(Get-ChildItem -LiteralPath '../..' -Filter '*.uproject' -File)
if ($projects.Count -ne 1) { throw 'Expected one Unreal project in the project root.' }
$editor = Join-Path $env:UE_ROOT 'Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$common = @($projects[0].FullName, '-NoSplash', '-Unattended', '-NoSound', '-NoP4',
    '-NoLiveCoding', '-stdout', '-FullStdOutLogOutput', '-TestExit=Automation Test Queue Empty',
    '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False')
& $editor @common -NullRHI -culture=en '-ExecCmds=Automation RunTests MDHarbor.'
```

确认筛选结果不为空且全部成功。再用 `-culture=ja` 重复测试。UE 自带的启动检查会单独显示。如果日语环境下启动检查失败，先在临时项目中停用插件并比较结果，再判断原因。

| 筛选器 | 验证范围 |
| --- | --- |
| `MDHarbor.Storage.Loading.` | 原子替换、取消操作、草稿修订、一致性读取和位置规范化 |
| `MDHarbor.Storage.SourceControl.` | 用 C++ 验证 JSON 格式、版本缓存、忽略文件名以及 Subversion（SVN）和 Mercurial（Hg）的忽略规则 |
| `MDHarbor.Workspace.Loading.` | 键盘导航、最后一次选择、选择恢复、草稿比较与关闭 |
| `MDHarbor.Workspace.Updates.` | 文件变更通知、重新加载、冲突处理和单文件同步 |
| `MDHarbor.Workspace.Inspector.` | 仅在展开对应部分后执行高开销检查 |
| `MDHarbor.Markdown.WebLinks` / `MDHarbor.Slate.WebCards` | 校验 URL，在卡片和行内链接之间切换并保持 Markdown 可读 |
| `MDHarbor.Slate.IndependentPreviews` | 在两个快速预览中独立导航，重新加载已发布的工作表并保留草稿 |
| `MDHarbor.Workspace.Preferences.Appearance` | 检查配色对比度、颜色输入和主题应用 |
| `MDHarbor.Slate.Shortcuts.` | 检测快捷键冲突，保护输入法组字过程，并在扩展变更后刷新帮助 |
| `MDHarbor.Document.StyledTyping` / `MDHarbor.Document.TypingBoundaries` | 验证带格式的连续输入能与更改格式或调整图片大小分开撤销 |
| `MDHarbor.Slate.TextLayout` | 重新打开带样式的文字、链接和标题，检查行高和间距，确认清除格式后内容仍然完整 |
| `MDHarbor.Markdown.ListBranchMoves` / `MDHarbor.Slate.ListItem` | 验证列表项按钮以及移动、复制父项时是否保留其子项 |
| `MDHarbor.Slate.BlockMove` | 检查只能放到插入线指示的位置，并交换数量相同且互不重叠的两组块 |
| `MDHarbor.Slate.ImagePlacement` / `MDHarbor.Slate.ImageSettings` | 预览和取消尺寸调整，一次应用路径、说明、宽度和对齐方式，再一次性撤销 |
| `MDHarbor.Slate.ImageCache` / `MDHarbor.Slate.ImageLimits` | 检查图片尺寸限制、异步加载以及文件更新后的缓存处理 |
| `MDHarbor.Assets.ContentBrowserPanels` / `MDHarbor.Assets.CurrentSheetGuard` / `MDHarbor.Assets.ReferenceLabel` | 检查资产操作菜单、切换工作表后的误写保护和链接名称编辑 |
| `MDHarbor.Tables.` | 无需打开窗口即可验证行列变更、重叠区域交换与还原，以及含空单元格和引号内换行的 TSV 数据读写 |
| `MDHarbor.Slate.Table` | 交换单元格区域、插入内容、调整行高和列宽、合并与填充 |
| `MDHarbor.Slate.TableSortHistory` | 编辑排序键时按显示顺序复制，并验证撤销和重做后的行顺序与选区 |
| `MDHarbor.Slate.ShellDrop` | 在 Windows 上，从 Shell 数据对象（`CF_HDROP`）获取测试生成的 PNG 并插入单元格。仅使用测试文档，不操作鼠标、剪贴板或资源管理器窗口。 |
| `MDHarbor.Extensions.` | 分别注册和移除功能，检测冲突并在导入或导出失败时回滚 |
| `MDHarbor.References.Parameter` | 查找 Blueprint 和 C++ 中公开的输入、输出和返回值，并保留相应链接 |
| `MDHarbor.Workspace.Skills.` | 检查项目文件，确保选择客户端之前不会写入 |
| `MDHarbor.Markdown.Mermaid` / `MDHarbor.Slate.Mermaid` | 安装异常、可编辑原文、无浏览器时的原文显示 |
| `MDHarbor.Renderer.Mermaid.` | 渲染协议、预览状态和屏幕外浏览器释放 |

## 运行可选的编辑器检查

沿用上面的 `$editor` 和 `$common`，逐条运行以下命令。确认指定测试实际运行并通过。如果输出提示需要添加启动参数，说明该检查已跳过。


```powershell
& $editor @common -NullRHI -NoCEF -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Workspace.Skills.'
```

**Windows 日语输入测试**使用 Microsoft IME 转换一组固定短语，再将符合预期的候选词传入表格单元格使用的文本输入上下文。如果没有日语输入法，或所有短语的首选词均与预期不符，测试将失败。测试不会操作键盘或候选窗口。

```powershell
& $editor @common -NullRHI -NoCEF -MDHarborTestJapaneseIme -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Slate.TextComposition'
```

**离屏渲染。** 请使用可用的图形后端并去掉 `-NullRHI`。[窗口测试](../../Source/MDHarborTests/Private/Workspace/MDHarborRenderTests.cpp)需要同时指定 `-RenderOffscreen` 和 `-MDHarborTestRendering`。测试会绘制示例工作表和偏好设置，打开两个快速预览，并检查切换主题后草稿是否保留。

[图标测试](../../Source/MDHarborTests/Private/Workspace/MDHarborGlyphRenderTests.cpp)检查每个图标的像素，确认加号的横竖两笔都可见，菜单和拖动手柄上的各个圆点彼此分开。

[图标测试图集](../../Source/MDHarborTests/Private/Workspace/MDHarborIconGalleryTests.cpp)在浅色和深色背景下，按 75%、100%、125%、150% 和 200% 检查粗体、书本和侧边栏图标的细节。[编辑界面测试](../../Source/MDHarborTests/Private/Workspace/MDHarborEditingGalleryTests.cpp)打开格式、列表、图片和移动菜单，检查窄窗口布局。[正文菜单测试](../../Source/MDHarborTests/Private/Editing/MDHarborMenuTests.cpp)使用 `Shift+F10` 检查选区改变时的保护、链接粘贴及跨可视化编辑和源码模式的撤销与重做。[弹出菜单测试](../../Source/MDHarborTests/Private/Editing/MDHarborMenuSurfaceTests.cpp)对比四个角与背景的像素，检查右键单击或按下 `Shift+F10` 后的菜单位置，并确认输入框保留焦点。请同时使用以下三个筛选条件。

```powershell
& $editor @common -RenderOffscreen -AllowCommandletRendering -MDHarborTestRendering -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Slate.Offscreen+MDHarbor.Slate.DocumentMenus+MDHarbor.Slate.PopupSurfaces'
```

默认不保存图像。如需查看布局，请在渲染命令的 `-culture=en` 前添加 `-MDHarborCaptureFixtures`。在输出中找到 `MDH fixture set <id>`、`MDH edit gallery <id>`、`MDH icon gallery <id>`、`MDH menu gallery <id>`、`MDH popup gallery <id>`，然后打开用户临时目录下的 `MDHarborFixtures/<id>/`。PNG 仅包含测试窗口。在本地检查后，删除本次运行的文件夹。

## 检查可选 Mermaid 模块

在偏好设置中[启用并安装 Mermaid](Guide.md)。打开 `mermaid` 代码块并等待预览。激活后，独立的 [MDHarborMermaidTests 模块](../../Source/Mermaid/MDHarborMermaidTests) 才会注册。无人值守运行时复用上面的变量，并使用实际渲染后端。测试开关只请求验证和激活。

```powershell
./Install-Mermaid.bat -Check -NoPause
if ($LASTEXITCODE -ne 0) { throw 'Verify Mermaid before running the renderer tests.' }
& $editor @common -RenderOffscreen -AllowCommandletRendering -MDHarborTestMermaid -culture=en `
    '-ExecCmds=Automation RunTests MDHarbor.Renderer.Mermaid.'
```

如果没有匹配的渲染测试，请检查模块是否已激活。`-NullRHI`、`-NoCEF` 和 `-NoMDHarborMermaid` 会阻止激活。请在临时副本中验证下列情况。

| 初始状态 | 操作 | 预期结果 |
| --- | --- | --- |
| 未安装 | 打开 `mermaid` 和 `mmd` 代码块 | 原文可读，显示设置链接，不会自动安装 |
| 有本地缓存 | 从缓存安装，检查期间重新打开工作表 | 两个预览共享一次安装。正文和撤销历史保留 |
| 有原始压缩包 | 先取消文件选择，再选取正确的 `.tgz` | 取消时没有变化，校验成功后开始渲染 |
| 无缓存 | 拒绝下载请求 | 不下载，仍可编辑原文 |
| 已用批处理安装 | 在偏好设置中重新检查 | 无需重启 UE 即可预览 |
| 缺少一个文件 | 重新运行安装程序 | 仅恢复缺失的文件 |
| 文件内容不同或路径被占用 | 查看偏好设置 | 指明并保留冲突项 |
| 已停用扩展 | 编辑、保存并导出 | 两个语言名称都保留为普通 Markdown 代码块 |

## 通过 Unreal MCP 重放编辑操作

启动目标编辑器，按照[本地回环连接说明](UnrealMcp.md)操作。出现提示时输入编辑器进程 ID。在完整的仓库中，切换回 `Plugins/MDHarbor` 目录。脚本依次验证日语和英语编辑操作，再分别检查一次文档库、结构和审核流程。若需在会话之间保留后台限制，请添加 `-StandardPacing`。

```powershell
$editorId = [int](Read-Host 'Unreal Editor PID')
if ($editorId -le 0) { throw 'A positive PID is required.' }
$live = '../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborLiveChecks.ps1'
$run = & $live -ExpectedProcessId $editorId -Suite Full -Language Both
$run | Select-Object passed, connectMs, totalMs
$run.stages | Select-Object name, elapsedMs
($run.stages | Where-Object name -eq 'Workflow').result | Select-Object passed, released
```

[审核流程](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Workflows/Invoke-MDHarborReviewWorkflow.ps1) 将一份[日语规格说明](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Fixtures/受け渡し台.md)和[审核记录](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Tests/Fixtures/確認記録.md)导入临时文档库。它测试经审核的修改、过期批准的拒绝、引用、任务、图表。两个版本都会检查导出 Markdown 的链接语法、显示文本和表格结构。如果 PowerShell 7 提供 `ConvertFrom-Markdown`，脚本还会检查渲染结果。确认 `passed` 和 `released` 均为 true。项目原有文档保持不变。

交互测试调用实际编辑器处理程序，在内部模拟输入法组词和文件拖放，不注入系统键盘、鼠标或剪贴板事件。实际测试 CEF 渲染时，主屏幕会出现一个不抢焦点的窗口。

```powershell
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1 -ExpectedProcessId $editorId -Language en -Visible -RequireMermaid
```

确认 `mermaid.rendering` 为 `passed`。省略 `-RequireMermaid` 时，如果渲染器不可用，验证通过的原文显示也会被接受。
