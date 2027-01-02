---
name: paniterm-build-and-test
description: 修改 Paniterm 构建配置、mcpp 依赖、模块图、平台入口、单元测试，或执行改动后最小验证时使用。
---

# 构建、依赖与验证

命令在仓库根执行；首次使用 `mcpp` 前先执行 `mcpp --agent-skill-doc` 载入工具契约，再读 [mcpp.toml](../../mcpp.toml) 与 [build.mcpp](../../build.mcpp)，不切换用户默认工具链；排错或查子命令时配合 `mcpp <cmd> --agent-skill-doc`、`mcpp why` 与 `mcpp explain`。

## 构建边界

- 保持 `[build] sources = []`，在 `[package.metadata.huxerui]` 声明 `resources = "resources"`，由 `huxerui::rules::configure()` 接管源码扫描、`hcg` 转换与 `hrc` 资源编译。
- 不将原始 `src/` 与 `.huxerui/generated/` 重复加入编译；不手改 `target/`、`.mcpp/`、`.huxerui/` 或 `mcpp.lock`。
- Linux 下 [mcpp.toml](../../mcpp.toml) 的 `xim:glib` / `xim:fontconfig` workspace 声明与 [build.mcpp](../../build.mcpp) 的 `link_linux_xpkg_closure()` 必须同步维护，确保链接库与运行时 rpath 一致。
- `huxerui.terminal` 与 `huxerui.deviceio` 的 Git 提交均依赖 `huxerui.huxerui = "0.9.7"`。根包通过 `override = true` 统一使用 HuxerUI 的 Git 标签 `v0.10.0`。升级时按需用 `mcpp update <包名>` 刷新对应提交，再构建并检查锁文件。mcpp 按行号应用补丁，`git apply --check` 通过后仍须核对各段起始行。
- [huxerui-resources.patch](../../patches/huxerui-resources.patch) 在补丁变体下为 SDK 根目录提供备用查找路径。保留补丁时需用 `override = true` 让整张依赖图使用同一个 SDK 变体。
- `mcpp.plugins` 使用 `override = true` 统一应用和 SDK 构建规则的插件版本，避免在同一构建程序中重复声明 `mcpp.dist.*` 模块。
- [huxerui-gtk-transform.patch](../../patches/huxerui-gtk-transform.patch) 在 Linux 保留二维变换并用局部坐标绘制 Cairo 节点。升级 SDK 后用 `GSK_RENDERER=cairo` 检查首页、下拉菜单打开和关闭时的 SVG 图标及滚动内容。
- [huxerui-gtk-corners.patch](../../patches/huxerui-gtk-corners.patch) 在 Linux 合成桌面裁剪自绘窗口。用 Breeze 浅色和深色主题检查普通窗口四角的透明度、弹窗遮罩和最大化还原。
- [huxerui-segment-motion.patch](../../patches/huxerui-segment-motion.patch) 让分段控件在推进动画前读取新目标。升级时用 `mcpp test theme` 核对中途换向和胶囊宽度。
- [huxerui-text-cursor.patch](../../patches/huxerui-text-cursor.patch) 为启用的 `TextField` 提供 I 形鼠标指针。升级时检查表单、密码框、多行编辑器和 `SpinBox` 数字区的悬停效果，确认禁用输入框与加减按钮仍使用各自的指针。
- [lib-terminal.patch](../../patches/lib-terminal.patch) 保留可编辑的多行粘贴确认。Windows 上首次拉取时应使用 LF，避免补丁上下文不匹配。
- 增删 `.cppm` 模块导入后若遇到 P1689 模块图分歧报错，仅针对性执行 `mcpp clean` 后重建，不清理全局 `~/.mcpp` 缓存。
- 仅打开已有构建时用 [run.sh](../../run.sh) 或 [run.ps1](../../run.ps1)。两个脚本按可执行文件修改时间选取本机产物，支持透传 `--version` 等参数。

## 最小验证选择

| 改动范围 | 执行命令 |
| --- | --- |
| 纯文档 / 技能 / 记忆 | 校验相对链接、`AGENTS.md` 行数/字符数、`SKILL.md` 行数 |
| SSH 传输 / 会话模型 | `mcpp build && mcpp test ssh && mcpp test workspace` |
| UI 界面 / 文案 / 样式 | `mcpp build && mcpp test` 并核对 `hcg` / `Use` 守卫；交互改动需实窗启动 `mcpp run` 验证 |
| 依赖 / `build.mcpp` / 平台入口 | `mcpp build && mcpp test` 及 `mcpp run --print-launch --message-format json` |
| Linux 原生安装包 | `python3 -m unittest discover -s tests -p 'test_*.py'`，在 Linux x86_64 使用 GnuPG、dpkg-deb、rpm、rpm2cpio 和 cpio 执行 `python3 .github/scripts/package_linux.py --profile release-size` |
| Windows 安装器 | `python -m unittest discover -s tests -p 'test_*.py'` 并按 [发布技能](../paniterm-release/SKILL.md) 在 Windows 独立打包验证 |

- `tests/` 使用 `mcpplibs.mtest` 的 `UTest`，不写独立 `main()`。[界面交互测试](../../tests/test_theme.cpp) 使用 `huxerui.testing` 的 `UiTest`，由 `[dev-dependencies]` 开启 `testing`。两处 SDK 版本和补丁列表须同步，避免引入未打补丁的第二份 SDK。
- 规范守卫：
  - 按 [AGENTS.md](../../AGENTS.md) 检查预处理指令、`Use` 子串和单文件行数，覆盖 `platform/windows/package/`。
