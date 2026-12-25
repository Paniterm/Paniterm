import std;
import mcpplibs.mtest;
import paniterm.ssh;
import paniterm.transport;
import paniterm.workspace;

using namespace mcpplibs::mtest;
namespace ps = paniterm::session;
namespace pssh = paniterm::ssh;
namespace pt = paniterm::transport;

UTest workspace_tab_lifecycle{"WorkspaceTabs append, switch active, and remove correctly", [] {
    ps::WorkspaceTabs ws;
    const auto first = ws.AppendTab(ps::SessionKind::Console, "Console 1");
    const auto second = ws.AppendTab(
        ps::SessionKind::Ssh, "alice@host", true, pssh::HostConfig{.host = "host", .username = "alice"});
    expect(ws.active == second);
    expect(ws.ActiveTab() != nullptr);
    expect(eq(ws.ActiveTab()->title, std::string("alice@host")));
    expect(ws.ActiveTab()->ssh_config.has_value());

    (void)ws.RemoveTab(second);
    expect(ws.active == first);
    expect(eq(ws.tabs.size(), std::size_t{1}));

    (void)ws.RemoveTab(first);
    expect(!ws.active.has_value());
    expect(ws.tabs.empty());
}};

UTest workspace_tab_navigation_and_reorder{"WorkspaceTabs cycles, indexes, and moves tabs with bounds", [] {
    ps::WorkspaceTabs ws;
    const auto t1 = ws.AppendTab(ps::SessionKind::Console, "T1");
    const auto t2 = ws.AppendTab(ps::SessionKind::LocalShell, "T2");
    const auto t3 = ws.AppendTab(ps::SessionKind::Ssh, "T3");
    expect(ws.active == t3);

    expect(ws.SelectNextTab());
    expect(ws.active == t1);
    expect(ws.SelectPrevTab());
    expect(ws.active == t3);

    expect(ws.SelectTabByIndex(1));
    expect(ws.active == t2);
    expect(!ws.SelectTabByIndex(9));
    expect(ws.active == t2);

    expect(!ws.MoveTab(t1, -1));
    expect(!ws.MoveTab(t3, 1));
    expect(ws.MoveTab(t1, 1));
    expect(ws.IndexOf(t1) == std::size_t{1});
    expect(ws.IndexOf(t2) == std::size_t{0});
}};

UTest workspace_tab_bulk_close{"WorkspaceTabs closes other tabs and tabs to right cleanly", [] {
    ps::WorkspaceTabs ws;
    const auto t1 = ws.AppendTab(ps::SessionKind::Console, "T1");
    const auto t2 = ws.AppendTab(ps::SessionKind::LocalShell, "T2");
    const auto t3 = ws.AppendTab(ps::SessionKind::Ssh, "T3");
    const auto t4 = ws.AppendTab(ps::SessionKind::Ssh, "T4");
    expect(ws.active == t4);

    (void)ws.RemoveTabsToRight(t2);
    expect(eq(ws.tabs.size(), std::size_t{2}));
    expect(ws.active == t2);
    expect(ws.Find(t3) == nullptr);
    expect(ws.Find(t4) == nullptr);

    (void)ws.RemoveOtherTabs(t1);
    expect(eq(ws.tabs.size(), std::size_t{1}));
    expect(ws.active == t1);
    expect(ws.Find(t2) == nullptr);
}};

UTest workspace_serial_tab{"WorkspaceTabs tracks Serial session config cleanly", [] {
    ps::WorkspaceTabs ws;
    const auto sid = ws.AppendTab(
        ps::SessionKind::Serial,
        "/dev/ttyUSB0",
        true,
        std::nullopt,
        {},
        pt::SerialConfig{.port_name = "/dev/ttyUSB0", .baud_rate = 9600});
    expect(ws.ActiveTab() != nullptr);
    expect(ws.ActiveTab()->kind == ps::SessionKind::Serial);
    expect(ws.ActiveTab()->serial_config.has_value());
    expect(eq(ws.ActiveTab()->serial_config->baud_rate, std::uint32_t{9600}));
    (void)ws.RemoveTab(sid);
    expect(ws.tabs.empty());
}};

