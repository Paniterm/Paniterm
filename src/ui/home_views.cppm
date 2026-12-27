export module paniterm.ui.home_views;

import std;
import huxerui;
import app.resources;
import paniterm.hosts;
import paniterm.workspace;
import paniterm.ui.icons;
import paniterm.ui.home_layout;
import paniterm.ui.fluent_theme;
import paniterm.ui.kit;
import paniterm.ui.palette;

using namespace huxerui;
namespace ps = paniterm::session;

namespace paniterm::ui {

namespace {

Color HomeViewAlpha(Color c, float alpha) noexcept {
    c.alpha = alpha;
    return c;
}

} // namespace

export std::string HomeHostTitle(const ps::SavedHost& h) {
    if (!h.name.empty()) return h.name;
    if (!h.host.empty()) return h.host;
    return h.id;
}

// 分组标题保留展开状态、主机数量与整行点击区域
[[huxerui::composable]]
export View HomeGroupHeaderRow(
    std::string group_label,
    std::size_t count,
    bool collapsed,
    std::function<void()> on_toggle) {
    const ThemeSpec& theme = UseTheme();
    const PanitermFonts& fonts = UseEnvironment<PanitermFonts>();
    const ColorScheme& colors = theme.colors;
    const auto& pal = UseEnvironment<PanitermPalette>();
    return Row {
        GlyphIcon(collapsed ? app::images::icon_chevron_right : app::images::icon_chevron_down, 13.0F, pal.text_muted),
        GlyphIcon(app::images::icon_folder, 13.5F, pal.text_muted),
        Text(std::move(group_label))
            .Style({fonts.Ui(12.5F).WithWeight(FontWeight::SemiBold), colors.on_surface_variant})
            .LineLimit(1),
        Text("(" + std::to_string(count) + ")")
            .Style({fonts.Mono(11.5F), pal.text_muted}),
        Spacer().With(Grow(1.0F)),
    }.With(
        Frame{.height = 30.0F},
        Padding(EdgeInsets::Symmetric(4.0F, 0.0F)),
        Spacing(6.0F),
        CrossAlign(CrossAxisAlignment::Center),
        CornerRadius(6.0F),
        Indication{
            .geometry = IndicationGeometry{.clip_corner_radii = CornerRadii{6.0F}},
            .hover = IndicationLayer{
                .fill = HomeViewAlpha(colors.on_surface, 0.05F),
                .placement = IndicationPlacement::BehindContent,
                .enter = TweenSpec{.duration = 0.12, .easing = Easing::EaseOut},
                .exit = TweenSpec{.duration = 0.18, .easing = Easing::EaseOut},
            },
        })
     .OnClick(std::move(on_toggle));
}

// 主机卡片：上方图标槽展示官方系统图标，左下角仅展示系统名称版本文字，右下角展示实时延迟
[[huxerui::composable]]
export View HomeHostCardItem(
    const ps::SavedHost& h,
    std::optional<int> rtt_ms,
    bool probing,
    std::optional<ps::TabId> open_tab_id,
    bool compact,
    std::function<void()> on_primary_click,
    std::function<void()> on_edit,
    std::function<void(ViewHandle)> on_more_anchor,
    std::function<void(Point)> on_more_menu,
    std::optional<bool> trusted = std::nullopt) {
    const ThemeSpec& theme = UseTheme();
    const PanitermFonts& fonts = UseEnvironment<PanitermFonts>();
    const ColorScheme& colors = theme.colors;
    const auto& pal = UseEnvironment<PanitermPalette>();
    const ViewHandle more_anchor = UseViewHandle();
    const bool is_connected = open_tab_id.has_value();
    const std::string title = HomeHostTitle(h);
    const std::string sub = h.username + " · " + h.host + ":" + std::to_string(h.port);
    const std::string os_text = OsDisplayLabel(h.os_kind, h.os_label);

    return Column {
        Row {
            Row {
                OsLogoIcon(h.os_kind, 20.0F),
            }.With(
                Frame{.width = 34.0F, .height = 34.0F},
                MainAlign(MainAxisAlignment::Center),
                CrossAlign(CrossAxisAlignment::Center),
                CornerRadius(pal.fluent ? 7.0F : 8.0F),
                Background(pal.icon_well),
                Border{pal.border_subtle, 1.0F}),
            Column {
                Row {
                    Text(title)
                        .Style({fonts.Ui(13.0F).WithWeight(FontWeight::SemiBold), colors.on_surface})
                        .LineLimit(1)
                        .With(Grow(1.0F)),
                    pal.fluent && h.protocol == ps::SessionProtocol::Sftp
                        ? ProtocolBadge("SFTP", colors.primary, pal.accent_soft) : View{},
                    is_connected
                        ? View(Row {
                                   StatusDot(pal.success, 6.0F),
                                   Text(app::strings::home_connected_tag)
                                       .Style({fonts.Ui(10.5F).WithWeight(FontWeight::Medium), pal.success}),
                               }.With(
                                   Padding(EdgeInsets::Symmetric(6.0F, 2.0F)),
                                   Spacing(4.0F),
                                   CrossAlign(CrossAxisAlignment::Center),
                                   CornerRadius(4.5F),
                                   Background(pal.success_container)))
                        : View{},
                }.With(Spacing(6.0F), CrossAlign(CrossAxisAlignment::Center)),
                Text(sub)
                    .Style({fonts.Mono(11.5F), pal.text_muted})
                    .LineLimit(1),
            }.With(Grow(1.0F), Spacing(2.0F), CrossAlign(CrossAxisAlignment::Stretch)),
            // 保持编辑与更多菜单按钮始终挂载，防止点击弹出菜单后卡片触发 Hover Leave 卸载 more_anchor 导致菜单瞬间关闭
            Row {
                IconActionButton(trusted ? app::images::icon_add : app::images::icon_edit,
                    trusted ? app::strings::system_ssh_save_session : app::strings::action_edit, on_edit, IconButtonSize::Compact),
                IconActionButton(
                    app::images::icon_more,
                    app::strings::action_more,
                    [on_more_anchor, more_anchor] {
                        if (on_more_anchor) on_more_anchor(more_anchor);
                    },
                    IconButtonSize::Compact)
                    .With(more_anchor),
            }.With(Spacing(2.0F), CrossAlign(CrossAxisAlignment::Center)),
        }.With(Spacing(10.0F), CrossAlign(CrossAxisAlignment::Center)),
        Divider(),
        Row {
            trusted ? ProtocolBadge(UseString(*trusted ? app::strings::system_ssh_trusted : app::strings::system_ssh_untrusted),
                    *trusted ? pal.success : pal.text_muted, *trusted ? pal.success_container : pal.surface_hover)
                : View(Text(os_text)
                .Style({fonts.Ui(11.5F), colors.on_surface_variant})
                .LineLimit(1)
                .With(Grow(1.0F))),
            trusted ? View(Spacer().With(Grow(1.0F))) : View{},
            LatencyBadge(rtt_ms, probing),
        }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Center)),
    }.With(
        (compact || pal.fluent) ? Frame{} : Frame{.width = 276.0F},
        Padding(EdgeInsets::Symmetric(14.0F, pal.fluent ? 14.0F : 12.0F)),
        Spacing(10.0F),
        CrossAlign(CrossAxisAlignment::Stretch),
        CornerRadius(pal.fluent ? 6.0F : 10.0F),
        Background(colors.surface_container),
        Border{is_connected ? pal.accent_border : pal.border_subtle, 1.0F},
        Indication{
            .geometry = IndicationGeometry{.clip_corner_radii = CornerRadii{pal.fluent ? 6.0F : 10.0F}},
            .hover = IndicationLayer{
                .fill = pal.surface_hover,
                .border = Border{is_connected ? pal.accent_border : pal.border_default, 1.0F},
                .placement = IndicationPlacement::BehindContent,
                .enter = TweenSpec{.duration = 0.12, .easing = Easing::EaseOut},
                .exit = TweenSpec{.duration = 0.18, .easing = Easing::EaseOut},
            },
            .press = IndicationLayer{
                .fill = HomeViewAlpha(colors.on_surface, 0.06F),
                .placement = IndicationPlacement::BehindContent,
                .enter = TweenSpec{.duration = 0.06, .easing = Easing::EaseOut},
                .exit = TweenSpec{.duration = 0.14, .easing = Easing::EaseOut},
            },
        })
     .OnClick(std::move(on_primary_click))
     .On<ViewEvents::ContextMenuRequested>(std::move(on_more_menu));
}

