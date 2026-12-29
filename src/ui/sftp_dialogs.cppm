export module paniterm.ui.sftp_dialogs;

import std;
import huxerui;
import app.resources;
import paniterm.log;
import paniterm.ssh;
import paniterm.ui.kit;
import paniterm.ui.palette;
import paniterm.ui.sftp_ops;

using namespace huxerui;
namespace pssh = paniterm::ssh;
namespace plog = paniterm::log;

namespace paniterm::ui {
namespace {

// 回车提交要等输入控件处理完按键再关闭弹窗，避免使当前输入会话失效。
struct SftpNameDialogState {
    TextEditingValue input;
    bool invalid = false;
};

[[huxerui::composable]]
View NewFolderDialogContent(
    DialogContext ctx,
    const std::shared_ptr<pssh::SftpClient>& sftp,
    const std::shared_ptr<SftpBrowserStore>& store,
    const TaskScope& tasks,
    const ToastHandle& toast,
    std::string target_dir) {
    const State<SftpNameDialogState> state = UseState(SftpNameDialogState{});
    const SftpNameDialogState cur = state.Get();
    const TaskScope dialog_tasks = UseTaskScope();
    auto submit = [ctx, sftp, store, tasks, toast, state, target_dir] {
        const std::string name = state.Get().input.text;
        if (!pssh::IsSafeSingleSegmentName(name)) {
            state.Update([](SftpNameDialogState& s) {
                s.invalid = true;
            });
            return;
        }
        (void)ctx.Dismiss();
        const std::string full = pssh::JoinRemotePath(target_dir, name);
        tasks.Launch([sftp, store, tasks, toast, full, target_dir]() -> Task<void> {
            auto mk_res = co_await sftp->MkdirAsync(full);
            if (!mk_res.Succeeded()) {
                const std::string err_msg = SafeErrorText(mk_res.Error().message);
                plog::LogError("sftp", "Mkdir failed for " + full + ": " + err_msg);
                toast.Show(StringVariant(err_msg));
                store->error = err_msg;
                store->Notify();
                co_return;
            }
            plog::LogInfo("sftp", "Created remote directory " + full);
            toast.Show(app::strings::toast_sftp_dir_created);
            RefreshSftpParent(sftp, store, tasks, target_dir);
        });
    };

    return DialogScaffold(
        DialogHeader(app::strings::sftp_mkdir, [ctx] { (void)ctx.Dismiss(); }, {}, app::images::icon_folder),
        Column {
            TextField(cur.input)
                .Placeholder(app::strings::sftp_folder_name)
                .OnChanged([state](const TextEditingValue& v) {
                    state.Update([&v](SftpNameDialogState& s) {
                        s.invalid = false;
                        s.input = v;
                    });
                })
                .OnSubmitted([dialog_tasks, submit] { dialog_tasks.Post(submit); }),
            cur.invalid
                ? View(Text(app::strings::sftp_invalid_name)
                           .Style({UseEnvironment<PanitermFonts>().Ui(12.0F), UseTheme().colors.error}))
                : View{},
        }.With(Spacing(6.0F), CrossAlign(CrossAxisAlignment::Stretch)),
        DialogActionsBar({
            ActionButton(app::strings::action_cancel, [ctx] { (void)ctx.Dismiss(); }, ActionTone::Ghost),
            ActionButton(app::strings::sftp_mkdir, submit, ActionTone::Primary),
        }),
        DialogSize::Compact);
}

[[huxerui::composable]]
View RenameEntryDialogContent(
    DialogContext ctx,
    const std::shared_ptr<pssh::SftpClient>& sftp,
    const std::shared_ptr<SftpBrowserStore>& store,
    const TaskScope& tasks,
    const ToastHandle& toast,
    pssh::SftpEntry entry) {
    const State<SftpNameDialogState> state = UseState(SftpNameDialogState{
        .input = TextEditingValue::FromText(entry.name),
    });
    const SftpNameDialogState cur = state.Get();
    const TaskScope dialog_tasks = UseTaskScope();
    // 重命名目标父目录固定取原路径的父目录，防止后台目录刷新引发跨目录移动
    const std::string parent_dir = pssh::ParentRemotePath(entry.full_path);
    auto submit = [ctx, sftp, store, tasks, toast, state, entry, parent_dir] {
        const std::string next_name = state.Get().input.text;
        if (!pssh::IsSafeSingleSegmentName(next_name)) {
            state.Update([](SftpNameDialogState& s) {
                s.invalid = true;
            });
            return;
        }
        if (next_name == entry.name) {
            (void)ctx.Dismiss();
            return;
        }
        (void)ctx.Dismiss();
        const std::string target = pssh::JoinRemotePath(parent_dir, next_name);
        tasks.Launch([sftp, store, tasks, toast, old_path = entry.full_path, target, parent_dir]() -> Task<void> {
            auto mv_res = co_await sftp->RenameAsync(old_path, target);
            if (!mv_res.Succeeded()) {
                const std::string err_msg = SafeErrorText(mv_res.Error().message);
                plog::LogError("sftp", "Rename failed for " + old_path + ": " + err_msg);
                toast.Show(StringVariant(err_msg));
                store->error = err_msg;
                store->Notify();
                co_return;
            }
            plog::LogInfo("sftp", "Renamed " + old_path + " -> " + target);
            if (store->selection.IsSelected(old_path)) {
                store->selection.selected.erase(old_path);
                store->selection.selected.insert(target);
                if (store->selection.anchor == old_path) {
                    store->selection.anchor = target;
                }
            }
            toast.Show(app::strings::toast_sftp_renamed);
            RefreshSftpParent(sftp, store, tasks, parent_dir);
        });
    };

    return DialogScaffold(
        DialogHeader(app::strings::sftp_rename, [ctx] { (void)ctx.Dismiss(); }, {}, app::images::icon_edit),
        Column {
            TextField(cur.input)
                .Placeholder(app::strings::sftp_rename_placeholder)
                .OnChanged([state](const TextEditingValue& v) {
                    state.Update([&v](SftpNameDialogState& s) {
                        s.invalid = false;
                        s.input = v;
                    });
                })
                .OnSubmitted([dialog_tasks, submit] { dialog_tasks.Post(submit); }),
            cur.invalid
                ? View(Text(app::strings::sftp_invalid_name)
                           .Style({UseEnvironment<PanitermFonts>().Ui(12.0F), UseTheme().colors.error}))
                : View{},
        }.With(Spacing(6.0F), CrossAlign(CrossAxisAlignment::Stretch)),
        DialogActionsBar({
            ActionButton(app::strings::action_cancel, [ctx] { (void)ctx.Dismiss(); }, ActionTone::Ghost),
            ActionButton(app::strings::sftp_rename, submit, ActionTone::Primary),
        }),
        DialogSize::Compact);
}

} // namespace

export void PromptNewFolder(
    const DialogHandle& dialogs,
    const std::shared_ptr<pssh::SftpClient>& sftp,
    const std::shared_ptr<SftpBrowserStore>& store,
    const TaskScope& tasks,
    const ToastHandle& toast,
    std::string target_dir = {}) {
    if (!sftp || !store) {
        return;
    }
    if (target_dir.empty()) target_dir = store->current_path;
    dialogs.Show([sftp, store, tasks, toast, target_dir](DialogContext ctx) -> View {
        return NewFolderDialogContent(ctx, sftp, store, tasks, toast, target_dir);
    });
}

export void PromptRenameEntry(
    const DialogHandle& dialogs,
    const std::shared_ptr<pssh::SftpClient>& sftp,
    const std::shared_ptr<SftpBrowserStore>& store,
    const TaskScope& tasks,
    const ToastHandle& toast,
    pssh::SftpEntry entry) {
    if (!sftp || !store) {
        return;
    }
    dialogs.Show([sftp, store, tasks, toast, entry = std::move(entry)](DialogContext ctx) -> View {
        return RenameEntryDialogContent(ctx, sftp, store, tasks, toast, entry);
    });
}

} // namespace paniterm::ui