UTest workspace_tcp_tabs{"WorkspaceTabs tracks Telnet, RawTcp, and TlsTcp session configs", [] {
    ps::WorkspaceTabs ws;
    const auto tid = ws.AppendTab(
        ps::SessionKind::Telnet,
        "sw:23",
        true,
        std::nullopt,
        {},
        std::nullopt,
        pt::TcpConfig{.host = "sw", .port = 23, .mode = pt::TcpMode::Telnet});
    expect(ws.ActiveTab() != nullptr);
    expect(ws.ActiveTab()->kind == ps::SessionKind::Telnet);
    expect(ws.ActiveTab()->tcp_config.has_value());
    expect(eq(ws.ActiveTab()->tcp_config->port, std::uint16_t{23}));
    (void)ws.RemoveTab(tid);
    expect(ws.tabs.empty());
}};

UTest workspace_local_extensions{"WorkspaceTabs tracks UnixSocket, Container, and Wsl configs", [] {
    ps::WorkspaceTabs ws;
    const auto u_id = ws.AppendTab(
        ps::SessionKind::UnixSocket,
        "/tmp/demo.sock",
        true,
        std::nullopt,
        {},
        std::nullopt,
        std::nullopt,
        pt::UnixSocketConfig{.socket_path = "/tmp/demo.sock"});
    const auto c_id = ws.AppendTab(
        ps::SessionKind::Container,
        "redis",
        true,
        std::nullopt,
        {},
        std::nullopt,
        std::nullopt,
        std::nullopt,
        pt::ContainerConfig{.runtime = pt::ContainerRuntime::Docker, .container_name = "redis"});
    const auto w_id = ws.AppendTab(
        ps::SessionKind::Wsl,
        "WSL:Ubuntu",
        true,
        std::nullopt,
        {},
        std::nullopt,
        std::nullopt,
        std::nullopt,
        std::nullopt,
        pt::WslConfig{.distro = "Ubuntu", .login_account = "dev"});

    expect(ws.Find(u_id)->unix_socket_config.has_value());
    expect(ws.Find(c_id)->container_config.has_value());
    expect(ws.Find(w_id)->wsl_config.has_value());
    expect(eq(ws.ActiveTab()->id, w_id));

    const auto sftp_id = ws.AppendTab(
        ps::SessionKind::Sftp,
        "sftp@files",
        true,
        paniterm::ssh::HostConfig{.host = "files", .username = "sftp", .open_terminal_channel = false},
        "/var/data");
    expect(ws.Find(sftp_id)->kind == ps::SessionKind::Sftp);
    expect(ws.Find(sftp_id)->ssh_config.has_value());
    expect(!ws.Find(sftp_id)->ssh_config->open_terminal_channel);
    expect(eq(ws.ActiveTab()->id, sftp_id));
    expect(eq(ws.Find(w_id)->terminal_revision, std::uint64_t{0}));
}};

UTest workspace_cancel_hooks_on_removal{"WorkspaceTabs carries cancel callbacks and tab IDs in RemovedSessions", [] {
    ps::WorkspaceTabs ws;
    int cancelled = 0;
    const auto t1 = ws.AppendTab(ps::SessionKind::Ssh, "t1", true);
    const auto t2 = ws.AppendTab(ps::SessionKind::Ssh, "t2", true);
    const auto t3 = ws.AppendTab(ps::SessionKind::Ssh, "t3", true);
    ws.Find(t1)->cancel_connect = [&] { ++cancelled; };
    ws.Find(t2)->cancel_connect = [&] { ++cancelled; };
    ws.Find(t3)->cancel_connect = [&] { ++cancelled; };

    const auto r1 = ws.RemoveTab(t2);
    expect(eq(r1.removed_tabs.size(), std::size_t{1}));
    expect(eq(r1.removed_tabs[0].id, t2));
    if (r1.removed_tabs[0].cancel_connect) r1.removed_tabs[0].cancel_connect();
    expect(eq(cancelled, 1));

    const auto r2 = ws.RemoveOtherTabs(t1);
    expect(eq(r2.removed_tabs.size(), std::size_t{1}));
    expect(eq(r2.removed_tabs[0].id, t3));
    if (r2.removed_tabs[0].cancel_connect) r2.removed_tabs[0].cancel_connect();
    expect(eq(cancelled, 2));

    const auto t4 = ws.AppendTab(ps::SessionKind::Ssh, "t4", true);
    const auto t5 = ws.AppendTab(ps::SessionKind::Ssh, "t5", true);
    ws.Find(t4)->cancel_connect = [&] { ++cancelled; };
    ws.Find(t5)->cancel_connect = [&] { ++cancelled; };
    const auto r3 = ws.RemoveTabsToRight(t1);
    expect(eq(r3.removed_tabs.size(), std::size_t{2}));
    for (const auto& entry : r3.removed_tabs) {
        if (entry.cancel_connect) entry.cancel_connect();
    }
    expect(eq(cancelled, 4));
}};

