export module paniterm.ui.sftp_ops;

import std;
import huxerui;
import huxerui.terminal;
import app.resources;
import paniterm.log;
import paniterm.ssh;
import paniterm.workspace;
import paniterm.ui.icons;
import paniterm.ui.sftp_tree;
import paniterm.ui.kit;
import paniterm.ui.palette;

using namespace huxerui;
namespace ht = huxerui::terminal;
namespace pssh = paniterm::ssh;
namespace ps = paniterm::session;
namespace plog = paniterm::log;

namespace paniterm::ui {

export struct TransferItem {
    std::uint64_t id = 0;
    std::string name;
    bool upload = true;
    std::uint64_t transferred = 0;
    std::uint64_t total = 0;
    bool finished = false;
    std::string error;
    std::shared_ptr<std::atomic<bool>> cancel_flag;
};

// 按标签页常驻的 SFTP 视图状态，使收起/重开文件面板时保留当前目录、多选状态与传输队列
export struct SftpBrowserStore {
    bool initialized = false;
    std::string current_path = ".";
    std::vector<pssh::SftpEntry> entries;
    SftpTree tree;
    ps::SftpSelectionModel selection;
    bool loading = false;
    std::string error;
    std::uint64_t request_gen = 0;
    std::uint64_t next_transfer_id = 1;
    std::vector<TransferItem> transfers;
    std::function<void()> on_notify;
    std::function<void(const std::string&)> on_path_sync;

    void PruneTree() {
        tree.Prune(entries);
        if (!selection.selected.empty()) selection.PruneTo(tree.Rows(entries).selectable_paths);
    }

    void Notify() const {
        if (on_notify) {
            on_notify();
        }
    }

    void SyncPathInput(const std::string& path) const {
        if (on_path_sync) {
            on_path_sync(path);
        }
    }
};

export struct SftpStoreRegistry {
    std::unordered_map<ps::TabId, std::shared_ptr<SftpBrowserStore>> stores;

    std::shared_ptr<SftpBrowserStore> GetOrCreate(ps::TabId tab_id) {
        auto& slot = stores[tab_id];
        if (!slot) {
            slot = std::make_shared<SftpBrowserStore>();
        }
        return slot;
    }

    void Remove(ps::TabId tab_id) {
        if (const auto it = stores.find(tab_id); it != stores.end()) {
            for (const auto& t : it->second->transfers) {
                if (!t.finished && t.cancel_flag) {
                    t.cancel_flag->store(true, std::memory_order_release);
                }
            }
            it->second->on_notify = {};
            it->second->on_path_sync = {};
            stores.erase(it);
        }
    }

