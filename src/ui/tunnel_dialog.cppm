export module paniterm.ui.tunnel_dialog;

import std;
import huxerui;
import app.resources;
import paniterm.log;
import paniterm.settings;
import paniterm.ssh;
import paniterm.workspace;
import paniterm.ui.connect;
import paniterm.ui.icons;
import paniterm.ui.kit;
import paniterm.ui.palette;
import paniterm.ui.windows;

using namespace huxerui;
namespace pssh = paniterm::ssh;
namespace ps = paniterm::session;
namespace plog = paniterm::log;

namespace paniterm::ui {

struct TunnelDialogDraft {
    pssh::TunnelKind kind = pssh::TunnelKind::LocalForward;
    TextEditingValue listen_host = TextEditingValue::FromText("127.0.0.1");
    TextEditingValue listen_port = TextEditingValue::FromText("8080");
    TextEditingValue target_host = TextEditingValue::FromText("127.0.0.1");
    TextEditingValue target_port = TextEditingValue::FromText("80");
};

std::string FormatTunnelRule(const pssh::SshTunnelRule& r) {
    const std::string host = r.listen_host.empty() ? std::string("127.0.0.1") : r.listen_host;
    if (r.kind == pssh::TunnelKind::DynamicSocks5) {
        return "SOCKS5 (-D)  " + host + ":" + std::to_string(r.listen_port);
    }
    return "Local (-L)   " + host + ":" + std::to_string(r.listen_port) +
           " -> " + r.target_host + ":" + std::to_string(r.target_port);
}

// 端口转发应用内弹窗内容：顶部头部带刷新动作，底部新增表单固定两行输入框高度，切换本地 (-L) 与 SOCKS5 (-D) 时尺寸与控件坐标零跳变
[[huxerui::composable]]
View TunnelsDialogContent(
    DialogContext ctx,
    std::shared_ptr<pssh::SshTunnelManager> manager,
    std::vector<pssh::SshTunnelRule> initial_rules,
    std::function<void()> on_changed = {}) {
    const ThemeSpec& theme = UseTheme();
    const PanitermFonts& fonts = UseEnvironment<PanitermFonts>();
    const ColorScheme& colors = theme.colors;
    const PanitermPalette pal = BuildPanitermPalette(theme.brightness);
    const TaskScope tasks = UseTaskScope();
    const ToastHandle toast = UseToast();

    const State<std::vector<pssh::SshTunnelRule>> rules = UseState(std::move(initial_rules));
    const State<std::vector<pssh::ActiveTunnelInfo>> active =
        UseState(manager ? manager->ListActiveTunnels() : std::vector<pssh::ActiveTunnelInfo>{});
    const State<TunnelDialogDraft> draft_state = UseState(TunnelDialogDraft{});

    const TunnelDialogDraft& draft = draft_state;
    auto sync_active = [manager, active, on_changed] {
        if (manager) {
            active = manager->ListActiveTunnels();
        }
        if (on_changed) {
            on_changed();
        }
    };

    std::vector<pssh::SshTunnelRule> merged = rules.Get();
    const auto active_list = active.Get();
    for (const auto& a : active_list) {
        const bool seen = std::ranges::any_of(merged, [&](const pssh::SshTunnelRule& r) {
            return r.id == a.id;
        });
        if (!seen) {
            merged.push_back(pssh::SshTunnelRule{
                .id = a.id,
                .kind = a.kind,
                .listen_host = a.listen_host,
                .listen_port = a.bound_port,
                .target_host = a.target_host,
                .target_port = a.target_port,
            });
        }
    }

    std::vector<View> row_views;
    for (const auto& rule : merged) {
        const auto act_it = std::ranges::find(active_list, rule.id, &pssh::ActiveTunnelInfo::id);
        const bool running = act_it != active_list.end();
        const std::string status_str = running
            ? ("  ·  " + UseString(StringVariant::Format(app::strings::tunnel_conns_fmt, act_it->active_connections)))
            : std::string{};
        const std::string err_str = (running && !act_it->last_error.empty()) ? act_it->last_error : std::string{};

        std::vector<View> text_lines;
        text_lines.push_back(
            Text(FormatTunnelRule(rule) + status_str)
                .Style({fonts.Mono(12.0F), colors.on_surface})
                .LineLimit(1));
        if (!err_str.empty()) {
            text_lines.push_back(Text(err_str).Style({fonts.Ui(11.5F), colors.error}).LineLimit(2));
        }

        row_views.push_back(Column {
            Row {
                StatusDot(running ? pal.success : colors.on_surface_variant, 7.5F),
                Column(std::move(text_lines)).With(Grow(1.0F), Spacing(2.0F)),
                ActionButton(
                    running ? app::strings::tunnel_stop : app::strings::tunnel_start,
                    [manager, tasks, toast, sync_active, rule, running] {
                        if (!manager) {
                            return;
                        }
                        tasks.Launch([manager, toast, sync_active, rule, running]() mutable -> Task<void> {
                            if (running) {
                                (void)co_await manager->StopTunnelAsync(rule.id);
                                plog::LogInfo("tunnel", "Stopped tunnel " + FormatTunnelRule(rule));
                                sync_active();
                                co_return;
                            }
                            auto res = co_await manager->StartTunnelAsync(rule);
                            if (!res.Succeeded()) {
                                plog::LogError("tunnel", "Failed to start tunnel " + FormatTunnelRule(rule) +
                                                             ": " + res.Error().message);
                                toast.Show(StringVariant(res.Error().message));
                            } else {
                                plog::LogInfo("tunnel", "Started tunnel " + FormatTunnelRule(rule));
                            }
                            sync_active();
                        });
                    },
                    running ? ActionTone::Danger : ActionTone::Secondary),
                IconActionButton(
                    IconGlyph::Delete,
                    app::strings::action_delete,
                    [manager, tasks, rules, sync_active, rule_id = rule.id, running] {
                        rules.Update([rule_id](std::vector<pssh::SshTunnelRule>& list) {
                            std::erase_if(list, [&](const pssh::SshTunnelRule& item) {
                                return item.id == rule_id;
                            });
                        });
                        if (running && manager) {
                            tasks.Launch([manager, sync_active, rule_id]() -> Task<void> {
                                (void)co_await manager->StopTunnelAsync(rule_id);
                                sync_active();
                            });
                        }
                    },
                    IconButtonSize::Compact,
                    false,
                    true,
                    true),
            }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Center)),
        }.With(
            Padding(11.0F),
            CornerRadius(theme.shapes.medium),
            Background(colors.surface_container),
            Border{pal.border_subtle, 1.0F})
         .Key(rule.id));
    }
    if (row_views.empty()) {
        row_views.push_back(
            Text(app::strings::tunnel_empty)
                .Style({fonts.Ui(12.5F), colors.on_surface_variant})
                .With(Padding(EdgeInsets::Symmetric(4.0F, 8.0F))));
    }

    const bool is_local = draft.kind == pssh::TunnelKind::LocalForward;
    View header = DialogHeader(
        app::strings::tunnels_title,
        [ctx] {
            (void)ctx.Dismiss();
        },
        IconActionButton(
            IconGlyph::Refresh,
            app::strings::discover_refresh,
            [sync_active] {
                sync_active();
            },
            IconButtonSize::Toolbar),
        IconGlyph::Network);

    View body = Column {
        ScrollPane(
            Column(std::move(row_views)).With(Spacing(6.0F), CrossAlign(CrossAxisAlignment::Stretch)),
            260.0F)
            .With(Grow(1.0F))
            .Key("tunnel_rules_scroll"),
        Divider(),
        GlyphSegmentedBar(
            std::vector<GlyphSegmentItem>{
                {.label = app::strings::tunnel_kind_local},
                {.label = app::strings::tunnel_kind_socks5},
            },
            is_local ? std::size_t{0} : std::size_t{1},
            [draft_state](std::size_t idx) {
                draft_state.Update([idx](TunnelDialogDraft& d) {
                    if (idx == 0) {
                        d.kind = pssh::TunnelKind::LocalForward;
                        if (d.listen_port.text == "1080") {
                            d.listen_port = TextEditingValue::FromText("8080");
                        }
                    } else {
                        d.kind = pssh::TunnelKind::DynamicSocks5;
                        if (d.listen_port.text == "8080") {
                            d.listen_port = TextEditingValue::FromText("1080");
                        }
                    }
                });
            }),
        Row {
            TextField(draft.listen_host)
                .Placeholder(app::strings::tunnel_listen_host)
                .Variant(TextFieldVariant::Outlined)
                .OnChanged([draft_state](const TextEditingValue& v) {
                    draft_state.Update([v](TunnelDialogDraft& d) {
                        d.listen_host = v;
                    });
                })
                .With(Grow(1.0F)),
            TextField(draft.listen_port)
                .Placeholder(app::strings::tunnel_listen_port)
                .Variant(TextFieldVariant::Outlined)
                .OnChanged([draft_state](const TextEditingValue& v) {
                    draft_state.Update([v](TunnelDialogDraft& d) {
                        d.listen_port = v;
                    });
                })
                .With(Frame{.width = 96.0F}),
        }.With(Spacing(8.0F)),
        // 固定保留远端目标地址行槽位，SOCKS5 模式下置灰禁用，确保切换模式时分段栏与输入框不发生任何位移
        Row {
            TextField(draft.target_host)
                .Placeholder(app::strings::tunnel_target_host)
                .Variant(TextFieldVariant::Outlined)
                .OnChanged([draft_state](const TextEditingValue& v) {
                    draft_state.Update([v](TunnelDialogDraft& d) {
                        d.target_host = v;
                    });
                })
                .With(Grow(1.0F)),
            TextField(draft.target_port)
                .Placeholder(app::strings::tunnel_target_port)
                .Variant(TextFieldVariant::Outlined)
                .OnChanged([draft_state](const TextEditingValue& v) {
                    draft_state.Update([v](TunnelDialogDraft& d) {
                        d.target_port = v;
                    });
                })
                .With(Frame{.width = 96.0F}),
        }.With(
            Spacing(8.0F),
            Enabled(is_local),
            Opacity(is_local ? 1.0F : 0.36F)),
        Row {
            Spacer().With(Grow(1.0F)),
            ActionButton(
                app::strings::tunnel_add,
                [manager, tasks, rules, draft_state, toast, sync_active] {
                    const TunnelDialogDraft d = draft_state.Get();
                    pssh::SshTunnelRule next{
                        .id = pssh::MakeTunnelRuleId(),
                        .kind = d.kind,
                        .listen_host = d.listen_host.text.empty() ? std::string("127.0.0.1") : d.listen_host.text,
                        .listen_port = ParsePortOrDefault(d.listen_port.text, 0),
                        .target_host = d.target_host.text,
                        .target_port = ParsePortOrDefault(d.target_port.text, 0),
                        .auto_start = false,
                    };
                    if (!pssh::ValidateTunnelRule(next).ok) {
                        toast.Show(app::strings::tunnel_invalid);
                        return;
                    }
                    rules.Update([next](std::vector<pssh::SshTunnelRule>& list) {
                        list.push_back(next);
                    });
                    if (!manager) {
                        return;
                    }
                    tasks.Launch([manager, toast, sync_active, next]() mutable -> Task<void> {
                        auto res = co_await manager->StartTunnelAsync(next);
                        if (!res.Succeeded()) {
                            plog::LogError("tunnel", "Failed to start new tunnel " + FormatTunnelRule(next) +
                                                         ": " + res.Error().message);
                            toast.Show(StringVariant(res.Error().message));
                        } else {
                            plog::LogInfo("tunnel", "Added and started tunnel " + FormatTunnelRule(next));
                        }
                        sync_active();
                    });
                },
                ActionTone::Primary),
        },
    }.With(
        Grow(1.0F),
        Spacing(12.0F),
        CrossAlign(CrossAxisAlignment::Stretch));

    return DialogScaffold(
        std::move(header),
        std::move(body),
        {},
        DialogSize::Form,
        520.0F);
}

export void ShowTunnelsDialog(
    const DialogHandle& dialogs,
    std::shared_ptr<pssh::SshTunnelManager> manager,
    std::vector<pssh::SshTunnelRule> initial_rules,
    std::function<void()> on_changed = {}) {
    dialogs.Show(
        [manager = std::move(manager),
         initial_rules = std::move(initial_rules),
         on_changed = std::move(on_changed)](DialogContext ctx) -> View {
            return TunnelsDialogContent(ctx, manager, initial_rules, on_changed);
        });
}

// 统一收敛为应用内模态弹窗，不再创建独立操作系统窗口
export void OpenTunnelsWindow(
    const ApplicationHandle&,
    const DialogHandle& fallback_dialogs,
    const std::shared_ptr<ToolWindowRegistry>&,
    State<ps::AppSettings>,
    ps::TabId,
    std::string,
    std::string,
    std::shared_ptr<pssh::SshTunnelManager> manager,
    std::vector<pssh::SshTunnelRule> initial_rules,
    std::function<void()> on_changed = {}) {
    if (!manager) {
        return;
    }
    ShowTunnelsDialog(fallback_dialogs, std::move(manager), std::move(initial_rules), std::move(on_changed));
}

} // namespace paniterm::ui