UTest workspace_multi_pane_lifecycle{
    "SessionTab manages multiple terminal panes and collects pane cancel hooks on tab removal", [] {
        ps::WorkspaceTabs ws;
        const auto id = ws.AppendTab(ps::SessionKind::LocalShell, "fish", false);
        auto* tab = ws.Find(id);
        expect(tab != nullptr);
        expect(tab->CanOpenAdditionalPane());

        const auto p1 = tab->AppendPane({}, false);
        const auto p2 = tab->AppendPane({}, true);
        const auto p3 = tab->AppendPane("logs", true);
        expect(eq(tab->panes.size(), std::size_t{3}));
        expect(tab->ActivePane() != nullptr);
        expect(eq(tab->ActivePane()->id, p3));
        expect(eq(tab->ActivePane()->title, std::string("logs")));

        expect(tab->SelectPane(p1));
        expect(eq(tab->ActivePane()->id, p1));
        expect(!tab->SelectPane(999));

        int pane_cancelled = 0;
        tab->FindPane(p2)->cancel_connect = [&] { ++pane_cancelled; };
        tab->FindPane(p3)->cancel_connect = [&] { ++pane_cancelled; };

        auto removed_p2 = tab->RemovePane(p2);
        expect(removed_p2.has_value());
        expect(eq(removed_p2->id, p2));
        if (removed_p2->cancel_connect) removed_p2->cancel_connect();
        expect(eq(pane_cancelled, 1));
        expect(eq(tab->panes.size(), std::size_t{2}));
        expect(eq(tab->ActivePane()->id, p1));

        // 选中尾页签后移除它，应自动回退激活前一个子页签
        expect(tab->SelectPane(p3));
        const auto removed_tab = ws.RemoveTab(id);
        expect(eq(removed_tab.removed_tabs.size(), std::size_t{1}));
        expect(eq(removed_tab.pane_cancels.size(), std::size_t{1}));
        removed_tab.pane_cancels[0]();
        expect(eq(pane_cancelled, 2));

        // 独占 1:1 传输（串口）与未认证控制器 SSH 不允许直接新建子终端
        const auto serial_id = ws.AppendTab(ps::SessionKind::Serial, "/dev/ttyUSB0", false);
        expect(!ws.Find(serial_id)->CanOpenAdditionalPane());
        const auto ssh_id = ws.AppendTab(ps::SessionKind::Ssh, "prod", false);
        expect(!ws.Find(ssh_id)->CanOpenAdditionalPane());
    }};

UTest paste_editor_normalization{
    "NormalizePasteEditorText normalizes CRLF/CR, preserves trailing newline, and strips control bytes", [] {
        expect(eq(ps::NormalizePasteEditorText("echo 1\r\necho 2\r\n"), std::string("echo 1\necho 2\n")));
        expect(eq(ps::NormalizePasteEditorText("echo 1\r\necho 2"), std::string("echo 1\necho 2")));
        expect(eq(ps::NormalizePasteEditorText("lineA\rlineB"), std::string("lineA\nlineB")));
        expect(eq(ps::NormalizePasteEditorText("a\tb\x07\x7f\nc"), std::string("a\tb\nc")));
        expect(eq(ps::NormalizePasteEditorText("\n"), std::string("\n")));
    }};

