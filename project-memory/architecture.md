# Paniterm 架构与当前边界

## 技术栈与依赖

- 构建与包管理：`mcpp`（C++23 Modules），构建插件为 `mcpp.plugins`（`0.31.0`），构建程序为 [build.mcpp](../build.mcpp)，包清单为 [mcpp.toml](../mcpp.toml)。
- UI、终端与设备通信使用 `huxerui.huxerui`（Git 标签 `v0.10.0`）、`huxerui.terminal`（`0.1.1`）和 `huxerui.deviceio`（`0.1.0`）。后两者的 Git 提交由 [mcpp.lock](../mcpp.lock) 锁定，运行时通过 `huxerui::terminal::Install` 与 `huxerui::deviceio::Install` 注册。
- 网络与 SSH 协议：`compat.libssh2`（`1.11.1`，图内静态构建，关闭默认 `zlib` 特性以避免与 Linux GTK4 运行时 `libz.so.1` 符号重叠，后端 `compat.mbedtls`）与 `chriskohlhoff.asio`（`1.38.2`）。
- 跨平台系统与数据工具使用 `mcpplibs.os`（`0.4.24`）和 `nlohmann.json`（`3.12.0`）。单元测试使用 `mcpplibs.mtest`（`0.11.7`）。[界面交互测试](../tests/test_theme.cpp) 通过仅在开发依赖中启用的 `huxerui.testing` 驱动真实控件，SFTP 使用内存目录。

## 模块与目录职责