// 列表视图表头：严格对齐 7 列顺序 连接名称 | 操作系统 | 主机地址 | 用户名 | 实时延迟 | 状态 | 操作
[[huxerui::composable]]
export View HomeHostListHeader(bool system = false) {
    const ThemeSpec& theme = UseTheme();
    const PanitermFonts& fonts = UseEnvironment<PanitermFonts>();
    const auto& pal = UseEnvironment<PanitermPalette>();
    const TextStyle hs{fonts.Ui(11.5F).WithWeight(FontWeight::Medium), pal.text_muted};
    if (pal.fluent) {
        std::vector<View> labels;
        auto label = [&](StringResource text) {
            labels.push_back(Text(text).Style(hs).LineLimit(1));
        };
        label(app::strings::col_name);
        if (!system) label(app::strings::col_os);
        label(app::strings::col_host);
        label(app::strings::col_user);
        if (system) label(app::strings::col_trust);
        label(app::strings::col_latency);
        if (!system) label(app::strings::col_status);
        labels.push_back(Text(app::strings::col_actions).Style(hs).Align(TextAlign::Trailing).LineLimit(1));
        return HostTableLine(std::move(labels)).With(
            Frame{.height = 34.0F}, Padding(EdgeInsets::Symmetric(10.0F, 0.0F)), Background(pal.panel_bg));
    }
    return Row {
        Text(app::strings::col_name).Style(hs).LineLimit(1).With(Grow(2.2F)),
        Text(app::strings::col_os).Style(hs).LineLimit(1).With(Frame{.width = 128.0F}),
        Text(app::strings::col_host).Style(hs).LineLimit(1).With(Grow(1.5F)),
        Text(app::strings::col_user).Style(hs).LineLimit(1).With(Frame{.width = 104.0F}),
        Text(app::strings::col_latency).Style(hs).LineLimit(1).With(Frame{.width = 92.0F}),
        Text(app::strings::col_status).Style(hs).LineLimit(1).With(Frame{.width = 74.0F}),
        Text(app::strings::col_actions).Style(hs).Align(TextAlign::Trailing).LineLimit(1).With(Frame{.width = 114.0F}),
    }.With(
        Frame{.height = 34.0F},
        Padding(EdgeInsets::Symmetric(14.0F, 0.0F)),
        Spacing(12.0F),
        CrossAlign(CrossAxisAlignment::Center),
        Background(pal.panel_bg));
}

