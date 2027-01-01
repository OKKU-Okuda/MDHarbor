# 翻译 MDHarbor

[MDHarbor](../../README.md) · [编辑器指南](Guide.md) · [扩展功能](Extending.md) · [测试](Testing.md)

> 开发脚本位于 MDHarbor 仓库根目录。请获取完整仓库，在 `Plugins/MDHarbor` 下运行脚本示例。 [mdharbordev-workflow](https://github.com/OKKU-Okuda/MDHarbor/tree/main/.agents/skills/mdharbordev-workflow)

编辑器会加载插件的 `MDHarbor` 本地化目标。英语是源语言，缺少可用翻译时也会显示英语。随插件提供的语言代码如下。

`en` · `ja` · `zh-Hans` · `ko` · `fr` · `de` · `es` · `pt-BR`

## 修改已有翻译

1. 在 [MDHarbor.tsv](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Localization/MDHarbor.tsv) 中按**命名空间和键**查找条目，并检查显示位置。例如，`MDHarborReferences/Owner` 指的是声明成员的类型或资产，译为「所属对象」。`SMDHarborWindow/OwnerHint` 指的是文档的「负责人」。
2. 以 UTF-8 编辑目标语言列。每个条目占一行，保持制表符分隔和列顺序不变。填写所有语言列。
3. 从插件根目录用 Windows PowerShell 5.1 或 PowerShell 7 运行[离线编译器](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1)。无需启动 Unreal Editor。

运行下载的脚本前，请核实来源，并在文件属性中查看签名和阻止状态。`RemoteSigned` 仅适用于启动的子进程。请勿更改系统执行策略。

```powershell
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1
powershell.exe -NoLogo -NoProfile -ExecutionPolicy RemoteSigned -File ./../../.agents/skills/mdharbordev-workflow/scripts/Localization/Compile-Localization.ps1 -Check
```

第一条命令更新 `Content/Localization/MDHarbor/` 中有变化的资源。第二条命令只检查 C++ 键、英文原文、翻译、占位符以及资源文件的实际字节，不写入文件。可以在刚签出的副本中单独运行 `-Check`。请一并提交 TSV、修改过的 C++ 源文件以及更新的 `MDHarbor.locmeta` 和 `<culture>/MDHarbor.locres`。

## 添加英文消息

为每个含义分配稳定的键。保留 `FText` 类型直到显示。将文件名、数量和用户输入作为参数传递，方便译文按语言习惯调整顺序。

```cpp
#define LOCTEXT_NAMESPACE "MDHarborReferences"

const FText Hint = FText::Format(
    LOCTEXT("ResultLimit", "First {0} results. Refine your search."),
    FText::AsNumber(Limit));

#undef LOCTEXT_NAMESPACE
```

编译器检查 `Source/MDHarbor/`, `Source/Mermaid/MDHarborMermaid/`, `Source/MDHarborMcp/` 下的 `.cpp`、`.h` 和 `.inl` 文件。使用 `LOCTEXT` 时设置 `LOCTEXT_NAMESPACE`，或使用 `NSLOCTEXT` 显式传入命名空间。每个参数应为一个双引号字符串字面量。扫描器直接读取源码，请避免用宏封装参数，也不要在 C++ 注释中写调用示例。

将英文字面量的内容原样复制到 `en` 列。Unreal 在加载翻译时会核对英文原文的哈希值。只修改措辞时保留原来的键，并复核所有语言的译文。同一命名空间下的同一个键只能对应一条英文原文和一行记录。删除最后一处调用后，请移除对应行。

## 保留格式

| 表中的写法 | 规则 |
| --- | --- |
| `{0}`、`{Name}` | 大小写、拼写和出现次数必须一致。可以调整顺序。 |
| `\n` / `\r` / `\t` | 分别表示字段内的换行、回车和制表符。 |
| `\"` / `\\` | 表示双引号和反斜杠字符。 |
| `\x20` | 保留译文末尾有意添加的半角空格。 |

请保留标识符、Markdown 语法、链接目标、斜杠命令、MCP 字段和作者已写好的内容，翻译周围的界面文字。添加新语言时，在表头添加唯一的语言代码，翻译每一行后重新生成资源，并更新相应指南和分发检查。

## 在编辑器中验证

如果修改了 C++，请重新编译，再以目标语言启动编辑器。检查齿轮菜单、表格工具、引用搜索、冲突警告以及带实际参数的提示。缩窄面板，检查文字截断、缺字和快捷键提示是否清晰。

Unreal MCP 运行时，可执行[交互检查](https://github.com/OKKU-Okuda/MDHarbor/blob/main/.agents/skills/mdharbordev-workflow/scripts/Verification/Invoke-MDHarborChecks.ps1)。`-Language en` 和 `-Language ja` 只选择测试文本。请单独设置编辑器的显示语言。