UTest sftp_selection_file_manager_semantics{
    "SftpSelectionModel handles single, Ctrl-toggle, Shift-range, Ctrl+A, and right-click selection", [] {
        const std::vector<std::string> items{
            "/home/dir_a",
            "/home/dir_b",
            "/home/file_1.txt",
            "/home/file_2.txt",
        };
        ps::SftpSelectionModel sel;

        // 单击仅选中当前项，单击上级目录仅选中 .. 且不混入真实条目
        sel.SelectParent();
        expect(sel.IsParentSelected());
        expect(eq(sel.RealSelectedCount(), std::size_t{0}));

        sel.ClickEntry(items[0], false, false, items);
        expect(!sel.IsParentSelected());
        expect(eq(sel.RealSelectedCount(), std::size_t{1}));
        expect(sel.IsSelected(items[0]));

        // Ctrl+单击叠加并支持反选切换
        sel.ClickEntry(items[2], true, false, items);
        expect(eq(sel.RealSelectedCount(), std::size_t{2}));
        expect(sel.IsSelected(items[0]));
        expect(sel.IsSelected(items[2]));

        sel.ClickEntry(items[0], true, false, items);
        expect(eq(sel.RealSelectedCount(), std::size_t{1}));
        expect(!sel.IsSelected(items[0]));
        expect(sel.IsSelected(items[2]));

        // Shift+单击按锚点做连续区间选中
        sel.ClickEntry(items[0], false, false, items);
        sel.ClickEntry(items[2], false, true, items);
        expect(eq(sel.RealSelectedCount(), std::size_t{3}));
        expect(sel.IsSelected(items[0]));
        expect(sel.IsSelected(items[1]));
        expect(sel.IsSelected(items[2]));

        // 右键已选中项中的任意一项保留整个已选集合
        sel.PrepareContextMenu(items[1]);
        expect(eq(sel.RealSelectedCount(), std::size_t{3}));
        expect(sel.IsSelected(items[0]));
        expect(sel.IsSelected(items[1]));
        expect(sel.IsSelected(items[2]));

        // 右键未选中项则立即切换为仅选中该项
        sel.PrepareContextMenu(items[3]);
        expect(eq(sel.RealSelectedCount(), std::size_t{1}));
        expect(sel.IsSelected(items[3]));

        // Ctrl+A 全选当前全部可见文件夹和文件（不含 ..）
        sel.SelectAll(items);
        expect(eq(sel.RealSelectedCount(), std::size_t{4}));
        expect(!sel.IsSelected(ps::kSftpParentRowKey));

        // 刷新同目录时清理已删除/重命名的陈旧路径
        const std::vector<std::string> after_delete{items[0], items[3]};
        sel.PruneTo(after_delete);
        expect(eq(sel.RealSelectedCount(), std::size_t{2}));
        expect(sel.IsSelected(items[0]));
        expect(sel.IsSelected(items[3]));
    }};