[[huxerui::composable]]
export View HomeHostListRow(
    const ps::SavedHost& h,
    std::optional<int> rtt_ms,
    bool probing,
    std::optional<ps::TabId> open_tab_id,
    std::function<void()> on_primary_click,
    std::function<void()> on_edit,
    std::function<void(ViewHandle)> on_more_anchor,
    std::function<void(Point)> on_more_menu,
    std::optional<bool> trusted = std::nullopt) {
    const ThemeSpec& theme = UseTheme();
    const PanitermFonts& fonts = UseEnvironment<PanitermFonts>();
    const ColorScheme& colors = theme.colors;
    const auto& pal = UseEnvironment<PanitermPalette>();
    const ViewHandle more_anchor = UseViewHandle();
    const bool is_connected = open_tab_id.has_value();
    const std::string title = HomeHostTitle(h);
    const std::string addr = h.host + ":" + std::to_string(h.port);
    const std::string os_text = OsDisplayLabel(h.os_kind, h.os_label);

    if (pal.fluent) {
        std::vector<View> cells;
        cells.push_back(Row {
            OsLogoIcon(h.os_kind, 18.0F),
            Text(title).Style({fonts.Ui(13.0F).WithWeight(FontWeight::Medium), colors.on_surface})
                .LineLimit(1).Overflow(TextOverflow::Ellipsis).With(Grow(1.0F)),
            h.protocol == ps::SessionProtocol::Sftp ? ProtocolBadge("SFTP", colors.primary, pal.accent_soft) : View{},
        }.With(Spacing(6.0F), CrossAlign(CrossAxisAlignment::Center), ClipChildren()));
        if (!trusted) {
            cells.push_back(Text(os_text).Style({fonts.Ui(12.0F), pal.text_muted}).LineLimit(1).Overflow(TextOverflow::Ellipsis));
        }
        cells.push_back(Text(addr).Style({fonts.Mono(12.0F), colors.on_surface}).LineLimit(1).Overflow(TextOverflow::Ellipsis));
        cells.push_back(Text(h.username).Style({fonts.Mono(12.0F), pal.text_muted}).LineLimit(1).Overflow(TextOverflow::Ellipsis));
        if (trusted) {
            cells.push_back(Row {
                ProtocolBadge(UseString(*trusted ? app::strings::system_ssh_trusted : app::strings::system_ssh_untrusted),
                    *trusted ? pal.success : pal.text_muted, *trusted ? pal.success_container : pal.surface_hover),
            });
        }
        cells.push_back(Row {LatencyBadge(rtt_ms, probing)}.With(ClipChildren()));
        if (!trusted) {
            cells.push_back(Text(is_connected ? app::strings::home_connected_tag : app::strings::home_disconnected_tag)
                .Style({fonts.Ui(12.0F).WithWeight(FontWeight::Medium), is_connected ? pal.success : pal.subtle_text})
                .LineLimit(1));
        }
        const bool switch_to = is_connected && !trusted;
        cells.push_back(Row {
            CompactToolButton(switch_to ? app::strings::home_switch_to : app::strings::action_ssh_connect,
                on_primary_click, std::nullopt, switch_to),
            IconActionButton(trusted ? app::images::icon_add : app::images::icon_edit,
                trusted ? app::strings::system_ssh_save_session : app::strings::action_edit, on_edit, IconButtonSize::Compact),
            IconActionButton(app::images::icon_more, app::strings::action_more,
                [on_more_anchor, more_anchor] { on_more_anchor(more_anchor); }, IconButtonSize::Compact).With(more_anchor),
        }.With(Spacing(3.0F), MainAlign(MainAxisAlignment::End), CrossAlign(CrossAxisAlignment::Center)));
        return HostTableLine(std::move(cells))
            .With(Frame{.height = 44.0F}, Padding(EdgeInsets::Symmetric(10.0F, 0.0F)),
                FluentFeedback(pal.surface_hover, pal.press, 0.0F))
            .OnClick(std::move(on_primary_click))
            .On<ViewEvents::ContextMenuRequested>(std::move(on_more_menu));
    }

    return Row {
        Row {
            OsLogoIcon(h.os_kind, 18.0F),
            Text(title)
                .Style({fonts.Ui(12.5F).WithWeight(FontWeight::SemiBold), colors.on_surface})
                .LineLimit(1)
                .With(Grow(1.0F)),
        }.With(Grow(2.2F), Spacing(9.0F), CrossAlign(CrossAxisAlignment::Center)),
        Text(os_text)
            .Style({fonts.Ui(12.0F), colors.on_surface_variant})
            .LineLimit(1)
            .With(Frame{.width = 128.0F}),
        Text(addr)
            .Style({fonts.Mono(12.0F), colors.on_surface})
            .LineLimit(1)
            .With(Grow(1.5F)),
        Text(h.username)
            .Style({fonts.Mono(12.0F), colors.on_surface_variant})
            .LineLimit(1)
            .With(Frame{.width = 104.0F}),
        Row {
            LatencyBadge(rtt_ms, probing),
        }.With(Frame{.width = 92.0F}, CrossAlign(CrossAxisAlignment::Center)),
        Text(is_connected ? app::strings::home_connected_tag : app::strings::home_disconnected_tag)
            .Style({fonts.Ui(12.0F).WithWeight(is_connected ? FontWeight::Medium : FontWeight::Regular),
                    is_connected ? pal.success : pal.text_muted})
            .LineLimit(1)
            .With(Frame{.width = 74.0F}),
        Row {
            CompactToolButton(
                is_connected ? app::strings::home_switch_to : app::strings::action_ssh_connect,
                on_primary_click,
                std::nullopt,
                is_connected),
            IconActionButton(app::images::icon_edit, app::strings::action_edit, on_edit, IconButtonSize::Compact),
            IconActionButton(
                app::images::icon_more,
                app::strings::action_more,
                [on_more_anchor, more_anchor] {
                    if (on_more_anchor) on_more_anchor(more_anchor);
                },
                IconButtonSize::Compact)
                .With(more_anchor),
        }.With(Frame{.width = 114.0F}, Spacing(4.0F), MainAlign(MainAxisAlignment::End),
               CrossAlign(CrossAxisAlignment::Center)),
    }.With(
        Frame{.min_height = 44.0F},
        Padding(EdgeInsets::Symmetric(14.0F, 6.0F)),
        Spacing(12.0F),
        CrossAlign(CrossAxisAlignment::Center),
        Background(colors.surface_container),
        Indication{
            .hover = IndicationLayer{
                .fill = pal.surface_hover,
                .placement = IndicationPlacement::BehindContent,
                .enter = TweenSpec{.duration = 0.12, .easing = Easing::EaseOut},
                .exit = TweenSpec{.duration = 0.18, .easing = Easing::EaseOut},
            },
            .press = IndicationLayer{
                .fill = HomeViewAlpha(colors.on_surface, 0.06F),
                .placement = IndicationPlacement::BehindContent,
                .enter = TweenSpec{.duration = 0.06, .easing = Easing::EaseOut},
                .exit = TweenSpec{.duration = 0.14, .easing = Easing::EaseOut},
            },
        })
     .OnClick(std::move(on_primary_click))
     .On<ViewEvents::ContextMenuRequested>(std::move(on_more_menu));
}

} // namespace paniterm::ui
