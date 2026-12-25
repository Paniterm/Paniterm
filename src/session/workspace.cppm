export module paniterm.workspace;

import std;
import huxerui.terminal;
import paniterm.ssh;
import paniterm.transport;

namespace paniterm::session {

export using TabId = std::uint64_t;
export using PaneId = std::uint64_t;

export enum class SessionKind {
    Console,
    LocalShell,
    Ssh,
    Sftp,
    Serial,
    Telnet,
    RawTcp,
    TlsTcp,
    UnixSocket,
    Container,
    Wsl,
};

export struct SshSecretUsage {
    bool password = false;
    bool passphrase = false;
};

export struct RemovedTabEntry {
    TabId id = 0;
    std::function<void()> cancel_connect;
};

export struct RemovedSessions {
    std::vector<RemovedTabEntry> removed_tabs;
    std::vector<std::function<void()>> pane_cancels;
    std::vector<huxerui::terminal::TerminalSession> terminals;
    std::vector<std::shared_ptr<paniterm::ssh::SftpClient>> sftps;
    std::vector<std::shared_ptr<paniterm::ssh::SshTunnelManager>> tunnels;
    std::vector<std::shared_ptr<paniterm::ssh::SshSessionController>> controllers;
};

// 单个服务器或本地会话实例下的独立终端子页签状态
export struct TerminalPane {
    PaneId id = 0;
    std::string title;
    bool connecting = false;
    std::optional<huxerui::terminal::TerminalSession> terminal;
    std::uint64_t revision = 0;
    std::function<void()> cancel_connect;
    std::string error;

    void AttachTerminal(huxerui::terminal::TerminalSession session) {
        terminal = std::move(session);
        connecting = false;
        cancel_connect = {};
        error.clear();
        ++revision;
    }
};

export struct SessionTab {
    TabId id = 0;
    SessionKind kind = SessionKind::Console;
    std::string title;
    bool connecting = false;
    bool sftp_open = false;
    std::string saved_host_id;
    std::vector<std::string> ssh_jump_host_ids;
    std::string unresolved_jump_host_id;
    std::vector<SshSecretUsage> ssh_jump_secret_usage;
    bool ssh_used_password = false;
    bool ssh_used_passphrase = false;
    std::optional<paniterm::ssh::HostConfig> ssh_config;
    std::string default_remote_dir;
    std::optional<paniterm::transport::SerialConfig> serial_config;
    std::optional<paniterm::transport::TcpConfig> tcp_config;
    std::optional<paniterm::transport::UnixSocketConfig> unix_socket_config;
    std::optional<paniterm::transport::ContainerConfig> container_config;
    std::optional<paniterm::transport::WslConfig> wsl_config;
    std::vector<TerminalPane> panes;
    std::optional<PaneId> active_pane;
    PaneId next_pane_id = 1;
    std::uint64_t terminal_revision = 0;
    std::shared_ptr<paniterm::ssh::SftpClient> sftp;
    std::shared_ptr<paniterm::ssh::SshTunnelManager> tunnels;
    std::shared_ptr<paniterm::ssh::SshSessionController> ssh_controller;
    std::function<void()> cancel_connect;
    std::string error;
    std::string os_kind;
    std::string os_label;
    std::string kernel_version;
    std::string timezone;
    std::optional<double> uptime_seconds;
    std::string server_banner;
    std::string host_key_type;
    std::string host_key_fingerprint;
    std::string local_shell_path;
    std::optional<int> latency_ms;

    TerminalPane* FindPane(PaneId pane_id) {
        const auto it = std::ranges::find(panes, pane_id, &TerminalPane::id);
        return it == panes.end() ? nullptr : &*it;
    }

    const TerminalPane* FindPane(PaneId pane_id) const {
        const auto it = std::ranges::find(panes, pane_id, &TerminalPane::id);
        return it == panes.end() ? nullptr : &*it;
    }