| 路径 / 模块 | 职责 |
| --- | --- |
| [run.sh](../run.sh) / [run.ps1](../run.ps1) | 从本机的 `target/<triple>/<fingerprint>/bin` 选择最新的 Paniterm，macOS 优先使用应用包内的程序 |
| [src/ssh/session.cppm](../src/ssh/session.cppm)（`paniterm.ssh`） | SSH/SFTP/Jump/Tunnel 公共模型、`SftpClient` 与 `SshTunnelManager`（`-L`/`-D`）、密钥与 `known_hosts` 管理 API、`ConnectSshAsync`（支持纯 SFTP 模式） |
| [src/ssh/state.cppm](../src/ssh/state.cppm)（`paniterm.ssh.state`） | 单会话单线程 `SshConnectionState`（终端/SFTP/跳板与端口转发隧道统一调度与不透明 libssh2 句柄） |
| [src/ssh/libssh2_connect.cpp](../src/ssh/libssh2_connect.cpp) / [libssh2_jump.cpp](../src/ssh/libssh2_jump.cpp) / [libssh2_terminal.cpp](../src/ssh/libssh2_terminal.cpp) / [libssh2_sftp.cpp](../src/ssh/libssh2_sftp.cpp) / [libssh2_tunnel.cpp](../src/ssh/libssh2_tunnel.cpp) / [tunnel_codec.cpp](../src/ssh/tunnel_codec.cpp) / [libssh2_keys.cpp](../src/ssh/libssh2_keys.cpp) | `asio` + `libssh2` 非阻塞握手/`direct-tcpip` 跳板与 `-L`/`-D` SOCKS5 隧道/`known_hosts`/认证、`TerminalBackend`、SFTP 传输、`mbedtls` ECDSA P-256 密钥生成 |
| [src/transport/transport.cppm](../src/transport/transport.cppm) / [serial_backend.cpp](../src/transport/serial_backend.cpp) / [stream_backend.cppm](../src/transport/stream_backend.cppm) / [telnet_codec.cpp](../src/transport/telnet_codec.cpp) / [wsl_backend.cpp](../src/transport/wsl_backend.cpp)（`paniterm.transport`） | 串口传输（基于 `huxerui.deviceio` 模块）、通用流传输适配器（Raw TCP、Telnet RFC 854/1143、TLS 系统 CA/指纹校验、Unix Domain Socket、Docker/Podman 本地发现，以及 Windows ConPTY 未加引号 WSL 命令行启动器） |
| [src/session/hosts.cppm](../src/session/hosts.cppm) / [hosts.cpp](../src/session/hosts.cpp)（`paniterm.hosts`） | `SavedHost`（SSH/SFTP/串口/TCP/Telnet/TLS/Unix/容器/WSL 及端口转发规则）持久化、筛选与跳板环路校验（不保存明文秘密） |
| [src/session/credentials.cppm](../src/session/credentials.cppm) / [credentials.cpp](../src/session/credentials.cpp)（`paniterm.credentials`） | 以版本、会话 ID、主机、端口和账号认证 AES-256-GCM 记录，默认清单使用同目录的 `credentials.json`，自定义清单按文件名派生凭据库与主密钥，供 GUI、跳板和 CLI 按需取密 |
| [src/session/settings.cppm](../src/session/settings.cppm) / [settings.cpp](../src/session/settings.cpp) / [font_discovery.cpp](../src/session/font_discovery.cpp)（`paniterm.settings`） | `AppSettings` 界面风格（`ui_style`）、色彩模式（`theme`）、语言偏好、终端字体与字号（含跨平台 Nerd Font / Powerline 探测）、日志级别与滚动阈值及默认 SSH/SFTP 参数持久化（`settings.json`） |
| [src/session/log.cppm](../src/session/log.cppm) / [log.cpp](../src/session/log.cpp)（`paniterm.log`） | 线程/跨进程安全文件日志系统：按本地日期切片（`logs/paniterm-YYYY-MM-DD.log`），单文件超限滚动与留存清理，`0600` 权限 |
| [src/session/workspace.cppm](../src/session/workspace.cppm)（`paniterm.workspace`） | 多标签页会话列表（含纯 SFTP 与各类轻量传输会话）、连接态、SFTP/隧道句柄与批量关闭 |
| [src/session/single_instance.cppm](../src/session/single_instance.cppm) / [single_instance.cpp](../src/session/single_instance.cpp)（`paniterm.single_instance`） | GUI 单例检测与窗口唤醒（`NDEBUG` 发布模式默认启用，Debug 构建或 `--debug` 允许运行多实例，OS 内核锁 + 本机唤醒端口） |
| [src/ui/ui_kit.cppm](../src/ui/ui_kit.cppm)（`paniterm.ui.kit`） | 用 SDK 的 `Button`、`IconButton`、`Chip`、`Select` 封装共用操作与图文下拉框，保留紧凑尺寸和危险操作提示。终端字号在设置页直接使用 `SpinBox` |
| [src/ui/home_manager.cppm](../src/ui/home_manager.cppm) / [home_views.cppm](../src/ui/home_views.cppm) / [segmented_bar.cppm](../src/ui/segmented_bar.cppm) | 主页主机列表与搜索。已保存、最近连接和系统 SSH 共用按内容定高的 `HomeHostCardItem`。`HomeScopeBar` 将主机计数加入标签。所有窗口和表单通过 `SegmentedBar` 向 SDK 传入文字或图文选项，统一应用局部动效 |
| [src/ui/tool_windows.cppm](../src/ui/tool_windows.cppm)（`paniterm.ui.windows`） | 单实例非模态独立工具窗口注册与激活管理（`ToolWindowRegistry` / `ToolWindowRoot`） |
| [src/ui/tab_bar.cppm](../src/ui/tab_bar.cppm)（`paniterm.ui.tabs`） | `UnifiedTabStrip` 承载主页、快速切换与会话标签，`TitleBarTabs` 在横向滚动区内将空白交给系统处理拖动和双击。标签保留切换、关闭与右键菜单 |
| [session_workspace.cppm](../src/ui/session_workspace.cppm) / [session_sidebar.cppm](../src/ui/session_sidebar.cppm) | SSH 使用横向三栏与稳定的终端节点，左右分别是文件和概览。中小视口用互斥抽屉，纯 SFTP 保留独立文件视图 |
| [session_monitor.cppm](../src/ui/session_monitor.cppm) / [remote_metrics.cppm](../src/ssh/remote_metrics.cppm) | 仅当前 SSH 概览通过已有控制器的 exec 通道轮询 Linux 指标。CPU 与网速由两次采样计算，网络使用远端开机时间差，失败时停止并提供重试 |
| [src/ui/sftp_panel.cppm](../src/ui/sftp_panel.cppm)（`paniterm.ui.sftp`） | SFTP 目录浏览、文件选择器上传/下载、拖拽上传、取消与进度队列（左侧[文件树](../src/ui/sftp_tree.cppm)按路径按需加载分支，独立 SFTP 标签使用详细表格，[目录和重命名弹窗](../src/ui/sftp_dialogs.cppm)共用） |
| [src/ui/keys_dialog.cppm](../src/ui/keys_dialog.cppm)（`paniterm.ui.keys`） | SSH 密钥与 `known_hosts` 管理。默认风格使用模态弹窗，Fluent 在主页内管理并通过单独弹窗选用私钥 |
| [src/ui/tunnel_dialog.cppm](../src/ui/tunnel_dialog.cppm)（`paniterm.ui.tunnel_dialog`） | SSH 会话内端口转发管理（支持模态弹窗与单标签非模态独立窗口，`-L` 本地转发与 `-D` 动态 SOCKS5 启停与连接计数） |
| [src/ui/connect_panel.cppm](../src/ui/connect_panel.cppm) / [session_dialog.cppm](../src/ui/session_dialog.cppm) / [session_launcher.cppm](../src/ui/session_launcher.cppm) | 左侧紧凑可拖拽会话列表（全协议筛选与分组、删除确认弹窗）、多协议新建/编辑模态弹窗与各类会话异步启动器（含本地终端注入 PATH 与 Console 内部兜底） |
| [fluent_theme.cppm](../src/ui/fluent_theme.cppm) / [fluent_motion.cppm](../src/ui/fluent_motion.cppm) | Fluent UI 的明暗主题、控件样式、浮层材质、指示条与过渡动画 |
| [fluent_navigation.cppm](../src/ui/fluent_navigation.cppm) / [home_layout.cppm](../src/ui/home_layout.cppm) | 窗口保存导航和筛选条件，主页共用连接、密钥和设置逻辑。按当前视口测量卡片网格及系统 SSH 和主机列表列宽 |
| [src/ui/palette.cppm](../src/ui/palette.cppm) / [icons.cppm](../src/ui/icons.cppm) / [theme.cppm](../src/ui/theme.cppm)（`paniterm.ui.palette` / `icons` / `theme`） | 主窗口与工具窗口通过 `PanitermWindowTheme` 共享风格、色彩模式、字体与语言偏好。默认使用 Huxer UI，切换风格时由主题环境派发 `PanitermPalette` 和控件样式，无需重启。分段控件使用 `TweenSpec`，SVG 按主题着色。终端沿用当前风格与字体设置，ANSI 配色与选区由 `Lib-Terminal` 提供 |
| [src/ui/settings_page.cppm](../src/ui/settings_page.cppm)（`paniterm.ui.settings`） | 通用与外观、连接、安全与快捷键等分类设置。默认风格使用自适应弹窗，Fluent 在主页内显示 |
| [src/ui/app.cppm](../src/ui/app.cppm)（`app`） | 自定义标题栏与会话标签、主页和会话工作区切换、托盘控制与全局快捷键。Fluent 将主机搜索框置于标题栏，主页共用可折叠导航栏 |
| [src/cli/cli.cppm](../src/cli/cli.cppm) / [cli_task_runner.cppm](../src/cli/cli_task_runner.cppm) / [cli_local.cpp](../src/cli/cli_local.cpp) / [cli_commands.cpp](../src/cli/cli_commands.cpp) / [cli_ssh_config.cpp](../src/cli/cli_ssh_config.cpp)（`paniterm.cli` / `paniterm.cli.runner`） | 无头 CLI 协程调度器与 AI 友好输出（`--json` 结构化结果与 schema、环境变量凭据、`help`/`version`/`host`/`discover`/`exec`/`sftp`/`send`/`tunnel`） |
| [platform/](../platform/) / [assets/](../assets/) | Linux / Windows / macOS 平台进程入口（含 Windows `WM_SETICON` 任务栏/标题栏图标、Linux `XDG_DATA_DIRS` 与 macOS `Info.plist.in`）、以及统一衍生的多平台图标资产（`app.ico` / `AppIcon.icns` / `paniterm.svg`） |
| [platform/windows/package/](../platform/windows/package/) | 独立的 `paniterm-Installer` 使用 HuxerUI 的 `windows-installer` 功能连接 WiX Burn。安装器与主程序共享 [app.ico](../platform/windows/app.ico)，界面资源单独编译为 `installer.resources`。 |
| [resources/](../resources/) | 英文/中文文案、统一品牌 `app_icon`（1x/2x）与 `tray_icon`（1x/2x）光栅图标，经 `hrc` 编译为 `app.resources` |

## 当前阶段与能力边界

- 已支持 8 类会话与传输协议：SSH、纯 SFTP（免 PTY）、串口（UART）、Telnet、Raw TCP、TLS Socket、Unix Domain Socket、Docker/Podman 容器与 WSL 发行版，并内置 SSH `-L` 本地转发与 `-D` 动态 SOCKS5 代理管理及同二进制无头 CLI。
- 尚未覆盖真实远程 SSH 服务器端到端联调、SSH `-R` 远程端口转发及移动端（Android / iOS）平台壳。

## TODO

- [ ] **Arch Linux AUR（`paniterm-bin`）**：待在 [aur.archlinux.org](https://aur.archlinux.org/) 注册账号、创建 `paniterm-bin` 并配置发布 SSH 密钥（`AUR_SSH_PRIVATE_KEY`）后，补齐共用 `.desktop`、`PKGBUILD` / `.SRCINFO`、`release.yml` 自动同步与官网 AUR 入口。
