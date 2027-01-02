# Paniterm 已知坑点与生态备忘

来源于对 `Lychee`、`Hxlings`、`Irasio` 及 `Lib-Terminal` 的实测经验记录；随本仓库实际验证持续修订。

## 1. Linux 下 `glib` / `fontconfig` 链接库与运行时加载库不一致
- **原因**：`huxerui.huxerui` 链接 `xim` 中的 `glib` / `fontconfig` 时默认未注入 rpath，可能导致链接 `2.88.3` 而在运行时解析到宿主其他版本，被 `mcpp` 运行时闭包校验拒绝。
- **处理**：在 [mcpp.toml](../mcpp.toml) 的 Linux workspace 显式声明 `xim:glib` 与 `xim:fontconfig`，并在 [build.mcpp](../build.mcpp) 通过 `link_linux_xpkg_closure()` 追加 `-L` 与 `-Wl,-rpath`。

## 2. `huxerui.huxerui` 补丁变体冲突与 macOS `mcpp test`
- `mcpplibs.openkal` 0.27.12 要求 mcpp ≥ 2026.12.13.1。桌面 CI 和发布构建统一使用 2026.12.13.2。
- Windows 打包依赖 WiX 5.0.2-1，其固定的 curl 8.21.0_7 已从 curl.se 下架。旧版 xim 索引缺少备用地址时，按 [桌面构建](../.github/workflows/desktop.yml) 校验归档并通过 `MCPP_ARCHIVES` 提供。
- HuxerUI 0.10.0 从 `[package.metadata.huxerui]` 读取 `resources`，已自行限制资源目录监听范围。应用和打包分支均调用无参 `huxerui::rules::configure()`。
- HuxerUI 0.10.0 的 `SegmentedButton` 在 `OnFrame` 中推进旧动画，随后才在 `PrepareGeometry` 中设置新目标。快速换向时会沿旧方向多走一帧。[分段换向补丁](../patches/huxerui-segment-motion.patch) 在布局结束、动画采样前同步新目标，保留 SDK 对减少动效设置的处理。SDK 还会将选中项设为半粗体，项目统一同组标签的字重以稳定按最长标签测算的宽度。[主题测试](../tests/test_theme.cpp) 逐帧检查原生控件的绘制矩形。
- HuxerUI 0.10.0 的 `TextField` 默认没有声明鼠标指针。显式添加 `PointerCursor` 在控件禁用时仍然生效，因此[文本指针补丁](../patches/huxerui-text-cursor.patch) 在命中测试后检查输入框的实际启用状态，并优先保留控件显式指定的指针。`SpinBox` 内部的文本区也复用这一逻辑。
- HuxerUI 0.10.0 的 Linux 渲染器通过 `gtk_snapshot_transform_matrix` 提交 SVG 缩放和滚动偏移。[GTK 4.16](https://github.com/GNOME/gtk/blob/4.16.13/gsk/gsktransform.c#L520-L523) 把通用矩阵归为未知类型，[Cairo 绘制路径](https://github.com/GNOME/gtk/blob/4.16.13/gsk/gskrendernodeimpl.c#L3599-L3613) 会将其填成粉色。[GTK 变换补丁](../patches/huxerui-gtk-transform.patch) 对无旋转、无倾斜的变换依次调用平移和缩放接口，其他矩阵沿用 SDK 实现。[GTK 4.16 的 Cairo 快照](https://github.com/GNOME/gtk/blob/4.16.13/gtk/gtksnapshot.c#L2320-L2344) 还会缩放平移量，导致首页 SVG 图标移出裁剪区域。补丁让 Cairo 在节点的局部坐标系中绘制，再由 GSK 应用变换。
- [mcpp.toml](../mcpp.toml) 用 `override = true` 统一根包、`Lib-Terminal` 和 `Lib-DeviceIO` 的 SDK 补丁变体。变体名称带哈希后缀，`mcpp::dep_dir("huxerui")` 可能为空，[资源构建补丁](../patches/huxerui-resources.patch) 此时通过 SDK 自带的 `buildtools/mcpp/huxerui-build-rules` 定位 SDK 根目录。
- `huxerui.rules` 0.10.0 在 macOS 上根据 `app.has_tests` 跳过测试构建中的应用打包，资源部署在 `bin/HuxerUI/`。Windows 和 Linux 使用 `bin/paniterm.resources/`。[界面测试](../tests/test_theme.cpp) 根据平台从测试程序旁加载资源。
- SDK 构建规则依赖 `mcpp.plugins 0.26.1`。根包将其统一覆盖为 `0.31.0`，否则构建程序会同时加载两版 `mcpp.dist.appimage`。
- Windows 上用临时 `USERPROFILE` 隔离启动时，需在临时目录内创建 `AppData\Local`。SDK 通过 `SHGetKnownFolderPath` 查询该目录，仅设置 `LOCALAPPDATA` 会导致启动时报 `could not resolve Local App Data`。
- Windows 旧版安装包和 HuxerUI 模板生成的 Burn 升级标识不同。[Bundle.wxs.in](../platform/windows/package/Bundle.wxs.in) 沿用 v0.2.7 的 `UpgradeCode`，MSI 仍由应用 ID 加 `.msi` 派生。更新模板时用 [分发测试](../tests/test_distribution.py) 核对两者。

## 3. Linux 下 `compat.libssh2` 静态 `zlib` 与运行时 `libz.so.1` 符号重叠
- **现象**：若启用 `compat.libssh2` 默认 `zlib` 特性，静态 `compat.zlib@1.3.2` 会与 Linux GTK4 运行时加载的 `libz.so.1` 产生 10 个符号重叠告警。
- **处理**：已在 [mcpp.toml](../mcpp.toml) 中对 `compat.libssh2` 设置 `default-features = false`（SSH 默认使用无压缩协商），消除链接符号重叠告警。

## 4. HuxerUI `hcg` 对 `Use` 子串的扫描约束
- **原因**：HuxerUI 代码生成器对源码中出现 `Use` 子串的单元会执行 Composable 转换检查；若普通模块实现单元（`.cpp`）触发 `hcg`，`huxerui.rules` 不会将所属模块接口回写到该单元的 `imports`，导致编译失败。
- **处理**：在非 Composable 单元（`build.mcpp`、`src/session/`、`src/ssh/`、`src/transport/`、`src/cli/*.cpp`、`src/cli/cli.cppm`）中禁止出现区分大小写的 `Use` 子串（含注释与标识符）；需调用 `UseApplicationTaskScope()` 的 CLI 协程调度器隔离在独立接口单元 `src/cli/cli_task_runner.cppm`，并用 `AGENTS.md` 中的 `rg` 守卫持续检查。

## 5. `nlohmann.json` 在 C++23 模块下的结构化绑定限制
- **原因**：`import nlohmann.json;` 下对 `obj.items()` 使用 `for (const auto& [k, v] : obj.items())` 会触发 `get` 重载查找失败。
- **处理**：统一改用 `item.key()` 与 `item.value()`，并将 `nlohmann.json` 限制在实现单元内使用。

## 6. `huxerui.terminal` 模块生成开关、粘贴确认补丁与局部主题边界
- `Lib-Terminal` 由 `huxerui.rules` 根据公开头文件生成 `modules/terminal.cppm`，项目直接 `import huxerui.terminal;`。升级时应核对 Git 提交中的 SDK 约束，单看库版本号无法区分适配的 SDK。
- **补丁与主题注意**：`huxerui.terminal` 为本仓库单边依赖，通过 [mcpp.toml](../mcpp.toml) 挂载 [lib-terminal.patch](../patches/lib-terminal.patch) 为 `TerminalOptions` 扩展 `confirm_paste` 回调（接收待粘贴文本与接收修改后文本的提交回调），使多行粘贴确认接入可编辑多行等宽输入框与双语资源。此外在 `TerminalCanvasView` 局部隐藏 `focus_ring` 时必须使用完整的 `Theme { TerminalThemeDefinition(theme), ... }`，不可使用裸 `ProvideEnvironment(ThemeSpec, ...)`，否则 HuxerUI `FindThemeStyleValue` 遇到裸 `ThemeSpec` 边界会停止向上查找并令子树内的 `DialogStyle` / `MenuStyle` 回退为浅色默认值。

## 7. `compat.libssh2`（`compat.mbedtls` 后端）密钥算法支持边界
- **事实**：`compat.libssh2@1.11.1` 内置 `mbedtls` 加密后端编译期配置为 `LIBSSH2_RSA = 1`、`LIBSSH2_ECDSA = 1`、`LIBSSH2_ED25519 = 0`。
- **处理**：应用内密钥生成器生成 PEM `ECDSA P-256`（`ecdsa-sha2-nistp256`）密钥对与 OpenSSH `.pub` 文件，并提示用户使用 PEM 格式 RSA/ECDSA 私钥进行客户端认证。

## 8. Clang 23.1.6 模块下避免重复具象化跨 BMI 公共模板成员
- **现象**：当存在导入关系的两个模块同时具象化 `State<TextEditingValue>`（默认 `TextEditingValue::operator==`）或共享接口导出 `std::vector<std::uint64_t>` 等与测试框架重叠的模板特化时，Clang 23.1.6 在 LLVM IR 阶段可能触发 `ASTContext::mergeExtParameterInfo` 崩溃。
- **处理**：UI 面板模块之间保持平行解耦，通过根组件（`app.cppm`）回调打开弹窗（如 `on_open_keys`）；若子模块已导入具象化 `State<TextEditingValue>` 的模块，将其输入状态收敛在表单结构体字段内，跨模块数据集合优先使用具名业务结构体（如 `RemovedTabEntry`）而非裸整数 `vector`。

## 9. CI 打包 `libgtk-4.so.1`（4.16.13）在 KWin Wayland `zwp_linux_dmabuf_v1` v6 下段错误与 32 位 GIO 模块误加载
- **现象**：Linux `.rpm`/`.deb` 安装后在 KDE Wayland 下启动立即于 `gdk_wayland_display_query_registry+0x23c`（`dmabuf_feedback_tranche_done`）空指针解引用崩溃（`SIGSEGV at 0x8`），且加载 `/usr/lib/gio/modules/libdconfsettings.so` 报 `wrong ELF class: ELFCLASS32`。原因是 CI 工具链打包的 `libgtk-4.so.1` 绑定了 `zwp_linux_dmabuf_v1` v6，而 v6 协议废弃 `main_device` 后 KWin 未再下发该事件，导致 GTK 4.16.13 未初始化反馈状态。
- **处理**：
  - 在 [platform/linux/main.cpp](../platform/linux/main.cpp) 的 GUI 启动路径中调用 `g_set_prgname("paniterm")`（对齐桌面 `app_id`/`WM_CLASS` 图标），并通过 `HasBundledGtk()` 检测到邻近 `../lib/libgtk-4.so.1` 存在（即 `self-contained` 便携模式）且 `GDK_BACKEND` 未显式指定、`DISPLAY` 存在时默认设置 `GDK_BACKEND=x11,wayland`（规避捆绑 `libgtk-4.so.1` 崩溃，而 `--mode system` 使用宿主机系统 GTK4 时保留原生 Wayland），同时将未设置的 `GIO_MODULE_DIR` 指向首个存在的 64 位目录（`/usr/lib/x86_64-linux-gnu/gio/modules` 或 `/usr/lib64/gio/modules`）。
  - 在 [package_desktop.py](../.github/scripts/package_desktop.py) 的 `linux_runtime()` 对 `self-contained` 便携包捆绑的 `lib/**/*.so*` 执行 `strip --strip-debug` 剥离约 `34.82 MiB` DWARF 调试段并在 `refresh_metadata()` 自动重算 `mcpp-package.json` 校验和；而 [package_linux.py](../.github/scripts/package_linux.py) 构建的 `.deb`/`.rpm` 已采用 `mcpp --mode system` 并在 [build.mcpp](../build.mcpp) 声明宿主机包依赖（注：当前 `mcpp` 仍绑定 `xim-x-glibc 2.44`，故 `--mode system` 原生 `.deb`/`.rpm` 现阶段需宿主具备 `glibc >= 2.43` 与 `gtk4 >= 4.14`，后续待 `HuxerUI` 支持 `--sysroot path:/` 后向下兼容老发行版）。

## 10. `Lib-DeviceIO` 串口能力边界
- [mcpp.lock](../mcpp.lock) 锁定的上游提交已使用 `-DDEVICEIO_USB_BACKEND`，在引入 `libusb.h` 前定义 `NOMINMAX`，并为非 Android Linux 启用 `HAVE_CLOCK_GETTIME`，无需额外补丁。
- 串口通过 `huxerui.deviceio` 模块的 `EnumerateAsync()` 按端口名称匹配 `SerialPortId`，再调用 `OpenAsync(SerialPortId, SerialSettings)`，不能直接打开 `/dev/pts/*` 路径。`SerialSettings` 仅支持 1 或 2 个停止位，不支持软硬件流控。串口 UI 与 `ValidateSerialConfig` 遵循相同限制。

## 11. 图文下拉项的语义标签和宽度

- HuxerUI 0.9.5 的 `Select` 按选项根节点读取语义标签。只有内部的 `Text` 带有文案时，图文行在首次测量就可能抛出 `Select item requires a non-empty semantic label on its root View`，例如进入设置页时显示的字体下拉框
- [DropdownSelect](../src/ui/ui_kit.cppm) 同时在纯文字和图文选项的根节点设置 `Semantics{.label = option.label}`，并保留控件自身的 `Label`。修改选项模板后同时验证自动字体和已选字体

- HuxerUI 0.10.0 的 `Select` 将触发框宽度作为弹层最小宽度，图文行内的 `Grow` 会让行测出整个窗口的可用宽度。保留图标的布局优先级，让文字按内容测宽，超长时单行省略。

## 12. 页面过渡与共享元素的适用范围

- 在相同布局位置切换设置、密钥与会话页面时，匿名容器可能复用同一份 `UseSharedTransition` 状态。过渡期间两棵树并存，HuxerUI 会因重复挂载作用域而中止渲染
- [Workspace](../src/ui/app.cppm) 为工作区、主页正文和各页面分配稳定且不同的 `Key`。共享过渡用于导航栏宽度变化。HUI 0.9.5 的 `SharedBounds` 在内容重绘或参与节点被裁剪时可能跳过配对或提前终止
- Fluent 切页用 [PageMotion](../src/ui/fluent_motion.cppm) 记录正文在窗口中的范围，`UseSceneTransition` 将旧画面裁剪至该范围并在 195 ms 内淡出。新页面保持不透明，分段控件、导航和终端保持独立。验证时在动画中途刷新内容，检查旧画面的透明度仍在变化

## 13. Breeze 下自绘窗口的四角
- Breeze GTK 4 给 `window` 节点设置了矩形 `box-shadow`。只裁剪工作区会漏掉 GTK 背景、标题栏按钮和弹窗遮罩。[窗口圆角补丁](../patches/huxerui-gtk-corners.patch) 清除透明窗口的背景、边框和阴影，在 GTK 快照外层裁剪整个自绘窗口。最大化、全屏、贴边平铺或不支持合成时保留直角。