    TerminalPane* ActivePane() {
        if (active_pane.has_value()) {
            if (auto* found = FindPane(*active_pane)) return found;
        }
        return panes.empty() ? nullptr : &panes.front();
    }

    const TerminalPane* ActivePane() const {
        if (active_pane.has_value()) {
            if (const auto* found = FindPane(*active_pane)) return found;
        }
        return panes.empty() ? nullptr : &panes.front();
    }

    const huxerui::terminal::TerminalSession* ActiveTerminal() const {
        const auto* pane = ActivePane();
        return (pane != nullptr && pane->terminal.has_value()) ? &*pane->terminal : nullptr;
    }

    PaneId AppendPane(std::string pane_title = {}, bool is_connecting = false) {
        const PaneId pane_id = next_pane_id++;
        panes.push_back(TerminalPane{
            .id = pane_id,
            .title = std::move(pane_title),
            .connecting = is_connecting,
        });
        active_pane = pane_id;
        return pane_id;
    }

    bool SelectPane(PaneId pane_id) {
        if (FindPane(pane_id) == nullptr) return false;
        active_pane = pane_id;
        return true;
    }

    std::optional<TerminalPane> RemovePane(PaneId pane_id) {
        const auto it = std::ranges::find(panes, pane_id, &TerminalPane::id);
        if (it == panes.end()) return std::nullopt;
        TerminalPane removed = std::move(*it);
        const auto next_it = panes.erase(it);
        if (active_pane == pane_id) {
            if (panes.empty()) {
                active_pane.reset();
            } else {
                active_pane = (next_it == panes.end()) ? panes.back().id : next_it->id;
            }
        }
        return removed;
    }

    bool CanOpenAdditionalPane() const noexcept {
        if (kind == SessionKind::Ssh) {
            return ssh_controller != nullptr && ssh_controller->IsSessionAlive();
        }
        if (kind == SessionKind::LocalShell || kind == SessionKind::Console ||
            kind == SessionKind::Container || kind == SessionKind::Wsl) {
            return !connecting;
        }
        return false;
    }

    void AttachTerminal(huxerui::terminal::TerminalSession session) {
        if (panes.empty()) {
            (void)AppendPane({}, false);
        }
        if (auto* pane = ActivePane()) {
            pane->AttachTerminal(std::move(session));
        }
        ++terminal_revision;
    }

    void CollectResources(RemovedSessions& out) {
        out.removed_tabs.push_back(RemovedTabEntry{
            .id = id,
            .cancel_connect = std::move(cancel_connect),
        });
        for (auto& pane : panes) {
            if (pane.cancel_connect) {
                out.pane_cancels.push_back(std::move(pane.cancel_connect));
            }
            if (pane.terminal) {
                out.terminals.push_back(std::move(*pane.terminal));
                pane.terminal.reset();
            }
        }
        panes.clear();
        active_pane.reset();
        if (sftp) out.sftps.push_back(std::move(sftp));
        if (tunnels) out.tunnels.push_back(std::move(tunnels));
        if (ssh_controller) out.controllers.push_back(std::move(ssh_controller));
    }
};

export struct WorkspaceTabs {
    std::vector<SessionTab> tabs;
    std::optional<TabId> active;
    TabId next_id = 1;

    TabId AppendTab(
        SessionKind kind,
        std::string title,
        bool connecting = false,
        std::optional<paniterm::ssh::HostConfig> ssh_config = std::nullopt,
        std::string default_remote_dir = {},
        std::optional<paniterm::transport::SerialConfig> serial_config = std::nullopt,
        std::optional<paniterm::transport::TcpConfig> tcp_config = std::nullopt,
        std::optional<paniterm::transport::UnixSocketConfig> unix_socket_config = std::nullopt,
        std::optional<paniterm::transport::ContainerConfig> container_config = std::nullopt,
        std::optional<paniterm::transport::WslConfig> wsl_config = std::nullopt) {
        const TabId id = next_id++;
        tabs.push_back(SessionTab{
            .id = id,
            .kind = kind,
            .title = std::move(title),
            .connecting = connecting,
            .ssh_config = std::move(ssh_config),
            .default_remote_dir = std::move(default_remote_dir),
            .serial_config = std::move(serial_config),
            .tcp_config = std::move(tcp_config),
            .unix_socket_config = std::move(unix_socket_config),
            .container_config = std::move(container_config),
            .wsl_config = std::move(wsl_config),
        });
        active = id;
        return id;
    }

