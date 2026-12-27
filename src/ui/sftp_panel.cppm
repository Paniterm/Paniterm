export module paniterm.ui.sftp;

import std;
import mcpplibs.os;
import huxerui;
import app.resources;
import paniterm.log;
import paniterm.ssh;
import paniterm.workspace;
import paniterm.ui.icons;
import paniterm.ui.kit;
import paniterm.ui.palette;
import paniterm.ui.sftp_editor;
import paniterm.ui.sftp_ops;
import paniterm.ui.theme;

using namespace huxerui;
namespace pssh = paniterm::ssh;
namespace ps = paniterm::session;
namespace plog = paniterm::log;

namespace paniterm::ui {

namespace {

struct SftpToolbarInputs {
    TextEditingValue path;
    TextEditingValue filter;
};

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
            if (store->current_path == target_dir) {
                RefreshRemoteDir(sftp, store, tasks, target_dir);
            }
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
                .OnSubmitted(submit),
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
            if (store->current_path == parent_dir) {
                RefreshRemoteDir(sftp, store, tasks, parent_dir);
            }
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
                .OnSubmitted(submit),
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

void PromptNewFolder(
    const DialogHandle& dialogs,
    const std::shared_ptr<pssh::SftpClient>& sftp,
    const std::shared_ptr<SftpBrowserStore>& store,
    const TaskScope& tasks,
    const ToastHandle& toast) {
    if (!sftp || !store) {
        return;
    }
    const std::string target_dir = store->current_path;
    dialogs.Show([sftp, store, tasks, toast, target_dir](DialogContext ctx) -> View {
        return NewFolderDialogContent(ctx, sftp, store, tasks, toast, target_dir);
    });
}

void PromptRenameEntry(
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

bool HasPrimaryShortcutModifier(const KeyModifiers& mods) noexcept {
    if (mcpplibs::os::is_macos) {
        return mods.meta && !mods.control;
    }
    return mods.control && !mods.meta;
}

bool HasNoSelectionModifiers(const KeyModifiers& mods) noexcept {
    return !mods.control && !mods.meta && !mods.shift && !mods.alt;
}

// HUI 在同一次主键抬起中先派发多击，再派发 Click。修饰键只参与选择，不触发打开
struct SftpRowPointerState {
    KeyModifiers modifiers{};
    std::string previous;
    bool recognized = false;

    // 记住当前操作的修饰键，让控件继续处理滚动、焦点和激活
    bool Observe(const PointerEvent& event) {
        if (event.changed_button == PointerButton::Primary &&
            (event.type == PointerEventType::Down || event.type == PointerEventType::Up)) {
            modifiers = event.modifiers;
            recognized = false;
        }
        return false;
    }

    // 双击必须由同一路径上的两次普通选择组成
    bool Consume(std::string_view path, KeyModifiers& current) {
        current = std::exchange(modifiers, KeyModifiers{});
        const bool open = std::exchange(recognized, false) && previous == path;
        if (open || !HasNoSelectionModifiers(current)) {
            previous.clear();
            return open && HasNoSelectionModifiers(current);
        }
        previous = path;
        return false;
    }

    // 路径切换、右键和空白处点击会中断选中序列
    void ClearClickHistory() {
        previous.clear();
        recognized = false;
        modifiers = {};
    }
};

// 按当前可见列表顺序提取所有已选中的真实远端条目（不含 ..）
std::vector<pssh::SftpEntry> CollectSelectedVisibleEntries(
    const ps::SftpSelectionModel& selection,
    std::span<const pssh::SftpEntry> visible_entries) {
    std::vector<pssh::SftpEntry> out;
    for (const auto& entry : visible_entries) {
        if (selection.IsSelected(entry.full_path)) {
            out.push_back(entry);
        }
    }
    return out;
}

} // namespace

// SFTP 文件管理器面板：遵循桌面文件管理器交互（单击选中、双击进目录、Ctrl 多选、Shift 连选、Ctrl+A 全选、右键批量操作）
[[huxerui::composable]]
export View SftpPanel(
    ps::TabId tab_id,
    std::shared_ptr<pssh::SftpClient> sftp,
    std::string initial_path = ".",
    std::function<void()> on_close = {}) {
    const ThemeSpec& theme = UseTheme();
    const auto& field_style = UseEnvironment<TextFieldStyle>();
    const auto& divider = UseEnvironment<DividerStyle>();
    const PanitermFonts& fonts = UseEnvironment<PanitermFonts>();
    const ColorScheme& colors = theme.colors;
    const auto& pal = UseEnvironment<PanitermPalette>();
    const bool dark = theme.brightness == ThemeBrightness::Dark;
    const bool is_compact = UseViewportClass() == ViewportClass::Compact;
    const auto registry = UseService<SftpStoreRegistry>();
    const std::shared_ptr<SftpBrowserStore> store = registry->GetOrCreate(tab_id);
    const State<std::uint64_t> rev = UseState(std::uint64_t{0});
    const State<SftpToolbarInputs> bar_inputs = UseState(SftpToolbarInputs{
        .path = TextEditingValue::FromText(store->current_path.empty() ? std::string(".") : store->current_path),
    });
    const State<std::shared_ptr<SftpRowPointerState>> ptr_state_holder =
        UseState(std::make_shared<SftpRowPointerState>());
    const std::shared_ptr<SftpRowPointerState> ptr_state = ptr_state_holder.Get();
    const ScrollController scroll_ctl = UseScrollController();
    const ViewHandle list_focus = UseViewHandle();
    const MenuHandle menu = UseMenu();
    const TaskScope tasks = UseTaskScope();
    const TaskScope app_tasks = UseApplicationTaskScope();
    const WindowHandle window = UseWindow();
    const DialogHandle dialogs = UseDialog();
    const ToastHandle toast = UseToast();
    const ApplicationHandle application = UseApplication();
    const std::shared_ptr<FilePicker> picker = UseService<FilePicker>();

    (void)rev.Get();

    Lifecycle([sftp, store, rev, bar_inputs, tasks, start_dir = std::move(initial_path)] {
        store->on_notify = [rev] {
            rev.Update([](std::uint64_t& n) {
                ++n;
            });
        };
        store->on_path_sync = [bar_inputs](const std::string& p) {
            bar_inputs.Update([p](SftpToolbarInputs& b) {
                b.path = TextEditingValue::FromText(p);
            });
        };
        if (!store->initialized || store->loading) {
            const std::string target = store->initialized
                ? store->current_path
                : (start_dir.empty() ? std::string(".") : start_dir);
            RefreshRemoteDir(sftp, store, tasks, target);
        } else {
            const std::string cur_p = store->current_path;
            bar_inputs.Update([cur_p](SftpToolbarInputs& b) {
                b.path = TextEditingValue::FromText(cur_p);
            });
        }
        return [store] {
            store->loading = false;
            store->on_notify = {};
            store->on_path_sync = {};
        };
    }, tab_id);

    const SftpBrowserStore& cur = *store;
    const SftpToolbarInputs& inputs = bar_inputs;
    const std::string filter_text = inputs.filter.text;
    const std::string cur_path = cur.current_path;
    const bool has_parent_row = cur_path != "/" && !cur_path.empty();

    // 仅在切换远端目录时将文件列表滚动条回到顶部，单击/多选/重命名/刷新当前目录时严格保持当前滚动位置
    Lifecycle([scroll_ctl, ptr_state] {
        ptr_state->ClearClickHistory();
        (void)scroll_ctl.ScrollTo(0.0F);
        return [] {};
    }, cur_path);

    std::vector<pssh::SftpEntry> visible_entries;
    std::vector<std::string> visible_paths;
    visible_entries.reserve(cur.entries.size());
    visible_paths.reserve(cur.entries.size());
    for (const auto& entry : cur.entries) {
        if (!SftpNameMatchesFilter(entry.name, filter_text)) {
            continue;
        }
        visible_entries.push_back(entry);
        visible_paths.push_back(entry.full_path);
    }

    auto trigger_upload_picker = [picker, sftp, store, app_tasks, tasks, window, toast] {
        if (!picker || !picker->CanOpenFiles()) {
            return;
        }
        tasks.Launch([picker, sftp, store, app_tasks, window, toast]() -> Task<void> {
            auto picked = co_await picker->OpenFilesAsync();
            StartUploadFiles(sftp, store, app_tasks, window, toast, std::move(picked));
        });
    };

    auto select_all_visible = [store, visible_paths, list_focus] {
        (void)list_focus.RequestFocus(false);
        store->selection.SelectAll(visible_paths);
        store->Notify();
    };

    auto open_directory_menu = [menu, dialogs, sftp, store, tasks, toast, cur_path, visible_paths,
                                select_all_visible, trigger_upload_picker, fluent = pal.fluent](Point pos) {
        std::vector<MenuEntry> items;
        items.emplace_back(MenuItem(app::strings::sftp_mkdir, [dialogs, sftp, store, tasks, toast] {
            PromptNewFolder(dialogs, sftp, store, tasks, toast);
        }));
        items.emplace_back(MenuItem(app::strings::sftp_upload, trigger_upload_picker));
        items.emplace_back(MenuSection{});
        items.emplace_back(
            MenuItem(app::strings::sftp_select_all, select_all_visible)
                .Enabled(!visible_paths.empty()));
        items.emplace_back(MenuItem(app::strings::sftp_refresh, [sftp, store, tasks, cur_path] {
            RefreshRemoteDir(sftp, store, tasks, cur_path);
        }));
        menu.ShowAt(pos, std::move(items), fluent ? MenuOptions{.width = 176.0F} : MenuOptions{});
    };

    const auto shared_entries = std::make_shared<std::vector<pssh::SftpEntry>>(visible_entries);
    const auto shared_paths = std::make_shared<std::vector<std::string>>(visible_paths);
    const std::size_t parent_offset = has_parent_row ? std::size_t{1} : std::size_t{0};
    const std::size_t total_row_count = parent_offset + shared_entries->size();

    // 底边框画在行内，保持虚拟列表的行高和点击范围不变
    const auto row_border = Border::Bottom(divider.color, divider.thickness);
    auto build_virtual_row = [has_parent_row, parent_offset, shared_entries, shared_paths, row_border,
                              sftp, store, dialogs, picker, application, app_tasks, tasks, window, toast,
                              menu, ptr_state, list_focus, cur_path, select_all_visible, trigger_upload_picker,
                              colors, pal, fonts, dark, is_compact](std::size_t row_idx) -> View {
        const TextStyle name_style{fonts.Ui(pal.fluent ? 12.5F : 14.0F).WithWeight(FontWeight::Regular), colors.on_surface};
        // 名称列的箭头提供单击入口，行本身继续支持选择与双击
        auto open_folder = [sftp, store, tasks, ptr_state](std::string path) {
            return IconActionButton(
                app::images::icon_chevron_right,
                app::strings::sftp_open,
                [sftp, store, tasks, ptr_state, path] {
                    ptr_state->ClearClickHistory();
                    RefreshRemoteDir(sftp, store, tasks, path);
                },
                IconButtonSize::Compact)
                .Key("sftp:open:" + path);
        };
        if (has_parent_row && row_idx == 0U) {
            const bool parent_selected = store->selection.IsParentSelected();
            return Row {
                Row {
                    GlyphIcon(app::images::icon_folder, 16.5F, colors.primary),
                    Text("..").Style(name_style).With(Grow(1.0F)),
                    open_folder(pssh::ParentRemotePath(cur_path)),
                }.With(Grow(2.5F), Spacing(8.0F), CrossAlign(CrossAxisAlignment::Center)),
                Text("—").Style({fonts.Mono(11.5F), pal.text_muted}).With(Frame{.width = pal.fluent ? 96.0F : 84.0F}),
                is_compact ? View{} : View(Text("—").Style({fonts.Mono(11.5F), pal.text_muted}).With(Frame{.width = pal.fluent ? 112.0F : 96.0F})),
                is_compact ? View{} : View(Text("—").Style({fonts.Mono(11.5F), pal.text_muted}).With(Frame{.width = pal.fluent ? 144.0F : 132.0F})),
                Spacer().With(Grow(0.0F), Frame{.width = pal.fluent ? 96.0F : 88.0F}),
            }
                .With(
                    Frame{.height = 36.0F},
                    Padding(EdgeInsets::Symmetric(12.0F, 4.0F)),
                    Spacing(10.0F),
                    CrossAlign(CrossAxisAlignment::Center),
                    Background(parent_selected ? pal.accent_soft : Color::Transparent()),
                    row_border,
                    Indication{
                        .hover = IndicationLayer{
                            .fill = parent_selected
                                ? SftpAlpha(colors.primary, dark ? 0.08F : 0.05F)
                                : SftpAlpha(colors.on_surface, 0.05F),
                            .placement = IndicationPlacement::BehindContent,
                        },
                        .press = IndicationLayer{
                            .fill = SftpAlpha(colors.on_surface, 0.10F),
                            .placement = IndicationPlacement::BehindContent,
                        },
                    })
                .With(MultiTapGesture{.maximum_interval = std::chrono::milliseconds(500)})
                .On<ViewEvents::PointerIntercept>([ptr_state](const PointerEvent& event) {
                    return ptr_state->Observe(event);
                })
                .On<MultiTapEvents::Recognized>([ptr_state](const MultiTapEvent&) {
                    ptr_state->recognized = true;
                })
                .OnClick([sftp, store, tasks, cur_path, ptr_state, list_focus] {
                    (void)list_focus.RequestFocus(false);
                    KeyModifiers mods{};
                    if (ptr_state->Consume(ps::kSftpParentRowKey, mods)) {
                        RefreshRemoteDir(sftp, store, tasks, pssh::ParentRemotePath(cur_path));
                        return;
                    }
                    store->selection.SelectParent();
                    store->Notify();
                })
                .On<ViewEvents::ContextMenuRequested>(
                    [menu, dialogs, sftp, store, tasks, toast, cur_path, shared_paths, ptr_state, list_focus,
                     select_all_visible, trigger_upload_picker, fluent = pal.fluent](Point pos) {
                        (void)list_focus.RequestFocus(false);
                        ptr_state->ClearClickHistory();
                        store->selection.SelectParent();
                        store->Notify();
                        std::vector<MenuEntry> items;
                        items.emplace_back(MenuItem(app::strings::sftp_open, [sftp, store, tasks, cur_path] {
                            RefreshRemoteDir(sftp, store, tasks, pssh::ParentRemotePath(cur_path));
                        }));
                        items.emplace_back(MenuSection{});
                        items.emplace_back(MenuItem(app::strings::sftp_mkdir, [dialogs, sftp, store, tasks, toast] {
                            PromptNewFolder(dialogs, sftp, store, tasks, toast);
                        }));
                        items.emplace_back(MenuItem(app::strings::sftp_upload, trigger_upload_picker));
                        items.emplace_back(
                            MenuItem(app::strings::sftp_select_all, select_all_visible)
                                .Enabled(!shared_paths->empty()));
                        items.emplace_back(MenuItem(app::strings::sftp_refresh, [sftp, store, tasks, cur_path] {
                            RefreshRemoteDir(sftp, store, tasks, cur_path);
                        }));
                        menu.ShowAt(pos, std::move(items), fluent ? MenuOptions{.width = 176.0F} : MenuOptions{});
                    })
                .Key("sftp:parent");
        }

        const pssh::SftpEntry& entry = (*shared_entries)[row_idx - parent_offset];
        const bool is_dir = entry.kind == pssh::SftpEntryKind::Directory;
        const bool is_link = entry.kind == pssh::SftpEntryKind::Symlink;
        const bool is_file = entry.kind == pssh::SftpEntryKind::File;
        const bool selected = store->selection.IsSelected(entry.full_path);
        const std::string size_text = is_dir ? std::string("—") : FormatByteSize(entry.size);
        const std::string perm_text = FormatPosixPermissions(entry.kind, entry.permissions);
        const std::string mtime_text = FormatRemoteMtime(entry.mtime);

        View name_cell = Row {
            GlyphIcon(
                is_dir ? app::images::icon_folder : app::images::icon_file,
                16.5F,
                is_dir ? colors.primary : (is_link ? colors.on_tertiary_container : colors.on_surface_variant)),
            Text(entry.name)
                .Style(name_style)
                .LineLimit(1)
                .With(Grow(1.0F)),
            (is_dir || is_link) ? open_folder(entry.full_path) : View{},
        }.With(Grow(2.5F), Spacing(8.0F), CrossAlign(CrossAxisAlignment::Center));

        return Row {
            std::move(name_cell),
            Text(size_text)
                .Style({fonts.Mono(11.5F), colors.on_surface_variant})
                .LineLimit(1)
                .With(Frame{.width = pal.fluent ? 96.0F : 84.0F}),
            is_compact
                ? View{}
                : View(Text(perm_text)
                           .Style({fonts.Mono(11.0F), pal.text_muted})
                           .LineLimit(1)
                           .With(Frame{.width = pal.fluent ? 112.0F : 96.0F})),
            is_compact
                ? View{}
                : View(Text(mtime_text)
                           .Style({fonts.Mono(11.0F), pal.text_muted})
                           .LineLimit(1)
                           .With(Frame{.width = pal.fluent ? 144.0F : 132.0F})),
            Row {
                IconActionButton(
                    app::images::icon_download,
                    app::strings::sftp_download,
                    [sftp, store, picker, application, app_tasks, window, toast, entry] {
                        StartDownloadEntries(
                            sftp, store, picker, application, app_tasks, window, toast,
                            std::vector<pssh::SftpEntry>{entry});
                    },
                    IconButtonSize::Compact),
                IconActionButton(
                    app::images::icon_edit,
                    app::strings::sftp_rename,
                    [dialogs, sftp, store, tasks, toast, entry] {
                        PromptRenameEntry(dialogs, sftp, store, tasks, toast, entry);
                    },
                    IconButtonSize::Compact),
                IconActionButton(
                    app::images::icon_delete,
                    app::strings::action_delete,
                    [dialogs, sftp, store, tasks, toast, entry] {
                        PromptDeleteEntries(
                            dialogs, sftp, store, tasks, toast, std::vector<pssh::SftpEntry>{entry});
                    },
                    IconButtonSize::Compact,
                    false,
                    true,
                    true),
            }.With(
                Frame{.width = pal.fluent ? 96.0F : 88.0F},
                Spacing(2.0F),
                MainAlign(MainAxisAlignment::End),
                CrossAlign(CrossAxisAlignment::Center)),
        }
            .With(
                Frame{.height = 36.0F},
                Padding(EdgeInsets::Symmetric(12.0F, 4.0F)),
                Spacing(10.0F),
                CrossAlign(CrossAxisAlignment::Center),
                Background(selected ? pal.accent_soft : Color::Transparent()),
                row_border,
                Indication{
                    .hover = IndicationLayer{
                        .fill = selected
                            ? SftpAlpha(colors.primary, dark ? 0.08F : 0.05F)
                            : SftpAlpha(colors.on_surface, 0.05F),
                        .placement = IndicationPlacement::BehindContent,
                    },
                    .press = IndicationLayer{
                        .fill = SftpAlpha(colors.on_surface, 0.10F),
                        .placement = IndicationPlacement::BehindContent,
                    },
                },
                Semantics{.selected = selected})
            .With(MultiTapGesture{.maximum_interval = std::chrono::milliseconds(500)})
            .On<ViewEvents::PointerIntercept>([ptr_state](const PointerEvent& event) {
                return ptr_state->Observe(event);
            })
            .On<MultiTapEvents::Recognized>([ptr_state](const MultiTapEvent&) {
                ptr_state->recognized = true;
            })
            .OnClick([dialogs, sftp, store, application, tasks, toast, ptr_state, list_focus,
                      entry, is_dir, is_link, is_file, shared_paths] {
                (void)list_focus.RequestFocus(false);
                KeyModifiers mods{};
                if (ptr_state->Consume(entry.full_path, mods)) {
                    if (is_dir || is_link) {
                        RefreshRemoteDir(sftp, store, tasks, entry.full_path);
                    } else if (is_file) {
                        OpenRemoteTextFile(dialogs, sftp, store, application, tasks, toast, entry);
                    }
                    return;
                }
                const bool toggle_multi = HasPrimaryShortcutModifier(mods);
                const bool range_select = mods.shift;
                store->selection.ClickEntry(entry.full_path, toggle_multi, range_select, *shared_paths);
                store->Notify();
            })
            .On<ViewEvents::ContextMenuRequested>(
                [menu, dialogs, sftp, store, picker, application, app_tasks, tasks, window, toast,
                 ptr_state, list_focus, entry, shared_entries, shared_paths, select_all_visible, fluent = pal.fluent](Point pos) {
                    (void)list_focus.RequestFocus(false);
                    ptr_state->ClearClickHistory();
                    store->selection.PrepareContextMenu(entry.full_path);
                    store->Notify();

                    std::vector<pssh::SftpEntry> targets =
                        CollectSelectedVisibleEntries(store->selection, *shared_entries);
                    if (targets.empty()) {
                        targets.push_back(entry);
                    }
                    const std::size_t target_count = targets.size();
                    const bool single_navigable = target_count == 1U &&
                        (targets.front().kind == pssh::SftpEntryKind::Directory ||
                         targets.front().kind == pssh::SftpEntryKind::Symlink);
                    const bool single_file = target_count == 1U &&
                        targets.front().kind == pssh::SftpEntryKind::File;

                    std::vector<MenuEntry> items;
                    if (single_navigable) {
                        const std::string nav_path = targets.front().full_path;
                        items.emplace_back(MenuItem(app::strings::sftp_open, [sftp, store, tasks, nav_path] {
                            RefreshRemoteDir(sftp, store, tasks, nav_path);
                        }));
                    } else if (single_file) {
                        const pssh::SftpEntry target_file = targets.front();
                        items.emplace_back(MenuItem(
                            app::strings::sftp_open,
                            [dialogs, sftp, store, application, tasks, toast, target_file] {
                                OpenRemoteTextFile(dialogs, sftp, store, application, tasks, toast, target_file);
                            }));
                    }

                    StringVariant download_label = target_count > 1U
                        ? StringVariant::Format(app::strings::sftp_download_multi_fmt, target_count)
                        : StringVariant(app::strings::sftp_download);
                    items.emplace_back(MenuItem(
                        std::move(download_label),
                        [sftp, store, picker, application, app_tasks, window, toast, targets] {
                            StartDownloadEntries(
                                sftp, store, picker, application, app_tasks, window, toast, targets);
                        }));

                    items.emplace_back(
                        MenuItem(
                            app::strings::sftp_rename,
                            [dialogs, sftp, store, tasks, toast, single = targets.front()] {
                                PromptRenameEntry(dialogs, sftp, store, tasks, toast, single);
                            })
                            .Enabled(target_count == 1U));

                    items.emplace_back(MenuItem(
                        app::strings::sftp_copy_path,
                        [application, toast, targets] {
                            CopyEntryPathsToClipboard(application, toast, targets);
                        }));

                    items.emplace_back(MenuSection{});
                    items.emplace_back(
                        MenuItem(app::strings::sftp_select_all, select_all_visible)
                            .Enabled(!shared_paths->empty()));

                    items.emplace_back(MenuSection{});
                    StringVariant delete_label = target_count > 1U
                        ? StringVariant::Format(app::strings::sftp_delete_multi_fmt, target_count)
                        : StringVariant(app::strings::action_delete);
                    items.emplace_back(MenuItem(
                        std::move(delete_label),
                        [dialogs, sftp, store, tasks, toast, targets] {
                            PromptDeleteEntries(dialogs, sftp, store, tasks, toast, targets);
                        }));

                    menu.ShowAt(pos, std::move(items), fluent ? MenuOptions{.width = 184.0F} : MenuOptions{});
                })
            .Key(entry.full_path);
    };

    std::vector<View> transfer_rows;
    for (const auto& t : cur.transfers) {
        StringVariant status_text;
        if (t.error == "ERR_SAVE_FAILED") {
            status_text = StringVariant(app::strings::sftp_save_failed);
        } else if (!t.error.empty()) {
            status_text = StringVariant(t.error);
        } else if (t.finished) {
            status_text = StringVariant::Format(app::strings::sftp_done_fmt, FormatByteSize(t.transferred));
        } else if (t.total > 0) {
            status_text = StringVariant(FormatByteSize(t.transferred) + " / " + FormatByteSize(t.total));
        } else {
            status_text = StringVariant(FormatByteSize(t.transferred));
        }
        const Color dir_col = !t.error.empty() ? colors.error : (t.finished ? pal.success : colors.primary);
        transfer_rows.push_back(Row {
            GlyphIcon(t.upload ? app::images::icon_upload : app::images::icon_download, 12.5F, dir_col),
            Text(t.name)
                .Style({fonts.Ui(11.5F), colors.on_surface})
                .LineLimit(1)
                .With(Grow(1.0F)),
            Text(std::move(status_text))
                .Style({fonts.Mono(10.5F), t.error.empty() ? pal.text_muted : colors.error}),
            (!t.finished && t.cancel_flag)
                ? IconActionButton(
                      app::images::icon_close,
                      app::strings::sftp_cancel,
                      [flag = t.cancel_flag] {
                          flag->store(true, std::memory_order_release);
                      },
                      IconButtonSize::Compact)
                : View{},
        }.With(
            Padding(EdgeInsets::Symmetric(8.0F, 4.0F)),
            Spacing(6.0F),
            CrossAlign(CrossAxisAlignment::Center),
            CornerRadius(6.0F),
            Background(colors.surface_container))
         .Key(t.id));
    }

    const TextStyle col_hd{fonts.Ui(11.0F).WithWeight(FontWeight::Medium), pal.text_muted};
    View table_header = Row {
        Text(app::strings::sftp_col_name).Style(col_hd).LineLimit(1).With(Grow(2.5F)),
        Text(app::strings::sftp_col_size).Style(col_hd).LineLimit(1).With(Frame{.width = pal.fluent ? 96.0F : 84.0F}),
        is_compact ? View{} : View(Text(app::strings::sftp_col_perms).Style(col_hd).LineLimit(1).With(Frame{.width = pal.fluent ? 112.0F : 96.0F})),
        is_compact ? View{} : View(Text(app::strings::sftp_col_mtime).Style(col_hd).LineLimit(1).With(Frame{.width = pal.fluent ? 144.0F : 132.0F})),
        Text(app::strings::sftp_col_actions).Style(col_hd).Align(TextAlign::Trailing).LineLimit(1).With(Frame{.width = pal.fluent ? 96.0F : 88.0F}),
    }.With(
        Frame{.height = 28.0F},
        Padding(EdgeInsets::Symmetric(12.0F, 0.0F)),
        Spacing(10.0F),
        CrossAlign(CrossAxisAlignment::Center),
        Background(pal.panel_bg))
     .OnClick([list_focus] {
         (void)list_focus.RequestFocus(false);
     });

    View toolbar = Row {
        GlyphIcon(app::images::icon_sftp, 14.5F, colors.on_tertiary_container),
        is_compact
            ? View{}
            : View(Text(app::strings::session_sftp_files)
                       .Style({fonts.Ui(12.0F).WithWeight(FontWeight::SemiBold), colors.on_surface})),
        IconActionButton(
            app::images::icon_up,
            app::strings::sftp_up,
            [sftp, store, tasks, cur_path] {
                RefreshRemoteDir(sftp, store, tasks, pssh::ParentRemotePath(cur_path));
            },
            IconButtonSize::Compact),
        TextField(inputs.path)
            .OnChanged([bar_inputs](const TextEditingValue& v) {
                bar_inputs.Update([v](SftpToolbarInputs& b) { b.path = v; });
            })
            .OnSubmitted([sftp, store, bar_inputs, tasks] {
                RefreshRemoteDir(sftp, store, tasks, bar_inputs.Get().path.text);
            })
            .With(Grow(1.0F)),
        is_compact
            ? View{}
            : View(TextField(inputs.filter)
                       .LeadingIcon(app::images::icon_search)
                       .Placeholder(app::strings::sftp_filter_placeholder)
                       .OnChanged([bar_inputs](const TextEditingValue& v) {
                           bar_inputs.Update([v](SftpToolbarInputs& b) { b.filter = v; });
                       })
                       .With(Frame{.width = 160.0F})),
        IconActionButton(
            app::images::icon_folder,
            app::strings::sftp_mkdir,
            [dialogs, sftp, store, tasks, toast] {
                PromptNewFolder(dialogs, sftp, store, tasks, toast);
            },
            IconButtonSize::Compact),
        IconActionButton(
            app::images::icon_upload,
            app::strings::sftp_upload,
            trigger_upload_picker,
            IconButtonSize::Compact),
        IconActionButton(
            app::images::icon_refresh,
            app::strings::sftp_refresh,
            [sftp, store, tasks, cur_path] {
                RefreshRemoteDir(sftp, store, tasks, cur_path);
            },
            IconButtonSize::Compact),
        on_close
            ? IconActionButton(app::images::icon_close, app::strings::action_hide_sftp, on_close, IconButtonSize::Compact)
            : View{},
    }.With(
        pal.fluent ? Frame{.height = 36.0F} : Frame{},
        Padding(EdgeInsets::Symmetric(12.0F, 4.0F)),
        Spacing(7.0F),
        CrossAlign(CrossAxisAlignment::Center),
        Background(pal.panel_bg));

    View transfer_footer = View{};
    if (!transfer_rows.empty()) {
        transfer_footer = Column {
            Divider(),
            Row {
                Text(app::strings::sftp_transfers)
                    .Style({fonts.Ui(11.0F).WithWeight(FontWeight::SemiBold), pal.text_muted})
                    .With(Grow(1.0F)),
                IconActionButton(
                    app::images::icon_delete,
                    app::strings::sftp_clear_done,
                    [store] {
                        std::erase_if(store->transfers, [](const TransferItem& item) {
                            return item.finished;
                        });
                        store->Notify();
                    },
                    IconButtonSize::Compact),
            }.With(Padding(EdgeInsets::Symmetric(12.0F, 4.0F)), CrossAlign(CrossAxisAlignment::Center)),
            ScrollPane(
                Column(std::move(transfer_rows))
                    .With(Padding(EdgeInsets::Symmetric(12.0F, 4.0F)), Spacing(4.0F),
                          CrossAlign(CrossAxisAlignment::Stretch)))
                .With(Frame{.height = 76.0F}),
        }.With(CrossAlign(CrossAxisAlignment::Stretch), Background(pal.panel_bg));
    }

    // 列表与各行使用稳定标识，保持滚动位置和选择状态
    View list_area = Column {
        VirtualList(total_row_count, std::move(build_virtual_row))
            .Controller(scroll_ctl)
            .ItemExtent(36.0F)
            .CacheExtent(360.0F)
            .With(
                Grow(1.0F),
                CrossAlign(CrossAxisAlignment::Stretch),
                Background(colors.background),
                ScrollBar{},
                ScrollPhysics{.overscroll = OverscrollMode::Disabled})
            .Key("sftp_vlist"),
    }
        .With(
            Grow(1.0F),
            CrossAlign(CrossAxisAlignment::Stretch),
            Background(colors.background),
            Focusable(true),
            list_focus)
        .OnClick([store, ptr_state, list_focus] {
            (void)list_focus.RequestFocus(false);
            ptr_state->ClearClickHistory();
            if (!store->selection.selected.empty()) {
                store->selection.Clear();
                store->Notify();
            }
        })
        .On<ViewEvents::ContextMenuRequested>([store, ptr_state, list_focus, open_directory_menu](Point pos) {
            (void)list_focus.RequestFocus(false);
            ptr_state->ClearClickHistory();
            if (!store->selection.selected.empty()) {
                store->selection.Clear();
                store->Notify();
            }
            open_directory_menu(pos);
        })
        .On<ViewEvents::KeyIntercept>(
            [dialogs, sftp, store, application, tasks, toast, cur_path, has_parent_row,
             visible_entries, visible_paths](const KeyEvent& event) {
                if (event.type != KeyEventType::Down) {
                    return false;
                }
                if (HasPrimaryShortcutModifier(event.modifiers) &&
                    !event.modifiers.shift &&
                    !event.modifiers.alt &&
                    event.key == Key::A) {
                    store->selection.SelectAll(visible_paths);
                    store->Notify();
                    return true;
                }
                if (!HasNoSelectionModifiers(event.modifiers)) {
                    return false;
                }
                if (event.key == Key::Escape) {
                    if (store->selection.selected.empty()) {
                        return false;
                    }
                    store->selection.Clear();
                    store->Notify();
                    return true;
                }
                if (event.key == Key::Enter || event.key == Key::NumpadEnter) {
                    if (store->selection.IsParentSelected() && has_parent_row) {
                        RefreshRemoteDir(sftp, store, tasks, pssh::ParentRemotePath(cur_path));
                        return true;
                    }
                    const auto selected = CollectSelectedVisibleEntries(store->selection, visible_entries);
                    if (selected.size() == 1U) {
                        if (selected.front().kind == pssh::SftpEntryKind::Directory ||
                            selected.front().kind == pssh::SftpEntryKind::Symlink) {
                            RefreshRemoteDir(sftp, store, tasks, selected.front().full_path);
                            return true;
                        }
                        if (selected.front().kind == pssh::SftpEntryKind::File) {
                            OpenRemoteTextFile(dialogs, sftp, store, application, tasks, toast, selected.front());
                            return true;
                        }
                    }
                    return false;
                }
                if (event.key == Key::Delete) {
                    const auto selected = CollectSelectedVisibleEntries(store->selection, visible_entries);
                    if (selected.empty()) {
                        return false;
                    }
                    PromptDeleteEntries(dialogs, sftp, store, tasks, toast, selected);
                    return true;
                }
                if (event.key == Key::F2) {
                    const auto selected = CollectSelectedVisibleEntries(store->selection, visible_entries);
                    if (selected.size() != 1U) {
                        return false;
                    }
                    PromptRenameEntry(dialogs, sftp, store, tasks, toast, selected.front());
                    return true;
                }
                return false;
            })
        .Key("sftp_list_area");

    std::vector<View> panel_parts;
    panel_parts.push_back(Theme {
        SftpToolbarTheme(field_style, pal.fluent),
        std::move(toolbar),
    }.Key("sftp_toolbar"));
    panel_parts.push_back(Divider().Key("sftp_div_top"));
    if (!cur.error.empty()) {
        panel_parts.push_back(
            Text(cur.error)
                .Style({fonts.Ui(11.5F), colors.error})
                .With(Padding(EdgeInsets::Symmetric(12.0F, 4.0F)))
                .Key("sftp_error_banner"));
    }
    panel_parts.push_back(std::move(table_header).Key("sftp_table_header"));
    panel_parts.push_back(Divider().Key("sftp_div_header"));
    panel_parts.push_back(std::move(list_area));
    if (transfer_footer) {
        panel_parts.push_back(std::move(transfer_footer).Key("sftp_transfer_footer"));
    }

    return Column(std::move(panel_parts))
        .With(
            Grow(1.0F),
            CrossAlign(CrossAxisAlignment::Stretch),
            Background(colors.background),
            FileDropTarget::Accepts())
        .On<FileDropEvents::Dropped>([sftp, store, app_tasks, window, toast](
                                         const std::vector<FileReference>& files, const ExternalDropEvent&) {
            StartUploadFiles(sftp, store, app_tasks, window, toast, files);
        });
}

} // namespace paniterm::ui
