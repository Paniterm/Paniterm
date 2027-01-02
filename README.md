<div align="center">
  <img src="assets/paniterm.svg" width="88" height="88" alt="Paniterm 图标">
  <h1>Paniterm</h1>
</div>

[![CI](https://github.com/Paniterm/Paniterm/actions/workflows/ci.yml/badge.svg)](https://github.com/Paniterm/Paniterm/actions/workflows/ci.yml)
[![License: Apache-2.0](https://img.shields.io/badge/License-Apache--2.0-blue.svg)](LICENSE)

[English](README.en.md) · [源码仓库](https://github.com/Paniterm/Paniterm) · [下载与 Linux 软件仓库](https://paniterm.github.io/Paniterm/) · [Releases](https://github.com/Paniterm/Paniterm/releases)

基于 **C++23 Modules**、`mcpp`、`HuxerUI`、`huxerui.terminal` 与 `libssh2` 构建的轻量、现代、可靠的跨平台 SSH 图形化终端客户端（原名 Panicle）。

在 **设置 → 通用与外观 → 界面风格** 中选择默认的 Huxer UI 或 Windows 11 风格的 Fluent UI。切换立即生效，已打开的会话保持连接。浅色、深色和跟随系统可单独设置。

Fluent UI 在左侧导航中提供主机、最近连接、系统 SSH、密钥管理和设置。按 `Ctrl+F` 搜索主机，拖动导航栏右缘调整宽度，双击右缘恢复默认宽度。

SSH 会话默认在左侧显示 SFTP 文件，中间显示终端，右侧显示系统监控和连接信息。拖动分隔线调整宽度，点击工具栏两端的文件夹或脉冲图标收起侧栏。窄窗口使用抽屉。按 `Ctrl+Shift+E` 切换文件树。

单击文件夹或左侧箭头可原地展开和收起，搜索会保留匹配项的上级目录。地址栏显示树的根目录，输入路径回车可跳转，点击 ↑ 可返回上一级。右键文件夹可在其中新建目录或上传文件。独立 SFTP 标签仍使用详细表格。

右侧概览可见时，Paniterm 复用 SSH 连接约每 3 秒读取一次 Linux 的 `/proc` 和 `df` 数据，显示 CPU、内存、根分区和非回环网络速率。远端需允许 SSH 执行命令并提供 `awk`。收起面板或离开概览会暂停采样。

## 命名由来

**Paniterm** = **Pani**cle + **Term**inal：

- **Pani-** ← **Panicle**（`/ˈpænɪkəl/`，源自拉丁语 *panicula*）：植物学“圆锥花序”（稻穗），延续“绿茎金穗”图标标志；主轴分叉挂载千百谷粒喻指单个轻量核心并发连接多台远端节点，成熟低垂的稻穗象征沉稳、不打扰工作流的设计美学。
- **-term** ← **Terminal**（终端）：延续开源终端经典的 `-term` 命名传统，直观体现 SSH 与命令行终端核心能力。

## 一键安装（Linux 软件源）

```bash
curl -fsSL https://paniterm.github.io/Paniterm/setup-repo.sh | sudo bash
```

> 自动校验并导入 GPG 签名公钥、配置 APT（Debian/Ubuntu）或 RPM（Fedora/RHEL/openSUSE）系统源并安装 `paniterm`；仅配置源可加 `--repo-only`，移除可加 `--uninstall`。其他平台归档与无头 CLI 用法见 [下载页](https://paniterm.github.io/Paniterm/)。

**直接安装**本项目新构建的 `.deb` 或 `.rpm` 也会配置官方稳定源和随包公钥，之后可随系统更新。已有的 Paniterm 源会保留。RPM 包管理器首次验签时可能提示确认公钥。AppImage 和便携归档不会修改系统源。

卸载应用后会保留软件源。如需移除源配置和公钥文件，可执行 `curl -fsSL https://paniterm.github.io/Paniterm/setup-repo.sh | sudo bash -s -- --uninstall`。

## 技术栈

- 构建与依赖管理（CI 使用 2026.12.13.2）：[mcpp](https://github.com/mcpp-community/mcpp)（纯 C++23 Modules 构建图）
- 界面采用 `huxerui.huxerui`（`0.10.0`）自带的 Huxer Design，支持浅色、深色和跟随系统。分段选择器使用[换向补丁](patches/huxerui-segment-motion.patch)，连续切换时从当前位置滑向最新选择。
- [文本指针补丁](patches/huxerui-text-cursor.patch) 让鼠标悬停在可编辑输入框时显示 I 形指针。
- Linux 构建自动应用 [GTK 兼容补丁](patches/huxerui-gtk-transform.patch)，用于 Cairo 渲染器下的 SVG 图标和滚动内容。[窗口圆角补丁](patches/huxerui-gtk-corners.patch) 在支持合成的桌面上为主窗口添加圆角，去除 Breeze 在四角留下的矩形阴影。
- 终端与设备通信使用 `huxerui.terminal`（`0.1.1`）和 `huxerui.deviceio`（`0.1.0`），Git 提交由 [mcpp.lock](mcpp.lock) 锁定。
- SSH 协议栈：`compat.libssh2`（`1.11.1`，内置 `compat.mbedtls` 图内源码编译）+ `chriskohlhoff.asio`

## 构建与测试

```bash
# 构建应用
mcpp build

# 运行本地应用
mcpp run

# 运行单元测试
mcpp test
```

只想打开最近编译的程序时，Linux 和 macOS 运行 [`./run.sh`](run.sh)，Windows PowerShell 运行 [`.\run.ps1`](run.ps1)。脚本按可执行文件的修改时间选择当前平台的最新构建，跳过测试程序和打包副本，不触发编译。可追加 `--version` 查看版本，或用 `--allow-multiple` 另开实例。

`mcpp test` 会自动启用 `huxerui.testing`，在无头窗口中验证导航动效和 SFTP 文件夹操作，使用内存目录，无需连接 SSH 服务器。

### Windows x64 安装包

在 Windows x64 上执行 `python .github/scripts/package_desktop.py windows-x86_64 --profile release-size`，可在 `dist/` 生成便携版 ZIP 和 [Paniterm 安装器](platform/windows/package/) EXE。安装器跟随系统浅深色，支持中英文、选择安装目录和可选的桌面快捷方式。再次运行同版本安装器可修复或卸载。

## 项目规范与目录

- 工程与 AI 协作规范统一维护在 [AGENTS.md](AGENTS.md)（`CLAUDE.md` 引用同一份规则）。
- 按需读取技能位于 `project-skills/`，项目现状与设计记忆位于 `project-memory/`（命名决策持久化于 [project-memory/decisions.md](project-memory/decisions.md)）。
- CI 与发布流程见 [.github/workflows/](.github/workflows/)，双语发版说明位于 `docs/releases/`。

## 开源协议

Paniterm 原创代码采用 [Apache License 2.0](LICENSE) 开源；第三方组件版权与协议文本保留在 [NOTICE](NOTICE) 与 [licenses/](licenses/) 目录。