UTest sftp_text_open_validation_test{
    "SFTP text file open blacklist, binary magic/NUL guard, and BOM/CRLF round-trip", [] {
        auto as_bytes = [](std::string_view sv) {
            return std::span<const std::byte>(
                reinterpret_cast<const std::byte*>(sv.data()),
                sv.size());
        };

        // 常见文本、配置、隐藏点文件与无扩展名脚本通过预检
        expect(ps::CheckSftpTextOpenPrecheck("notes.txt", 128) == ps::SftpFileOpenReject::None);
        expect(ps::CheckSftpTextOpenPrecheck("config.yaml", 512) == ps::SftpFileOpenReject::None);
        expect(ps::CheckSftpTextOpenPrecheck("docker-compose.yml", 1024) == ps::SftpFileOpenReject::None);
        expect(ps::CheckSftpTextOpenPrecheck(".bashrc", 2048) == ps::SftpFileOpenReject::None);
        expect(ps::CheckSftpTextOpenPrecheck(".bash_profile", 640) == ps::SftpFileOpenReject::None);
        expect(ps::CheckSftpTextOpenPrecheck("nginx.conf", 4096) == ps::SftpFileOpenReject::None);
        expect(ps::CheckSftpTextOpenPrecheck("oss.sh", 8192) == ps::SftpFileOpenReject::None);
        expect(ps::CheckSftpTextOpenPrecheck("index.ts", 2048) == ps::SftpFileOpenReject::None);
        expect(ps::CheckSftpTextOpenPrecheck("Dockerfile", 900) == ps::SftpFileOpenReject::None);
        expect(ps::CheckSftpTextOpenPrecheck("deploy_worker", 4096) == ps::SftpFileOpenReject::None);

        // 二进制程序、动态库（含版本化 .so.x.y）、压缩包、图片、PDF 等黑名单文件直接拦截
        expect(ps::CheckSftpTextOpenPrecheck("paniterm.exe", 1024) == ps::SftpFileOpenReject::BlacklistedName);
        expect(ps::CheckSftpTextOpenPrecheck("libssh2.so", 1024) == ps::SftpFileOpenReject::BlacklistedName);
        expect(ps::CheckSftpTextOpenPrecheck("libc.so.6", 1024) == ps::SftpFileOpenReject::BlacklistedName);
        expect(ps::CheckSftpTextOpenPrecheck("libcurl.so.4.8.0", 1024) == ps::SftpFileOpenReject::BlacklistedName);
        expect(ps::CheckSftpTextOpenPrecheck("agent.dylib", 1024) == ps::SftpFileOpenReject::BlacklistedName);
        expect(ps::CheckSftpTextOpenPrecheck("archive.tar.gz", 1024) == ps::SftpFileOpenReject::BlacklistedName);
        expect(ps::CheckSftpTextOpenPrecheck("avatar.PNG", 1024) == ps::SftpFileOpenReject::BlacklistedName);
        expect(ps::CheckSftpTextOpenPrecheck("manual.pdf", 1024) == ps::SftpFileOpenReject::BlacklistedName);
        expect(ps::CheckSftpTextOpenPrecheck("core.31892", 1024) == ps::SftpFileOpenReject::BlacklistedName);

        // 超出上限的大文本文件拦截并提示下载打开
        expect(ps::CheckSftpTextOpenPrecheck("huge.log", ps::kMaxSftpTextOpenBytes + 1ULL) ==
               ps::SftpFileOpenReject::TooLarge);

        // 内容校验放行空文件、中英文 UTF-8、UTF-8 BOM 与 ANSI 日志控制符
        expect(ps::CheckSftpTextOpenContent({}) == ps::SftpFileOpenReject::None);
        expect(ps::CheckSftpTextOpenContent(as_bytes("#!/usr/bin/env bash\nexport LANG=zh_CN.UTF-8\n# 中文配置\n")) ==
               ps::SftpFileOpenReject::None);
        expect(ps::CheckSftpTextOpenContent(as_bytes("\xEF\xBB\xBFkey: value\r\nname: 北京云\r\n")) ==
               ps::SftpFileOpenReject::None);
        expect(ps::CheckSftpTextOpenContent(as_bytes("\x1B[32mINFO\x1B[0m ready\n")) ==
               ps::SftpFileOpenReject::None);

        // 内容校验拦截无扩展名的 Linux ELF 可执行程序、Mach-O、含 NUL 字节二进制流及非法 UTF-8
        const std::string elf_bin("\x7F" "ELF\x02\x01\x01\x00\x00\x00", 10U);
        expect(ps::CheckSftpTextOpenContent(as_bytes(elf_bin)) == ps::SftpFileOpenReject::BinaryContent);

        const std::string nul_bin("hello\x00world", 11U);
        expect(ps::CheckSftpTextOpenContent(as_bytes(nul_bin)) == ps::SftpFileOpenReject::BinaryContent);

        const std::string bad_utf8("prefix-\xFF\xFE-invalid", 17U);
        expect(ps::CheckSftpTextOpenContent(as_bytes(bad_utf8)) == ps::SftpFileOpenReject::InvalidTextEncoding);

        // BOM 与 CRLF 解码和重编码保持无损往返
        const std::string raw_crlf_bom = "\xEF\xBB\xBF" "server:\r\n  port: 8080\r\n";
        const ps::DecodedSftpText decoded = ps::DecodeSftpTextContent(as_bytes(raw_crlf_bom));
        expect(decoded.has_utf8_bom);
        expect(decoded.has_crlf);
        expect(eq(decoded.text, std::string("server:\n  port: 8080\n")));
        const std::string reencoded = ps::EncodeSftpTextContent(
            decoded.text,
            decoded.has_utf8_bom,
            decoded.has_crlf);
        expect(eq(reencoded, raw_crlf_bom));
    }};