    SessionTab* Find(TabId id) {
        const auto it = std::ranges::find(tabs, id, &SessionTab::id);
        return it == tabs.end() ? nullptr : &*it;
    }

    const SessionTab* Find(TabId id) const {
        const auto it = std::ranges::find(tabs, id, &SessionTab::id);
        return it == tabs.end() ? nullptr : &*it;
    }

    const SessionTab* ActiveTab() const {
        if (!active.has_value()) return nullptr;
        return Find(*active);
    }

    std::optional<std::size_t> IndexOf(TabId id) const {
        for (std::size_t i = 0; i < tabs.size(); ++i) {
            if (tabs[i].id == id) return i;
        }
        return std::nullopt;
    }

    bool SelectNextTab() {
        if (tabs.size() <= 1 || !active.has_value()) return false;
        const auto idx = IndexOf(*active);
        if (!idx.has_value()) return false;
        active = tabs[(*idx + 1) % tabs.size()].id;
        return true;
    }

    bool SelectPrevTab() {
        if (tabs.size() <= 1 || !active.has_value()) return false;
        const auto idx = IndexOf(*active);
        if (!idx.has_value()) return false;
        active = tabs[(*idx + tabs.size() - 1) % tabs.size()].id;
        return true;
    }

    bool SelectTabByIndex(std::size_t index) {
        if (index >= tabs.size()) return false;
        active = tabs[index].id;
        return true;
    }

    bool MoveTab(TabId id, int delta) {
        const auto idx = IndexOf(id);
        if (!idx.has_value() || delta == 0) return false;
        const std::ptrdiff_t target = static_cast<std::ptrdiff_t>(*idx) + delta;
        if (target < 0 || target >= static_cast<std::size_t>(tabs.size())) return false;
        std::swap(tabs[*idx], tabs[static_cast<std::size_t>(target)]);
        return true;
    }

    RemovedSessions RemoveTab(TabId id) {
        RemovedSessions removed;
        const auto it = std::ranges::find(tabs, id, &SessionTab::id);
        if (it == tabs.end()) return removed;
        it->CollectResources(removed);
        const auto next_it = tabs.erase(it);
        if (active == id) {
            if (tabs.empty()) {
                active.reset();
            } else {
                active = (next_it == tabs.end()) ? tabs.back().id : next_it->id;
            }
        }
        return removed;
    }

    RemovedSessions RemoveOtherTabs(TabId keep_id) {
        RemovedSessions closed;
        if (!Find(keep_id)) return closed;
        std::vector<SessionTab> kept;
        for (auto& tab : tabs) {
            if (tab.id == keep_id) {
                kept.push_back(std::move(tab));
            } else {
                tab.CollectResources(closed);
            }
        }
        tabs = std::move(kept);
        active = keep_id;
        return closed;
    }

