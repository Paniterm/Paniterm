---
name: paniterm-ui
description: 修改或评审 Paniterm 的 HuxerUI 界面、标签页、终端视图样式、主题、中英文文案、焦点或快捷键时使用。
---

# UI、终端视图与 HuxerUI 约定

修改 UI 或任务作用域前，先读取与 `mcpp.lock` 所锁版本匹配的官方 `huxerui-app-development` 技能，再按需查阅其参考文档：

```bash
find "${MCPP_HOME:-$HOME/.mcpp}/cache/src/huxerui.huxerui" -path '*/skills/huxerui-app-development/SKILL.md'
```

重点参考 `cpp-modules-and-mcpp.md`、`fundamentals.md`（`Lifecycle and tasks`）与 `dsl-style.md`。

## 组合与状态边界

- `src/ui/` 保持 100% 纯 C++23 Modules（`import std; import huxerui; import huxerui.terminal; import app.resources;`），禁止 `#include` / `#if` / `#pragma`。
- 调用 `UseState`、`UseTheme`、`UseTaskScope`、`UseApplicationTaskScope`、`UseViewHandle` 或 `Lifecycle` 的视图函数必须标注 `[[huxerui::composable]]`；文件 stem 保持全局唯一。
- `Application` 注册必须包含 `huxerui::terminal::Install` 到 `.application_hooks`，否则 `Terminal()` 视图缺少终端运行时支持。
- 每个 `TerminalSession` 同一时刻最多挂载一个交互式 `Terminal(session)` 视图，使用稳定 `.Key(tab.id)`，标签切换或移除不销毁后台会话，关闭标签时显式 `CloseAsync()`。
- 组合期只读 `State` 与声明视图；修改状态放进事件回调或异步任务完成回调中。

## 文案、主题与可访问性

- [Windows 安装界面](../../platform/windows/package/src/setup_page.cppm) 跟随系统主题，独立使用 `installer.resources`。同步维护 [安装器资源](../../platform/windows/package/resources/) 下的英文、中文和应用图标。
- 界面文案统一通过 `app::strings::*` 引用。`hrc` 按目录识别语言，默认英文放在 [strings/default.properties](../../resources/strings/default.properties)，中文放在 [strings-zh/zh.properties](../../resources/strings-zh/zh.properties)。新增键须中英同步并核对占位符。
- 主窗口与工具窗口统一使用 `PanitermWindowTheme`。界面风格 `ui_style` 与色彩模式 `theme` 独立。自绘控件从 `UseTheme()` 和 `UseEnvironment` 获取颜色与组件样式，需要区分风格时读取 `UseEnvironment<PanitermStyle>()`。终端局部主题与窗口共用 `BuildPanitermTheme`，保持完整的菜单与弹窗样式。
- Fluent UI 的样式与动效分别放在 [fluent_theme.cppm](../../src/ui/fluent_theme.cppm) 和 [fluent_motion.cppm](../../src/ui/fluent_motion.cppm)。页面从 `UseEnvironment<PanitermPalette>()` 读取语义色和 `fluent` 标志。切换风格不重建工作区和终端会话。
- [fluent_navigation.cppm](../../src/ui/fluent_navigation.cppm) 维护窗口级导航和筛选。主机网格与表格统一使用 [home_layout.cppm](../../src/ui/home_layout.cppm) 中的 HUI 布局测量，不能依据屏幕宽度猜测列数。
- 优先使用 SDK 控件。跨页面的图标按钮、紧凑操作和图文下拉框复用 `ui_kit.cppm` 的 `IconActionButton`、`CompactToolButton`、`DropdownSelect`，分别由 `IconButton`、`Chip`、`Select` 处理交互。图文选项按内容测宽，避免文字使用 `Grow` 撑满弹层。数字步进使用 `SpinBox`。
- 图标放在 `resources/images/`，使用 `app::images` 的资源标识。装饰图标用 `GlyphIcon`，交互控件提供本地化标签。
- [SSH 工作区](../../src/ui/session_workspace.cppm) 的文件、终端、监控使用同一横向 `SplitLayout`，用面板标识映射可见下标。中小视口使用互斥抽屉。保留终端父节点和键，隐藏概览时卸载 [监控视图](../../src/ui/session_monitor.cppm) 以停止轮询。
- 表单和标签栏通过 `ScrollPane` 使用单轴 `ScrollView`。SFTP 文件区使用 `VirtualList`，行键取完整路径。侧栏单击文件夹展开[树节点](../../src/ui/sftp_tree.cppm)，分支请求不改变根路径。独立文件页保留双击进入，文件双击和组合键多选共用 `MultiTapGesture`。
- 使用 [主题测试](../../tests/test_theme.cpp) 的可控时钟验证切页中途重绘、导航整行悬停和文件夹打开。测试程序旁的资源目录在 macOS 上为 `HuxerUI`，在 Windows 和 Linux 上为 `paniterm.resources`。
- 主窗口标题栏的会话标签使用 `TitleBarTabs`。滚动内容行要填满视口并标记 `WindowDragRegion`，确保打开会话后空白仍可拖动和双击。
- 分段选择统一调用 [SegmentedBar](../../src/ui/segmented_bar.cppm)，传入文字或图文选项、选中下标与回调。组件在本地为 SDK `SegmentedButton` 统一字重和滑动曲线，换向时两侧边缘都应朝新目标移动。
- 搜索框通过 `TextField::LeadingIcon` 添加资源图标。让控件按主题计算高度，避免外层固定高度裁剪文字。
- `TextField` 悬停时由公共指针处理逻辑显示 I 形，仅在有特殊需求的控件上显式设置 `PointerCursor`。
- 终端前景与背景跟随 `UseTheme()`，等宽字体和光标可见性使用应用设置。保留 `Lib-Terminal` 的默认 ANSI 配色与选区。
- 切换标签或点击工具栏按钮后注意归还终端 `ViewHandle` 焦点，保持快捷键（复制/粘贴/中断/标签切换）可用。
