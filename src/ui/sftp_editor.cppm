export module paniterm.ui.sftp_editor;

import std;
import huxerui;
import app.resources;
import paniterm.log;
import paniterm.ssh;
import paniterm.workspace;
import paniterm.ui.icons;
import paniterm.ui.kit;
import paniterm.ui.palette;
import paniterm.ui.sftp_ops;

using namespace huxerui;
namespace pssh = paniterm::ssh;
namespace ps = paniterm::session;
namespace plog = paniterm::log;

namespace paniterm::ui {

namespace {

std::atomic<std::uint64_t> g_sftp_editor_seq{1};

// 包装编辑器状态且不定义 operator==，规避 Clang 23.1.6 跨模块 BMI State<TextEditingValue> 冲突
struct SftpTextEditorState {
    TextEditingValue value;
    std::string saved_baseline;
    bool has_utf8_bom = false;
    bool has_crlf = false;
    bool saving = false;
    std::string save_error;
};

std::string FormatEditorByteSize(std::uint64_t bytes) {
    if (bytes < 1024ULL) {
        return std::to_string(bytes) + " B";
    }
    if (bytes < 1024ULL * 1024ULL) {
        return std::to_string(bytes / 1024ULL) + " KB";
    }
    return std::to_string(bytes / (1024ULL * 1024ULL)) + " MB";
}

void ShowOpenRejectToast(const ToastHandle& toast, ps::SftpFileOpenReject reject) {
    switch (reject) {
        case ps::SftpFileOpenReject::BlacklistedName:
        case ps::SftpFileOpenReject::BinaryContent:
            toast.Show(app::strings::sftp_open_binary_blocked);
            break;
        case ps::SftpFileOpenReject::TooLarge:
            toast.Show(app::strings::sftp_open_too_large);
            break;
        case ps::SftpFileOpenReject::InvalidTextEncoding:
            toast.Show(app::strings::sftp_open_encoding_blocked);
            break;
        case ps::SftpFileOpenReject::None:
            break;
    }
}

[[huxerui::composable]]
View SftpTextEditorDialogContent(
    DialogContext ctx,
    std::shared_ptr<pssh::SftpClient> sftp,
    std::shared_ptr<SftpBrowserStore> store,
    ApplicationHandle application,
    pssh::SftpEntry entry,
    std::shared_ptr<const ps::DecodedSftpText> initial_doc) {
    const ThemeSpec& theme = UseTheme();
    const PanitermFonts& fonts = UseEnvironment<PanitermFonts>();
    const ColorScheme& colors = theme.colors;
    const PanitermPalette pal = BuildPanitermPalette(theme.brightness);
    const bool dark = theme.brightness == ThemeBrightness::Dark;
    const TaskScope dialog_tasks = UseTaskScope();
    const TaskScope app_tasks = UseApplicationTaskScope();
    const ToastHandle toast = UseToast();

    const State<SftpTextEditorState> state = UseState(SftpTextEditorState{
        .value = TextEditingValue::FromText(initial_doc->text),
        .saved_baseline = initial_doc->text,
        .has_utf8_bom = initial_doc->has_utf8_bom,
        .has_crlf = initial_doc->has_crlf,
    });
    const SftpTextEditorState cur = state.Get();
    const bool modified = cur.value.text != cur.saved_baseline;
    const std::string parent_dir = pssh::ParentRemotePath(entry.full_path);

    auto close_dialog = [ctx] {
        (void)ctx.Dismiss();
    };

    auto save_remote = [sftp, store, application, dialog_tasks, app_tasks, toast, state,
                        remote_path = entry.full_path, parent_dir] {
        const SftpTextEditorState snap = state.Get();
        if (!sftp || snap.saving || snap.value.text == snap.saved_baseline) {
            return;
        }
        state.Update([](SftpTextEditorState& s) {
            s.saving = true;
            s.save_error.clear();
        });

        const std::string next_baseline = snap.value.text;
        const std::string encoded = ps::EncodeSftpTextContent(
            next_baseline,
            snap.has_utf8_bom,
            snap.has_crlf);

        dialog_tasks.Launch([sftp, store, application, app_tasks, toast, state,
                             remote_path, parent_dir, next_baseline, encoded]() -> Task<void> {
            const AppDirectories dirs = application.Directories();
            (void)co_await dirs.temporary_directory.CreateDirectoriesAsync();
            const std::uint64_t seq = g_sftp_editor_seq.fetch_add(1U, std::memory_order_relaxed);
            const File temp_file = dirs.temporary_directory.Child(
                "paniterm-save-" + std::to_string(seq) + ".tmp");

            const auto* raw_begin = reinterpret_cast<const std::byte*>(encoded.data());
            Bytes payload(raw_begin, raw_begin + encoded.size());
            const bool wrote = co_await temp_file.WriteBytesAsync(std::move(payload));
            if (!wrote) {
                (void)temp_file.Delete();
                state.Update([](SftpTextEditorState& s) {
                    s.saving = false;
                    s.save_error = "Failed to stage temporary local file";
                });
                co_return;
            }

            auto up_res = co_await sftp->UploadLocalPathAsync(temp_file.Path(), remote_path);
            (void)temp_file.Delete();
            if (!up_res.Succeeded()) {
                const std::string err_msg = SafeErrorText(up_res.Error().message);
                plog::LogError("sftp", "Save remote text file failed for " + remote_path + ": " + err_msg);
                state.Update([err_msg](SftpTextEditorState& s) {
                    s.saving = false;
                    s.save_error = err_msg;
                });
                toast.Show(StringVariant(err_msg));
                co_return;
            }

            plog::LogInfo("sftp", "Saved remote text file " + remote_path +
                                      " (" + std::to_string(up_res.Value()) + " bytes)");
            state.Update([next_baseline](SftpTextEditorState& s) {
                s.saving = false;
                s.save_error.clear();
                s.saved_baseline = next_baseline;
            });
            toast.Show(app::strings::toast_sftp_file_saved);
            if (store && store->current_path == parent_dir) {
                RefreshRemoteDir(sftp, store, app_tasks, parent_dir);
            }
        });
    };

    TextFieldStyle editor_tf_style = UseEnvironment<TextFieldStyle>();
    editor_tf_style.variant = TextFieldVariant::Outlined;
    editor_tf_style.text_style = TextStyle{fonts.Mono(12.5F), colors.on_surface};
    editor_tf_style.padding = EdgeInsets::Symmetric(12.0F, 10.0F);
    editor_tf_style.outlined.background = dark ? pal.input_bg : pal.panel_bg;
    ThemeDefinition editor_tf_theme;
    editor_tf_theme.Set(std::move(editor_tf_style));

    View header_extra = modified
        ? ProtocolBadge(
              UseString(app::strings::sftp_editor_modified),
              pal.warning,
              pal.warning_container)
        : View{};

    std::vector<View> body_parts;
    body_parts.push_back(
        Row {
            Text(entry.full_path)
                .Style({fonts.Mono(11.5F), colors.on_surface_variant})
                .LineLimit(1)
                .With(Grow(1.0F)),
            Text(FormatEditorByteSize(static_cast<std::uint64_t>(cur.value.text.size())))
                .Style({fonts.Mono(11.0F), pal.text_muted})
                .LineLimit(1),
        }.With(
            Padding(EdgeInsets::Symmetric(10.0F, 6.0F)),
            Spacing(8.0F),
            CrossAlign(CrossAxisAlignment::Center),
            CornerRadius(6.0F),
            Background(colors.surface_container),
            Border{pal.border_subtle, 1.0F}));

    if (!cur.save_error.empty()) {
        body_parts.push_back(
            Text(cur.save_error)
                .Style({fonts.Ui(11.5F), colors.error})
                .LineLimit(2));
    }

    body_parts.push_back(
        Theme {
            std::move(editor_tf_theme),
            TextField(cur.value)
                .Variant(TextFieldVariant::Outlined)
                .LineLimits(TextFieldLineLimits::MultiLine(15, 15))
                .OnChanged([state](const TextEditingValue& next) {
                    state.Update([&next](SftpTextEditorState& s) {
                        s.value = next;
                    });
                }),
        });

    return DialogScaffold(
        DialogHeader(StringVariant(entry.name), close_dialog, std::move(header_extra), IconGlyph::File),
        Column(std::move(body_parts))
            .With(
                Spacing(10.0F),
                CrossAlign(CrossAxisAlignment::Stretch)),
        DialogActionsBar({
            ActionButton(app::strings::action_close, close_dialog, ActionTone::Secondary),
            ActionButton(
                cur.saving ? app::strings::sftp_editor_saving : app::strings::sftp_editor_save,
                save_remote,
                ActionTone::Primary,
                modified && !cur.saving),
        }),
        DialogSize::Large);
}

} // namespace

// 打开远端普通文本文件：先做文件名黑名单与大小上限预检，下载后再做二进制魔数/NUL/UTF-8 字节级校验，通过后弹出应用内编辑器
export void OpenRemoteTextFile(
    const DialogHandle& dialogs,
    const std::shared_ptr<pssh::SftpClient>& sftp,
    const std::shared_ptr<SftpBrowserStore>& store,
    const ApplicationHandle& application,
    const TaskScope& tasks,
    const ToastHandle& toast,
    pssh::SftpEntry entry) {
    if (!sftp || entry.kind != pssh::SftpEntryKind::File) {
        return;
    }

    const ps::SftpFileOpenReject precheck = ps::CheckSftpTextOpenPrecheck(entry.name, entry.size);
    if (precheck != ps::SftpFileOpenReject::None) {
        ShowOpenRejectToast(toast, precheck);
        return;
    }

    tasks.Launch([dialogs, sftp, store, application, toast, entry = std::move(entry)]() mutable -> Task<void> {
        const AppDirectories dirs = application.Directories();
        (void)co_await dirs.temporary_directory.CreateDirectoriesAsync();
        const std::uint64_t seq = g_sftp_editor_seq.fetch_add(1U, std::memory_order_relaxed);
        const File temp_file = dirs.temporary_directory.Child(
            "paniterm-open-" + std::to_string(seq) + ".tmp");

        auto cancel_flag = std::make_shared<std::atomic<bool>>(false);
        auto exceeded_limit = std::make_shared<std::atomic<bool>>(false);

        auto dl_res = co_await sftp->DownloadFileAsync(
            entry.full_path,
            temp_file,
            entry.size,
            [cancel_flag, exceeded_limit](pssh::TransferProgress p) {
                if (p.transferred > ps::kMaxSftpTextOpenBytes) {
                    exceeded_limit->store(true, std::memory_order_release);
                    cancel_flag->store(true, std::memory_order_release);
                }
            },
            cancel_flag);

        if (!dl_res.Succeeded()) {
            (void)temp_file.Delete();
            if (exceeded_limit->load(std::memory_order_acquire)) {
                ShowOpenRejectToast(toast, ps::SftpFileOpenReject::TooLarge);
                co_return;
            }
            const std::string err_msg = SafeErrorText(dl_res.Error().message);
            plog::LogError("sftp", "Open remote file failed for " + entry.full_path + ": " + err_msg);
            toast.Show(StringVariant(err_msg));
            co_return;
        }

        if (dl_res.Value() > ps::kMaxSftpTextOpenBytes) {
            (void)temp_file.Delete();
            ShowOpenRejectToast(toast, ps::SftpFileOpenReject::TooLarge);
            co_return;
        }

        auto read_res = co_await temp_file.ReadBytesAsync();
        (void)temp_file.Delete();
        if (!read_res.Succeeded()) {
            toast.Show(StringVariant(SafeErrorText(read_res.Error().message)));
            co_return;
        }

        const Bytes& raw_bytes = read_res.Value();
        std::span<const std::byte> byte_span(raw_bytes.data(), raw_bytes.size());
        const ps::SftpFileOpenReject content_check = ps::CheckSftpTextOpenContent(byte_span);
        if (content_check != ps::SftpFileOpenReject::None) {
            ShowOpenRejectToast(toast, content_check);
            co_return;
        }

        auto decoded = std::make_shared<const ps::DecodedSftpText>(ps::DecodeSftpTextContent(byte_span));
        dialogs.Show(
            [sftp,
             store,
             application,
             entry = std::move(entry),
             decoded = std::move(decoded)](DialogContext ctx) -> View {
                return SftpTextEditorDialogContent(ctx, sftp, store, application, entry, decoded);
            },
            DialogOptions{
                .dismiss_on_outside_press = false,
                .dismiss_on_cancel = true,
            });
    });
}

} // namespace paniterm::ui