    RemovedSessions RemoveTabsToRight(TabId pivot_id) {
        RemovedSessions closed;
        const auto idx = IndexOf(pivot_id);
        if (!idx.has_value() || *idx + 1 >= tabs.size()) return closed;
        bool active_removed = false;
        for (std::size_t i = *idx + 1; i < tabs.size(); ++i) {
            if (active == tabs[i].id) active_removed = true;
            tabs[i].CollectResources(closed);
        }
        tabs.erase(tabs.begin() + static_cast<std::ptrdiff_t>(*idx + 1), tabs.end());
        if (active_removed) {
            active = pivot_id;
        }
        return closed;
    }
};

// 归一化多行粘贴编辑文本：将 CRLF 与孤立 CR 统一转换为 LF，并过滤除 LF 与 TAB 外的控制字符
export std::string NormalizePasteEditorText(std::string_view raw) {
    std::string normalized;
    normalized.reserve(raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const unsigned char byte = static_cast<unsigned char>(raw[i]);
        if (byte == '\r') {
            if (i + 1 < raw.size() && raw[i + 1] == '\n') {
                ++i;
            }
            normalized.push_back('\n');
            continue;
        }
        if ((byte < 0x20U && byte != '\n' && byte != '\t') || byte == 0x7FU) {
            continue;
        }
        normalized.push_back(static_cast<char>(byte));
    }
    return normalized;
}

export inline constexpr std::string_view kSftpParentRowKey = "..";

// 管理 SFTP 文件列表的单选、Ctrl 多选、Shift 区间连选、Ctrl+A 全选与右键菜单选中集语义
export struct SftpSelectionModel {
    std::unordered_set<std::string> selected;
    std::string anchor;

    bool IsSelected(std::string_view path) const {
        return selected.contains(std::string(path));
    }

    bool IsParentSelected() const {
        return selected.size() == 1 && selected.contains(std::string(kSftpParentRowKey));
    }

    std::size_t RealSelectedCount() const noexcept {
        std::size_t count = selected.size();
        if (selected.contains(std::string(kSftpParentRowKey))) {
            --count;
        }
        return count;
    }

    void Clear() {
        selected.clear();
        anchor.clear();
    }

    void SelectParent() {
        selected.clear();
        selected.insert(std::string(kSftpParentRowKey));
        anchor.clear();
    }

    void ClickEntry(
        std::string_view path,
        bool toggle_multi,
        bool range_select,
        std::span<const std::string> visible_paths) {
        if (path == kSftpParentRowKey) {
            SelectParent();
            return;
        }
        selected.erase(std::string(kSftpParentRowKey));

        if (range_select && !anchor.empty()) {
            std::optional<std::size_t> anchor_idx;
            std::optional<std::size_t> target_idx;
            for (std::size_t i = 0; i < visible_paths.size(); ++i) {
                if (visible_paths[i] == anchor) {
                    anchor_idx = i;
                }
                if (visible_paths[i] == path) {
                    target_idx = i;
                }
            }
            if (anchor_idx.has_value() && target_idx.has_value()) {
                if (!toggle_multi) {
                    selected.clear();
                }
                const std::size_t lo = std::min(*anchor_idx, *target_idx);
                const std::size_t hi = std::max(*anchor_idx, *target_idx);
                for (std::size_t i = lo; i <= hi; ++i) {
                    selected.insert(visible_paths[i]);
                }
                return;
            }
        }

        const std::string key(path);
        if (toggle_multi) {
            if (selected.contains(key)) {
                selected.erase(key);
            } else {
                selected.insert(key);
            }
            anchor = key;
            return;
        }

        selected.clear();
        selected.insert(key);
        anchor = key;
    }

    void SelectAll(std::span<const std::string> visible_paths) {
        selected.clear();
        for (const auto& p : visible_paths) {
            if (p != kSftpParentRowKey) {
                selected.insert(p);
            }
        }
        if (visible_paths.empty()) {
            anchor.clear();
        } else if (anchor.empty() || !selected.contains(anchor)) {
            anchor = visible_paths.front();
        }
    }

    // 右键某一项时：若目标已在选中集中则保留全部已选项供批量操作，否则将选中集切换为该单项
    void PrepareContextMenu(std::string_view target_path) {
        if (target_path == kSftpParentRowKey) {
            SelectParent();
            return;
        }
        if (IsSelected(target_path)) {
            selected.erase(std::string(kSftpParentRowKey));
            return;
        }
        selected.clear();
        selected.insert(std::string(target_path));
        anchor = std::string(target_path);
    }