    void Clear() {
        for (auto& [_, store] : stores) {
            if (!store) {
                continue;
            }
            for (const auto& t : store->transfers) {
                if (!t.finished && t.cancel_flag) {
                    t.cancel_flag->store(true, std::memory_order_release);
                }
            }
            store->on_notify = {};
            store->on_path_sync = {};
        }
        stores.clear();
    }
};

export std::string SafeErrorText(const std::string& msg) {
    if (msg.empty()) {
        return std::string("SFTP operation failed");
    }
    return msg;
}

namespace {

std::atomic<std::uint64_t> g_sftp_download_seq{1};
constexpr int kMaxRemoteTreeDepth = 64;

ht::TerminalResult<std::uint64_t> MakeTransferFailure(std::string message) {
    return ht::TerminalResult<std::uint64_t>::Failure(ht::TerminalError{
        .code = ht::TerminalErrorCode::IoFailed,
        .message = std::move(message),
    });
}

// 递归删除远端条目：仅对真实目录后序递归，符号链接直接按单条目 unlink 以防远端软链环路
Task<ht::TerminalResult<void>> RemoveEntryTreeAsync(
    std::shared_ptr<pssh::SftpClient> sftp,
    pssh::SftpEntry entry,
    int depth = 0) {
    if (entry.kind == pssh::SftpEntryKind::Directory) {
        if (depth > kMaxRemoteTreeDepth) {
            co_return ht::TerminalResult<void>::Failure(ht::TerminalError{
                .code = ht::TerminalErrorCode::IoFailed,
                .message = "Maximum directory recursion depth exceeded",
            });
        }
        auto list_res = co_await sftp->ListDirAsync(entry.full_path);
        if (!list_res.Succeeded()) {
            co_return ht::TerminalResult<void>::Failure(list_res.Error());
        }
        for (const auto& child : list_res.Value()) {
            auto child_res = co_await RemoveEntryTreeAsync(sftp, child, depth + 1);
            if (!child_res.Succeeded()) {
                co_return child_res;
            }
        }
        co_return co_await sftp->RemoveAsync(entry.full_path, true);
    }
    co_return co_await sftp->RemoveAsync(entry.full_path, false);
}

// 将单个文件或目录树递归下载到用户授权的本地可写目录 FileReference 中
Task<ht::TerminalResult<std::uint64_t>> DownloadTreeToDirRefAsync(
    std::shared_ptr<pssh::SftpClient> sftp,
    std::shared_ptr<SftpBrowserStore> store,
    ApplicationHandle application,
    pssh::SftpEntry entry,
    FileReference target_dir,
    std::uint64_t tid,
    std::shared_ptr<std::atomic<bool>> cancel_flag,
    int depth = 0) {
    if (cancel_flag && cancel_flag->load(std::memory_order_acquire)) {
        co_return MakeTransferFailure("Cancelled");
    }
    if (!pssh::IsSafeSingleSegmentName(entry.name)) {
        co_return MakeTransferFailure("Unsafe remote entry name: " + entry.name);
    }

    if (entry.kind == pssh::SftpEntryKind::Directory) {
        if (depth > kMaxRemoteTreeDepth) {
            co_return MakeTransferFailure("Maximum directory recursion depth exceeded");
        }
        auto sub_dir_res = co_await target_dir.CreateDirectoryAsync(entry.name);
        if (!sub_dir_res.Succeeded()) {
            co_return MakeTransferFailure(sub_dir_res.Error().message);
        }
        auto children_res = co_await sftp->ListDirAsync(entry.full_path);
        if (!children_res.Succeeded()) {
            co_return ht::TerminalResult<std::uint64_t>::Failure(children_res.Error());
        }
        std::uint64_t sum = 0;
        FileReference sub_dir = std::move(sub_dir_res).Value();
        for (const auto& child : children_res.Value()) {
            if (child.kind == pssh::SftpEntryKind::Symlink) {
                continue;
            }
            auto child_res = co_await DownloadTreeToDirRefAsync(
                sftp, store, application, child, sub_dir, tid, cancel_flag, depth + 1);
            if (!child_res.Succeeded()) {
                co_return child_res;
            }
            sum += child_res.Value();
        }
        co_return ht::TerminalResult<std::uint64_t>::Success(sum);
    }

    const AppDirectories dirs = application.Directories();
    (void)co_await dirs.temporary_directory.CreateDirectoriesAsync();
    const std::uint64_t seq = g_sftp_download_seq.fetch_add(1, std::memory_order_relaxed);
    const File temp_file = dirs.temporary_directory.Child(
        "paniterm-sftp-" + std::to_string(seq) + "-" + entry.name);

    std::uint64_t base_bytes = 0;
    for (const auto& item : store->transfers) {
        if (item.id == tid) {
            base_bytes = item.transferred;
            break;
        }
    }

    auto dl_res = co_await sftp->DownloadFileAsync(
        entry.full_path,
        temp_file,
        entry.size,
        [store, tid, base_bytes](pssh::TransferProgress p) {
            for (auto& item : store->transfers) {
                if (item.id == tid) {
                    item.transferred = base_bytes + p.transferred;
                    break;
                }
            }
            store->Notify();
        },
        cancel_flag);
    if (!dl_res.Succeeded()) {
        (void)temp_file.Delete();
        co_return dl_res;
    }

    auto copy_res = co_await target_dir.CopyFileFromAsync(temp_file, entry.name, true);
    (void)temp_file.Delete();
    if (!copy_res.Succeeded()) {
        co_return MakeTransferFailure(copy_res.Error().message);
    }

    for (auto& item : store->transfers) {
        if (item.id == tid) {
            item.transferred = base_bytes + dl_res.Value();
            break;
        }
    }
    store->Notify();
    co_return dl_res;
}

// 宿主不支持目录选择器时的回退实现：递归落盘到应用数据目录下的 downloads 子目录
Task<ht::TerminalResult<std::uint64_t>> DownloadTreeToLocalDirAsync(
    std::shared_ptr<pssh::SftpClient> sftp,
    std::shared_ptr<SftpBrowserStore> store,
    pssh::SftpEntry entry,
    File target_dir,
    std::uint64_t tid,
    std::shared_ptr<std::atomic<bool>> cancel_flag,
    int depth = 0) {
    if (cancel_flag && cancel_flag->load(std::memory_order_acquire)) {
        co_return MakeTransferFailure("Cancelled");
    }
    if (!pssh::IsSafeSingleSegmentName(entry.name)) {
        co_return MakeTransferFailure("Unsafe remote entry name: " + entry.name);
    }

    if (entry.kind == pssh::SftpEntryKind::Directory) {
        if (depth > kMaxRemoteTreeDepth) {
            co_return MakeTransferFailure("Maximum directory recursion depth exceeded");
        }
        const File sub_dir = target_dir.Child(entry.name);
        if (!co_await sub_dir.CreateDirectoriesAsync()) {
            co_return MakeTransferFailure("Failed to create local directory: " + entry.name);
        }
        auto children_res = co_await sftp->ListDirAsync(entry.full_path);
        if (!children_res.Succeeded()) {
            co_return ht::TerminalResult<std::uint64_t>::Failure(children_res.Error());
        }
        std::uint64_t sum = 0;
        for (const auto& child : children_res.Value()) {
            if (child.kind == pssh::SftpEntryKind::Symlink) {
                continue;
            }
            auto child_res = co_await DownloadTreeToLocalDirAsync(
                sftp, store, child, sub_dir, tid, cancel_flag, depth + 1);
            if (!child_res.Succeeded()) {
                co_return child_res;
            }
            sum += child_res.Value();
        }
        co_return ht::TerminalResult<std::uint64_t>::Success(sum);
    }

    (void)co_await target_dir.CreateDirectoriesAsync();
    const File dest_file = target_dir.Child(entry.name);
    std::uint64_t base_bytes = 0;
    for (const auto& item : store->transfers) {
        if (item.id == tid) {
            base_bytes = item.transferred;
            break;
        }
    }
    auto dl_res = co_await sftp->DownloadFileAsync(
        entry.full_path,
        dest_file,
        entry.size,
        [store, tid, base_bytes](pssh::TransferProgress p) {
            for (auto& item : store->transfers) {
                if (item.id == tid) {
                    item.transferred = base_bytes + p.transferred;
                    break;
                }
            }
            store->Notify();
        },
        cancel_flag);
    if (!dl_res.Succeeded()) {
        (void)dest_file.Delete();
        co_return dl_res;
    }
    for (auto& item : store->transfers) {
        if (item.id == tid) {
            item.transferred = base_bytes + dl_res.Value();
            break;
        }
    }
    store->Notify();
    co_return dl_res;
}

} // namespace

export Color SftpAlpha(Color c, float alpha) noexcept {
    c.alpha = alpha;
    return c;
}

export std::string FormatByteSize(std::uint64_t bytes) {
    if (bytes < 1024) {
        return std::to_string(bytes) + " B";
    }
    if (bytes < 1024ULL * 1024) {
        return std::to_string(bytes / 1024) + " KB";
    }
    if (bytes < 1024ULL * 1024 * 1024) {
        return std::to_string(bytes / (1024ULL * 1024)) + " MB";
    }
    return std::to_string(bytes / (1024ULL * 1024 * 1024)) + " GB";
}

// 将 POSIX st_mode 权限位格式化为 drwxr-xr-x 形式，未知权限显示占位符
export std::string FormatPosixPermissions(pssh::SftpEntryKind kind, std::uint32_t perms) {
    if (perms == 0) {
        return "—";
    }
    std::string out(10, '-');
    if (kind == pssh::SftpEntryKind::Directory) {
        out[0] = 'd';
    } else if (kind == pssh::SftpEntryKind::Symlink) {
        out[0] = 'l';
    }
    static constexpr std::array<std::uint32_t, 9> kBits{
        0400U, 0200U, 0100U, 0040U, 0020U, 0010U, 0004U, 0002U, 0001U,
    };
    static constexpr std::string_view kChars = "rwxrwxrwx";
    for (std::size_t i = 0; i < 9; ++i) {
        if ((perms & kBits[i]) != 0U) {
            out[i + 1] = kChars[i];
        }
    }
    return out;
}

export std::string FormatRemoteMtime(std::uint64_t epoch_sec) {
    if (epoch_sec == 0) {
        return "—";
    }
    const auto tp = std::chrono::sys_seconds{std::chrono::seconds{static_cast<std::int64_t>(epoch_sec)}};
    return std::format("{:%Y-%m-%d %H:%M}", tp);
}

// 分支请求不改变地址栏、根目录的请求序号或其它目录的展开状态。
void LoadSftpBranch(
    const std::shared_ptr<pssh::SftpClient>& sftp,
    const std::shared_ptr<SftpBrowserStore>& store,
    const TaskScope& tasks,
    std::string path) {
    const auto ticket = ++store->tree.sequence;
    store->tree.branches[path].pending = ticket;
    store->Notify();
    tasks.Launch([sftp, store, path = std::move(path), ticket]() -> Task<void> {
        auto result = co_await sftp->ListDirAsync(path);
        auto& tree = store->tree;
        const auto it = tree.branches.find(path);
        if (it == tree.branches.end() || it->second.pending != ticket) co_return;
        if (result.Succeeded()) {
            it->second.entries = std::move(result).Value();
            it->second.pending = 0;
        } else {
            tree.Collapse(path);
            store->error = path + ": " + SafeErrorText(result.Error().message);
        }
        store->PruneTree();
        store->Notify();
    });
}

export void ToggleSftpBranch(
    const std::shared_ptr<pssh::SftpClient>& sftp,
    const std::shared_ptr<SftpBrowserStore>& store,
    const TaskScope& tasks,
    const std::string& path) {
    store->error.clear();
    if (store->tree.branches.contains(path)) {
        store->tree.Collapse(path);
        store->PruneTree();
        store->Notify();
    } else {
        LoadSftpBranch(sftp, store, tasks, path);
    }
}

// 刷新或切换远端目录：跨目录跳转时清空选中集，同目录原地刷新时剔除已不存在的陈旧选中项
export void RefreshRemoteDir(
    const std::shared_ptr<pssh::SftpClient>& sftp,
    const std::shared_ptr<SftpBrowserStore>& store,
    const TaskScope& tasks,
    std::string target_path,
    bool reload_branches = false) {
    if (!sftp || !store) {
        return;
    }
    if (!target_path.empty() && target_path != store->current_path) {
        store->selection.Clear();
    }
    const std::uint64_t gen = ++store->request_gen;
    store->initialized = true;
    store->loading = true;
    store->error.clear();
    store->Notify();

    tasks.Launch([sftp, store, gen, tasks, reload_branches, target_path = std::move(target_path)]() mutable -> Task<void> {
        std::string resolved = target_path;
        if (resolved.empty() || resolved == ".") {
            auto real_res = co_await sftp->RealPathAsync(".");
            if (real_res.Succeeded() && !real_res.Value().empty()) {
                resolved = std::move(real_res).Value();
            } else {
                resolved = "/";
            }
        }
        auto list_res = co_await sftp->ListDirAsync(resolved);
        if (store->request_gen != gen) {
            co_return;
        }
        if (!list_res.Succeeded()) {
            plog::LogError("sftp", "ListDir failed for " + resolved + ": " + list_res.Error().message);
            store->loading = false;
            store->error = list_res.Error().message;
            store->Notify();
            co_return;
        }
        const bool changed_dir = store->current_path != resolved;
        store->loading = false;
        store->error.clear();
        store->current_path = resolved;
        store->entries = std::move(list_res).Value();
        if (changed_dir) {
            store->tree.branches.clear();
            store->selection.Clear();
        } else {
            store->PruneTree();
            if (reload_branches) {
                std::vector<std::string> expanded;
                for (const auto& [path, _] : store->tree.branches) expanded.push_back(path);
                for (const auto& path : expanded) LoadSftpBranch(sftp, store, tasks, path);
            }
        }
        store->SyncPathInput(resolved);
        store->Notify();
    });
}

// 文件操作完成时只更新仍然可见的目标目录，不能把用户带回之前的目录。
export void RefreshSftpParent(
    const std::shared_ptr<pssh::SftpClient>& sftp,
    const std::shared_ptr<SftpBrowserStore>& store,
    const TaskScope& tasks,
    const std::string& path) {
    if (path == store->current_path) {
        RefreshRemoteDir(sftp, store, tasks, path);
    } else if (store->tree.branches.contains(path)) {
        LoadSftpBranch(sftp, store, tasks, path);
    }
}

export void StartUploadFiles(
    const std::shared_ptr<pssh::SftpClient>& sftp,
    const std::shared_ptr<SftpBrowserStore>& store,
    const TaskScope& app_tasks,
    const WindowHandle& window,
    const ToastHandle& toast,
    std::vector<FileReference> files,
    std::string remote_dir = {}) {
    if (!sftp || !store || files.empty()) {
        return;
    }
    if (remote_dir.empty()) remote_dir = store->current_path;
    for (const auto& file_ref : files) {
        if (file_ref.Type() != FileType::File) {
            continue;
        }
        const std::string name = file_ref.Name();
        if (!pssh::IsSafeSingleSegmentName(name)) {
            continue;
        }

        auto cancel_flag = std::make_shared<std::atomic<bool>>(false);
        const std::uint64_t tid = store->next_transfer_id++;
        const std::uint64_t total = file_ref.Size().value_or(0);
        store->transfers.push_back(TransferItem{
            .id = tid,
            .name = name,
            .upload = true,
            .transferred = 0,
            .total = total,
            .finished = false,
            .cancel_flag = cancel_flag,
        });
        store->Notify();

        const std::string remote_path = pssh::JoinRemotePath(remote_dir, name);
        plog::LogInfo("sftp", "Uploading " + name + " -> " + remote_path);
        app_tasks.Launch([sftp, store, app_tasks, window, toast, file_ref, remote_path, remote_dir, name, tid, cancel_flag]() -> Task<void> {
            auto res = co_await sftp->UploadFileAsync(
                file_ref,
                remote_path,
                [store, tid](pssh::TransferProgress p) {
                    for (auto& item : store->transfers) {
                        if (item.id == tid) {
                            item.transferred = p.transferred;
                            if (p.total > 0) {
                                item.total = p.total;
                            }
                            break;
                        }
                    }
                    store->Notify();
                },
                cancel_flag);
            for (auto& item : store->transfers) {
                if (item.id != tid) {
                    continue;
                }
                item.finished = true;
                if (res.Succeeded()) {
                    item.transferred = res.Value();
                    if (item.total == 0) {
                        item.total = res.Value();
                    }
                } else {
                    item.error = SafeErrorText(res.Error().message);
                }
                break;
            }
            store->Notify();
            if (!res.Succeeded()) {
                const std::string err_msg = SafeErrorText(res.Error().message);
                plog::LogError("sftp", "Upload failed for " + remote_path + ": " + err_msg);
                if (window.IsOpen() && !cancel_flag->load(std::memory_order_acquire)) {
                    toast.Show(StringVariant(err_msg));
                }
                co_return;
            }
            plog::LogInfo("sftp", "Upload complete for " + remote_path);
            if (window.IsOpen()) {
                toast.Show(StringVariant::Format(app::strings::toast_sftp_upload_done, name));
            }
            RefreshSftpParent(sftp, store, app_tasks, remote_dir);
        });
    }
}

// 将单个远端文件下载到临时目录，保存成功后再标记传输完成
export void StartDownloadEntry(
    const std::shared_ptr<pssh::SftpClient>& sftp,
    const std::shared_ptr<SftpBrowserStore>& store,
    const std::shared_ptr<FilePicker>& picker,
    const ApplicationHandle& application,
    const TaskScope& app_tasks,
    const WindowHandle& window,
    const ToastHandle& toast,
    pssh::SftpEntry entry) {
    if (!sftp || !store || !pssh::IsSafeSingleSegmentName(entry.name)) {
        return;
    }
    auto cancel_flag = std::make_shared<std::atomic<bool>>(false);
    const std::uint64_t tid = store->next_transfer_id++;
    const std::uint64_t temp_seq = g_sftp_download_seq.fetch_add(1, std::memory_order_relaxed);
    store->transfers.push_back(TransferItem{
        .id = tid,
        .name = entry.name,
        .upload = false,
        .transferred = 0,
        .total = entry.size,
        .finished = false,
        .cancel_flag = cancel_flag,
    });
    store->Notify();

    plog::LogInfo("sftp", "Downloading " + entry.full_path);
    app_tasks.Launch([sftp, store, picker, application, window, toast, entry = std::move(entry), tid, temp_seq, cancel_flag]() -> Task<void> {
        const AppDirectories dirs = application.Directories();
        (void)co_await dirs.temporary_directory.CreateDirectoriesAsync();
        const File temp_file = dirs.temporary_directory.Child(
            "paniterm-sftp-" + std::to_string(temp_seq) + "-" + entry.name);

        auto res = co_await sftp->DownloadFileAsync(
            entry.full_path,
            temp_file,
            entry.size,
            [store, tid](pssh::TransferProgress p) {
                for (auto& item : store->transfers) {
                    if (item.id == tid) {
                        item.transferred = p.transferred;
                        if (p.total > 0) {
                            item.total = p.total;
                        }
                        break;
                    }
                }
                store->Notify();
            },
            cancel_flag);

        if (!res.Succeeded()) {
            (void)temp_file.Delete();
            const std::string err_msg = SafeErrorText(res.Error().message);
            plog::LogError("sftp", "Download failed for " + entry.full_path + ": " + err_msg);
            if (window.IsOpen() && !cancel_flag->load(std::memory_order_acquire)) {
                toast.Show(StringVariant(err_msg));
            }
            for (auto& item : store->transfers) {
                if (item.id == tid) {
                    item.finished = true;
                    item.error = err_msg;
                    break;
                }
            }
            store->Notify();
            co_return;
        }

        if (!window.IsOpen() || cancel_flag->load(std::memory_order_acquire)) {
            (void)temp_file.Delete();
            for (auto& item : store->transfers) {
                if (item.id == tid) {
                    item.finished = true;
                    item.error = "Cancelled";
                    break;
                }
            }
            store->Notify();
            co_return;
        }

        bool saved = false;
        if (picker && picker->CanSaveFiles()) {
            const auto result = co_await picker->SaveFileAsync(
                temp_file,
                SaveFileOptions{.suggested_name = entry.name});
            saved = result.saved;
        } else {
            const File downloads_dir = dirs.data_directory.Child("downloads");
            (void)co_await downloads_dir.CreateDirectoriesAsync();
            saved = temp_file.MoveTo(downloads_dir.Child(entry.name), true);
        }
        (void)temp_file.Delete();

        if (!saved) {
            plog::LogWarn("sftp", "Save cancelled or failed for " + entry.full_path);
            if (window.IsOpen()) {
                toast.Show(app::strings::toast_sftp_save_failed);
            }
        } else {
            plog::LogInfo("sftp", "Download saved for " + entry.full_path);
            if (window.IsOpen()) {
                toast.Show(StringVariant::Format(app::strings::toast_sftp_download_done_fmt, entry.name));
            }
        }

        for (auto& item : store->transfers) {
            if (item.id != tid) {
                continue;
            }
            item.finished = true;
            item.transferred = res.Value();
            if (!saved) {
                item.error = "ERR_SAVE_FAILED";
            }
            break;
        }
        store->Notify();
    });
}

// 下载单个或多个选中条目：单文件走另存为对话框，多项或包含目录时先选择一次本地目标目录再批量落盘
export void StartDownloadEntries(
    const std::shared_ptr<pssh::SftpClient>& sftp,
    const std::shared_ptr<SftpBrowserStore>& store,
    const std::shared_ptr<FilePicker>& picker,
    const ApplicationHandle& application,
    const TaskScope& app_tasks,
    const WindowHandle& window,
    const ToastHandle& toast,
    std::vector<pssh::SftpEntry> entries) {
    if (!sftp || !store || entries.empty()) {
        return;
    }
    RemoveNestedTargets(entries);
    DistinguishDownloadNames(entries);
    if (entries.size() == 1 && entries.front().kind != pssh::SftpEntryKind::Directory) {
        StartDownloadEntry(sftp, store, picker, application, app_tasks, window, toast, std::move(entries.front()));
        return;
    }

    app_tasks.Launch([sftp, store, picker, application, window, toast, entries = std::move(entries)]() mutable -> Task<void> {
        std::optional<FileReference> chosen_dir;
        const bool can_pick_dir = picker && picker->CanOpenDirectories(true);
        if (can_pick_dir) {
            chosen_dir = co_await picker->OpenDirectoryAsync(true);
            if (!chosen_dir.has_value()) {
                co_return;
            }
        }

        struct QueuedEntry {
            pssh::SftpEntry entry;
            std::uint64_t tid = 0;
            std::shared_ptr<std::atomic<bool>> cancel_flag;
        };
        std::vector<QueuedEntry> queued;
        queued.reserve(entries.size());
        for (auto& entry : entries) {
            if (!pssh::IsSafeSingleSegmentName(entry.name)) {
                continue;
            }
            auto cancel_flag = std::make_shared<std::atomic<bool>>(false);
            const std::uint64_t tid = store->next_transfer_id++;
            const std::uint64_t expected_total =
                entry.kind == pssh::SftpEntryKind::Directory ? 0ULL : entry.size;
            store->transfers.push_back(TransferItem{
                .id = tid,
                .name = entry.name,
                .upload = false,
                .transferred = 0,
                .total = expected_total,
                .finished = false,
                .cancel_flag = cancel_flag,
            });
            queued.push_back(QueuedEntry{
                .entry = std::move(entry),
                .tid = tid,
                .cancel_flag = std::move(cancel_flag),
            });
        }
        store->Notify();

        const File fallback_dir = application.Directories().data_directory.Child("downloads");
        std::size_t ok_count = 0;
        for (const auto& q : queued) {
            plog::LogInfo("sftp", "Batch downloading " + q.entry.full_path);
            ht::TerminalResult<std::uint64_t> res = chosen_dir.has_value()
                ? co_await DownloadTreeToDirRefAsync(
                      sftp, store, application, q.entry, *chosen_dir, q.tid, q.cancel_flag)
                : co_await DownloadTreeToLocalDirAsync(
                      sftp, store, q.entry, fallback_dir, q.tid, q.cancel_flag);

            for (auto& item : store->transfers) {
                if (item.id != q.tid) {
                    continue;
                }
                item.finished = true;
                if (res.Succeeded()) {
                    item.transferred = res.Value();
                    if (item.total == 0) {
                        item.total = res.Value();
                    }
                } else {
                    item.error = SafeErrorText(res.Error().message);
                }
                break;
            }
            store->Notify();

            if (res.Succeeded()) {
                ++ok_count;
            } else if (window.IsOpen() && !q.cancel_flag->load(std::memory_order_acquire)) {
                const std::string err_msg = SafeErrorText(res.Error().message);
                plog::LogError("sftp", "Batch download failed for " + q.entry.full_path + ": " + err_msg);
                toast.Show(StringVariant(err_msg));
            }
        }

        if (ok_count > 0 && window.IsOpen()) {
            const std::string summary = queued.size() == 1
                ? queued.front().entry.name
                : std::to_string(ok_count);
            toast.Show(StringVariant::Format(app::strings::toast_sftp_download_done_fmt, summary));
        }
    });
}

// 弹出单个或批量远端删除确认弹窗，并在确认后递归删除所选文件与目录
export void PromptDeleteEntries(
    const DialogHandle& dialogs,
    const std::shared_ptr<pssh::SftpClient>& sftp,
    const std::shared_ptr<SftpBrowserStore>& store,
    const TaskScope& tasks,
    const ToastHandle& toast,
    std::vector<pssh::SftpEntry> entries) {
    if (!sftp || !store || entries.empty()) {
        return;
    }
    RemoveNestedTargets(entries);
    StringVariant title = app::strings::confirm_delete_remote_title;
    StringVariant body;
    if (entries.size() == 1) {
        body = StringVariant(entries.front().full_path);
    } else {
        title = app::strings::confirm_delete_remote_multi_title;
        std::string preview;
        const std::size_t limit = std::min<std::size_t>(entries.size(), 5);
        for (std::size_t i = 0; i < limit; ++i) {
            if (i > 0) {
                preview.push_back('\n');
            }
            preview += entries[i].full_path;
        }
        if (entries.size() > limit) {
            preview += "\n...";
        }
        body = StringVariant::Format(
            app::strings::confirm_delete_remote_multi_body,
            entries.size(),
            preview);
    }

    ShowConfirmDialog(
        dialogs,
        std::move(title),
        std::move(body),
        app::strings::action_delete,
        app::strings::action_cancel,
        [sftp, store, tasks, toast, entries = std::move(entries)]() mutable {
            tasks.Launch([sftp, store, tasks, toast, entries = std::move(entries)]() -> Task<void> {
                std::size_t deleted = 0;
                std::string first_error;
                for (const auto& entry : entries) {
                    auto rm_res = co_await RemoveEntryTreeAsync(sftp, entry);
                    if (!rm_res.Succeeded()) {
                        const std::string err_msg = SafeErrorText(rm_res.Error().message);
                        plog::LogError("sftp", "Remove failed for " + entry.full_path + ": " + err_msg);
                        if (first_error.empty()) {
                            first_error = err_msg;
                        }
                        continue;
                    }
                    plog::LogInfo("sftp", "Removed remote entry " + entry.full_path);
                    store->selection.selected.erase(entry.full_path);
                    ++deleted;
                }

                if (!first_error.empty()) {
                    toast.Show(StringVariant(first_error));
                    store->error = first_error;
                    store->Notify();
                } else if (deleted == 1 && entries.size() == 1) {
                    toast.Show(app::strings::toast_sftp_deleted);
                } else if (deleted > 0) {
                    toast.Show(StringVariant::Format(app::strings::toast_sftp_deleted_multi_fmt, deleted));
                }

                std::unordered_set<std::string> parents;
                for (const auto& entry : entries) parents.insert(pssh::ParentRemotePath(entry.full_path));
                for (const auto& path : parents) RefreshSftpParent(sftp, store, tasks, path);
            });
        },
        true);
}

export void CopyEntryPathsToClipboard(
    const ApplicationHandle& application,
    const ToastHandle& toast,
    std::span<const pssh::SftpEntry> entries) {
    if (entries.empty()) {
        return;
    }
    auto clipboard = application.Clipboard();
    if (!clipboard) {
        return;
    }
    std::string joined;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (i > 0) {
            joined.push_back('\n');
        }
        joined += entries[i].full_path;
    }
    (void)clipboard->WriteText(joined);
    toast.Show(app::strings::toast_copied);
}

} // namespace paniterm::ui