    void PruneTo(std::span<const std::string> existing_paths) {
        if (IsParentSelected()) {
            return;
        }
        std::unordered_set<std::string_view> alive(existing_paths.begin(), existing_paths.end());
        std::erase_if(selected, [&alive](const std::string& item) {
            return !alive.contains(item);
        });
        if (!anchor.empty() && !alive.contains(anchor)) {
            anchor.clear();
        }
    }
};

export inline constexpr std::uint64_t kMaxSftpTextOpenBytes = 2ULL * 1024ULL * 1024ULL;

export enum class SftpFileOpenReject {
    None,
    BlacklistedName,
    TooLarge,
    BinaryContent,
    InvalidTextEncoding,
};

export struct DecodedSftpText {
    std::string text;
    bool has_utf8_bom = false;
    bool has_crlf = false;
};

namespace detail_sftp_open {

char AsciiLowerChar(char ch) noexcept {
    if (ch >= 'A' && ch <= 'Z') {
        return static_cast<char>(ch - 'A' + 'a');
    }
    return ch;
}

std::string ToAsciiLower(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (const char ch : input) {
        out.push_back(AsciiLowerChar(ch));
    }
    return out;
}

bool IsDigitsOnly(std::string_view sv) noexcept {
    if (sv.empty()) {
        return false;
    }
    for (const char ch : sv) {
        if (ch < '0' || ch > '9') {
            return false;
        }
    }
    return true;
}

// 匹配类似 libfoo.so.1 或 libfoo.so.1.2.3 的版本化动态库文件名
bool IsVersionedSharedObject(std::string_view lower_name) noexcept {
    std::size_t pos = lower_name.find(".so.");
    while (pos != std::string_view::npos) {
        const std::string_view rest = lower_name.substr(pos + 4U);
        if (!rest.empty()) {
            bool valid = true;
            bool has_digit = false;
            for (const char ch : rest) {
                if (ch >= '0' && ch <= '9') {
                    has_digit = true;
                } else if (ch != '.') {
                    valid = false;
                    break;
                }
            }
            if (valid && has_digit) {
                return true;
            }
        }
        pos = lower_name.find(".so.", pos + 1U);
    }
    return false;
}

bool IsBlacklistedBinaryFilename(std::string_view filename) {
    const std::size_t slash = filename.find_last_of("/\\");
    const std::string_view base = slash == std::string_view::npos ? filename : filename.substr(slash + 1U);
    if (base.empty()) {
        return true;
    }

    const std::string lower = ToAsciiLower(base);
    if (lower == ".ds_store" || lower == "thumbs.db") {
        return true;
    }
    if (lower.starts_with("core.") && IsDigitsOnly(std::string_view(lower).substr(5U))) {
        return true;
    }
    if (IsVersionedSharedObject(lower)) {
        return true;
    }

    const std::size_t dot = lower.rfind('.');
    if (dot == std::string::npos || dot == 0U || dot + 1U >= lower.size()) {
        return false;
    }
    const std::string_view ext = std::string_view(lower).substr(dot);

    static constexpr auto kBlacklistedExts = std::to_array<std::string_view>({
        // 可执行程序、动态库、静态库与编译产物
        ".exe", ".msi", ".com", ".scr", ".dll", ".sys", ".drv", ".ocx", ".pdb", ".ilk",
        ".so", ".dylib", ".bundle", ".a", ".la", ".lib", ".o", ".obj", ".ko", ".elf",
        ".bin", ".out", ".app", ".deb", ".rpm", ".apk", ".ipa", ".snap", ".flatpak", ".appimage",
        ".wasm", ".pyc", ".pyo", ".pyd", ".class", ".jar", ".war", ".ear", ".beam", ".rlib",
        ".rmeta", ".pch", ".gch", ".bmi", ".pcm",
        // 压缩包与磁盘镜像
        ".zip", ".tar", ".gz", ".tgz", ".bz2", ".tbz", ".tbz2", ".xz", ".txz", ".zst",
        ".tzst", ".lz", ".lz4", ".lzma", ".7z", ".rar", ".cab", ".ar", ".cpio",
        ".iso", ".img", ".qcow2", ".vmdk", ".vdi", ".vhd", ".vhdx", ".dmg", ".pkg",
        // 图像、音视频与字体文件
        ".png", ".jpg", ".jpeg", ".gif", ".webp", ".bmp", ".ico", ".icns", ".tif", ".tiff",
        ".avif", ".heic", ".psd", ".ai",
        ".mp3", ".wav", ".flac", ".ogg", ".oga", ".opus", ".m4a", ".aac", ".wma",
        ".mp4", ".mkv", ".avi", ".mov", ".webm", ".flv", ".wmv", ".m4v",
        ".ttf", ".otf", ".ttc", ".woff", ".woff2", ".eot",
        // 二进制办公文档、数据库、证书密钥库与模型权重
        ".pdf", ".doc", ".docx", ".xls", ".xlsx", ".ppt", ".pptx", ".odt", ".ods", ".odp",
        ".db", ".sqlite", ".sqlite3", ".mdb", ".accdb", ".parquet", ".onnx", ".safetensors", ".gguf",
        ".npy", ".npz", ".pt", ".pth", ".h5", ".hdf5", ".pkl", ".pickle", ".pfx", ".p12",
    });

    for (const std::string_view blocked : kBlacklistedExts) {
        if (ext == blocked) {
            return true;
        }
    }
    return false;
}

bool StartsWithBytes(std::span<const std::byte> data, std::initializer_list<std::uint8_t> magic) noexcept {
    if (data.size() < magic.size()) {
        return false;
    }
    std::size_t idx = 0;
    for (const std::uint8_t b : magic) {
        if (std::to_integer<std::uint8_t>(data[idx]) != b) {
            return false;
        }
        ++idx;
    }
    return true;
}

// 识别无扩展名的 ELF / Mach-O / WebAssembly / 压缩归档等二进制魔数头
bool HasBinaryMagicHeader(std::span<const std::byte> bytes) noexcept {
    if (StartsWithBytes(bytes, {0x7FU, 0x45U, 0x4CU, 0x46U})) {
        return true; // ELF
    }
    if (StartsWithBytes(bytes, {0xFEU, 0xEDU, 0xFAU, 0xCEU}) ||
        StartsWithBytes(bytes, {0xFEU, 0xEDU, 0xFAU, 0xCFU}) ||
        StartsWithBytes(bytes, {0xCEU, 0xFAU, 0xEDU, 0xFEU}) ||
        StartsWithBytes(bytes, {0xCFU, 0xFAU, 0xEDU, 0xFEU}) ||
        StartsWithBytes(bytes, {0xCAU, 0xFEU, 0xBAU, 0xBEU})) {
        return true; // Mach-O / Java class
    }
    if (StartsWithBytes(bytes, {0x00U, 0x61U, 0x73U, 0x6DU})) {
        return true; // WebAssembly
    }
    if (StartsWithBytes(bytes, {0x89U, 0x50U, 0x4EU, 0x47U, 0x0DU, 0x0AU, 0x1AU, 0x0AU}) ||
        StartsWithBytes(bytes, {0x25U, 0x50U, 0x44U, 0x46U, 0x2DU}) ||
        StartsWithBytes(bytes, {0x50U, 0x4BU, 0x03U, 0x04U}) ||
        StartsWithBytes(bytes, {0x1FU, 0x8BU}) ||
        StartsWithBytes(bytes, {0xFDU, 0x37U, 0x7AU, 0x58U, 0x5AU, 0x00U}) ||
        StartsWithBytes(bytes, {0x28U, 0xB5U, 0x2FU, 0xFDU}) ||
        StartsWithBytes(bytes, {0x37U, 0x7AU, 0xBCU, 0xAFU, 0x27U, 0x1CU}) ||
        StartsWithBytes(bytes, {0x52U, 0x61U, 0x72U, 0x21U, 0x1AU, 0x07U})) {
        return true; // PNG / PDF / ZIP / GZIP / XZ / ZSTD / 7Z / RAR
    }
    if (StartsWithBytes(bytes, {0xFFU, 0xFEU}) || StartsWithBytes(bytes, {0xFEU, 0xFFU})) {
        return true; // UTF-16 BOM 二进制流
    }
    return false;
}

// 按 RFC 3629 校验完整 UTF-8 字节序列，拒绝过长编码、UTF-16 代理项及超界码位
bool IsValidUtf8Bytes(std::span<const std::byte> bytes) noexcept {
    std::size_t i = 0;
    const std::size_t n = bytes.size();
    while (i < n) {
        const std::uint8_t b0 = std::to_integer<std::uint8_t>(bytes[i]);
        if (b0 < 0x80U) {
            ++i;
            continue;
        }
        if (b0 >= 0xC2U && b0 <= 0xDFU) {
            if (i + 1U >= n) {
                return false;
            }
            const std::uint8_t b1 = std::to_integer<std::uint8_t>(bytes[i + 1U]);
            if (b1 < 0x80U || b1 > 0xBFU) {
                return false;
            }
            i += 2U;
            continue;
        }
        if (b0 >= 0xE0U && b0 <= 0xEFU) {
            if (i + 2U >= n) {
                return false;
            }
            const std::uint8_t b1 = std::to_integer<std::uint8_t>(bytes[i + 1U]);
            const std::uint8_t b2 = std::to_integer<std::uint8_t>(bytes[i + 2U]);
            if (b2 < 0x80U || b2 > 0xBFU) {
                return false;
            }
            if (b0 == 0xE0U) {
                if (b1 < 0xA0U || b1 > 0xBFU) {
                    return false;
                }
            } else if (b0 == 0xEDU) {
                if (b1 < 0x80U || b1 > 0x9FU) {
                    return false;
                }
            } else {
                if (b1 < 0x80U || b1 > 0xBFU) {
                    return false;
                }
            }
            i += 3U;
            continue;
        }
        if (b0 >= 0xF0U && b0 <= 0xF4U) {
            if (i + 3U >= n) {
                return false;
            }
            const std::uint8_t b1 = std::to_integer<std::uint8_t>(bytes[i + 1U]);
            const std::uint8_t b2 = std::to_integer<std::uint8_t>(bytes[i + 2U]);
            const std::uint8_t b3 = std::to_integer<std::uint8_t>(bytes[i + 3U]);
            if (b2 < 0x80U || b2 > 0xBFU || b3 < 0x80U || b3 > 0xBFU) {
                return false;
            }
            if (b0 == 0xF0U) {
                if (b1 < 0x90U || b1 > 0xBFU) {
                    return false;
                }
            } else if (b0 == 0xF4U) {
                if (b1 < 0x80U || b1 > 0x8FU) {
                    return false;
                }
            } else {
                if (b1 < 0x80U || b1 > 0xBFU) {
                    return false;
                }
            }
            i += 4U;
            continue;
        }
        return false;
    }
    return true;
}

} // namespace detail_sftp_open

// 下载前黑名单与体积预检：拦截二进制扩展名与超大文件，避免无谓的远端传输
export SftpFileOpenReject CheckSftpTextOpenPrecheck(
    std::string_view filename,
    std::uint64_t file_size,
    std::uint64_t max_bytes = kMaxSftpTextOpenBytes) {
    if (detail_sftp_open::IsBlacklistedBinaryFilename(filename)) {
        return SftpFileOpenReject::BlacklistedName;
    }
    if (file_size > max_bytes) {
        return SftpFileOpenReject::TooLarge;
    }
    return SftpFileOpenReject::None;
}

// 下载后字节级内容校验：拦截无扩展名的二进制可执行程序（ELF/PE/Mach-O）、含 NUL/控制字节的二进制流及非 UTF-8 编码
export SftpFileOpenReject CheckSftpTextOpenContent(std::span<const std::byte> bytes) {
    if (bytes.empty()) {
        return SftpFileOpenReject::None;
    }
    if (detail_sftp_open::HasBinaryMagicHeader(bytes)) {
        return SftpFileOpenReject::BinaryContent;
    }

    std::span<const std::byte> body = bytes;
    if (detail_sftp_open::StartsWithBytes(body, {0xEFU, 0xBBU, 0xBFU})) {
        body = body.subspan(3U);
    }

    for (const std::byte raw : body) {
        const std::uint8_t ch = std::to_integer<std::uint8_t>(raw);
        if (ch == 0x00U) {
            return SftpFileOpenReject::BinaryContent;
        }
        if (ch < 0x20U &&
            ch != 0x09U && // \t
            ch != 0x0AU && // \n
            ch != 0x0DU && // \r
            ch != 0x0CU && // \f
            ch != 0x08U && // \b
            ch != 0x1BU) { // ESC (ANSI 日志)
            return SftpFileOpenReject::BinaryContent;
        }
    }

    if (!detail_sftp_open::IsValidUtf8Bytes(body)) {
        return SftpFileOpenReject::InvalidTextEncoding;
    }
    return SftpFileOpenReject::None;
}

// 将已通过校验的 UTF-8 字节流解码为编辑器文本（剥离 BOM 并将 CRLF/CR 归一化为 LF，同时记录原始格式供保存还原）
export DecodedSftpText DecodeSftpTextContent(std::span<const std::byte> bytes) {
    DecodedSftpText out;
    std::span<const std::byte> body = bytes;
    if (detail_sftp_open::StartsWithBytes(body, {0xEFU, 0xBBU, 0xBFU})) {
        out.has_utf8_bom = true;
        body = body.subspan(3U);
    }

    std::size_t lf_only = 0;
    std::size_t crlf_count = 0;
    out.text.reserve(body.size());
    for (std::size_t i = 0; i < body.size(); ++i) {
        const char ch = static_cast<char>(std::to_integer<std::uint8_t>(body[i]));
        if (ch == '\r') {
            if (i + 1U < body.size() &&
                static_cast<char>(std::to_integer<std::uint8_t>(body[i + 1U])) == '\n') {
                ++crlf_count;
                ++i;
            }
            out.text.push_back('\n');
        } else {
            if (ch == '\n') {
                ++lf_only;
            }
            out.text.push_back(ch);
        }
    }
    out.has_crlf = crlf_count > 0U && lf_only == 0U;
    return out;
}

// 将编辑器文本按原始文件的 BOM 与换行风格重新编码为待上传的 UTF-8 字节串
export std::string EncodeSftpTextContent(
    std::string_view editor_text,
    bool has_utf8_bom,
    bool has_crlf) {
    std::string encoded;
    encoded.reserve(editor_text.size() + (has_utf8_bom ? 3U : 0U) + (has_crlf ? 32U : 0U));
    if (has_utf8_bom) {
        encoded.append("\xEF\xBB\xBF", 3U);
    }
    for (std::size_t i = 0; i < editor_text.size(); ++i) {
        const char ch = editor_text[i];
        if (ch == '\r') {
            if (i + 1U < editor_text.size() && editor_text[i + 1U] == '\n') {
                ++i;
            }
            if (has_crlf) {
                encoded.append("\r\n", 2U);
            } else {
                encoded.push_back('\n');
            }
        } else if (ch == '\n') {
            if (has_crlf) {
                encoded.append("\r\n", 2U);
            } else {
                encoded.push_back('\n');
            }
        } else {
            encoded.push_back(ch);
        }
    }
    return encoded;
}

} // namespace paniterm::session
