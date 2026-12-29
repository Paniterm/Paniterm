export module paniterm.ui.kit;

import std;
import huxerui;
import app.resources;
import paniterm.ui.icons;
import paniterm.ui.fluent_motion;
import paniterm.ui.palette;
import paniterm.ui.theme;

using namespace huxerui;

namespace paniterm::ui {

export enum class DialogSize {
    Compact,
    Form,
    Wide,
    Large,
};

export enum class ActionTone {
    Secondary,
    Primary,
    Danger,
    Ghost,
    DangerText,
};

export enum class IconButtonSize {
    Compact,
    TabClose,
    PaneClose,
    Toolbar,
    Field,
};

export struct DropdownOption {
    std::optional<ImageResource> icon;
    std::optional<Color> icon_color;
    std::string label;
    std::string key;
};

Color WithColorAlpha(Color c, float alpha) noexcept {
    c.alpha = alpha;
    return c;
}

// 表单和标签栏共享 SDK 的单轴滚动行为，按需构建的大列表单独使用 VirtualList
export ScrollView ScrollPane(View content, Axis axis = Axis::Vertical) {
    return ScrollView(std::move(content))
        .ScrollAxis(axis)
        .With(
            CrossAlign(axis == Axis::Vertical ? CrossAxisAlignment::Stretch : CrossAxisAlignment::Center),
            ScrollBar{},
            ScrollPhysics{.overscroll = OverscrollMode::Disabled});
}

// 图标按钮沿用 SDK 的交互和语义，仅为紧凑行、激活态和危险操作覆盖局部样式
[[huxerui::composable]]
export View IconActionButton(
    ImageResource icon,
    StringResource label,
    std::function<void()> on_click,
    IconButtonSize size = IconButtonSize::Toolbar,
    bool active = false,
    bool enabled = true,
    bool danger = false) {
    const auto& colors = UseTheme().colors;
    const auto& defaults = UseEnvironment<IconButtonStyle>();
    View button = IconButton(icon, label)
        .OnClick(std::move(on_click))
        .With(Enabled(enabled), Tooltip(label));
    const auto& pal = UseEnvironment<PanitermPalette>();
    if (pal.fluent && enabled) {
        const auto effect = icon == app::images::icon_settings ? IconMotion::Gear
            : icon == app::images::icon_refresh || icon == app::images::icon_reconnect ? IconMotion::Refresh
            : icon == app::images::icon_up || icon == app::images::icon_upload ? IconMotion::Up
            : icon == app::images::icon_download ? IconMotion::Down
            : icon == app::images::icon_delete ? IconMotion::Swing : IconMotion::Pop;
        button = std::move(button).With(HoverMotion{effect});
    }
    const bool small = size == IconButtonSize::Compact || size == IconButtonSize::TabClose || size == IconButtonSize::PaneClose;
    if (!small && !active && !danger) {
        return button;
    }

    IconButtonStyle style = defaults;
    if (small) {
        const bool tab = size == IconButtonSize::TabClose;
        const bool pane = size == IconButtonSize::PaneClose;
        style.minimum_interactive_size = !pal.fluent ? 22.0F : tab ? 20.0F : pane ? 16.0F : 24.0F;
        style.state_layer_size = style.minimum_interactive_size;
        style.icon_size = !pal.fluent ? 12.5F : tab || pane ? 10.0F : 14.0F;
    }
    if (active) {
        style.normal.background = colors.primary_container;
        style.normal.foreground = colors.on_primary_container;
        if (pal.fluent) {
            style.normal.border = Border{pal.accent_border};
        }
    } else if (danger) {
        style.normal.foreground = colors.error;
    }

    ThemeDefinition overrides;
    overrides.Set(std::move(style));
    return Theme {std::move(overrides), std::move(button)};
}

// 工具栏统一采用主题默认尺寸
[[huxerui::composable]]
export View ToolbarActionButton(
    ImageResource icon,
    StringResource label,
    std::function<void()> on_click,
    bool active = false,
    bool enabled = true) {
    return IconActionButton(icon, label, std::move(on_click), IconButtonSize::Toolbar, active, enabled);
}

// 只提供业务选项的图文内容，弹层、选中态与键盘导航由 Select 管理
[[huxerui::composable]]
export View DropdownSelect(
    std::vector<DropdownOption> options,
    std::size_t selected_index,
    std::function<void(std::size_t)> on_changed,
    StringResource accessible_label) {
    const auto& style = UseEnvironment<SelectStyle>();
    const Color fallback = UseTheme().colors.on_surface_variant;
    return Select(
        std::move(options),
        selected_index,
        [fallback, spacing = style.content_spacing](const DropdownOption& option) -> View {
            if (!option.icon) {
                return Text(option.label).LineLimit(1).With(Semantics{.label = option.label}).Key(option.key);
            }
            return Row {
                GlyphIcon(*option.icon, 15.0F, option.icon_color.value_or(fallback)).With(LayoutPriority(1.0F)),
                // Select 用同一行测量弹层。让文字按内容取宽，避免 Grow 撑满整个窗口。
                Text(option.label).LineLimit(1).Overflow(TextOverflow::Ellipsis).With(Frame{.max_width = 320.0F}),
            }.With(Spacing(spacing), CrossAlign(CrossAxisAlignment::Center), Semantics{.label = option.label})
             .Key(option.key);
        })
        .Label(accessible_label)
        .OnChanged(std::move(on_changed));
}

[[huxerui::composable]]
export View FormFieldLabel(StringVariant label) {
    const ThemeSpec& theme = UseTheme();
    const PanitermFonts& fonts = UseEnvironment<PanitermFonts>();
    return Text(std::move(label))
        .Style({fonts.Ui(11.5F).WithWeight(FontWeight::Medium), theme.colors.on_surface_variant})
        .With(Padding(EdgeInsets{.left = 2.0F}));
}

[[huxerui::composable]]
export View FormSectionHeader(StringVariant title) {
    const ThemeSpec& theme = UseTheme();
    const PanitermFonts& fonts = UseEnvironment<PanitermFonts>();
    return Text(std::move(title))
        .Style({fonts.Ui(11.5F).WithWeight(FontWeight::SemiBold), theme.colors.on_surface_variant})
        .With(Padding(EdgeInsets{.top = 6.0F, .bottom = 1.0F, .left = 2.0F}));
}

[[huxerui::composable]]
export View ProtocolBadge(std::string text, Color fg, Color bg) {
    const PanitermFonts& fonts = UseEnvironment<PanitermFonts>();
    return Row {
        Text(std::move(text))
            .Style({fonts.Mono(10.0F).WithWeight(FontWeight::SemiBold), fg})
            .LineLimit(1),
    }.With(
        Padding(EdgeInsets::Symmetric(6.0F, 2.0F)),
        CornerRadius(4.5F),
        Background(bg));
}

// 自定义对话框沿用 SDK 的面板、阴影和内边距
[[huxerui::composable]]
export View DialogCard(View content, std::optional<EdgeInsets> padding = std::nullopt) {
    const DialogStyle& style = UseEnvironment<DialogStyle>();
    return Column {
        std::move(content),
    }.With(
        Padding(padding.value_or(style.content_padding)),
        CrossAlign(CrossAxisAlignment::Stretch),
        style.surface,
        ClipChildren());
}

[[huxerui::composable]]
export View DialogHeader(
    StringVariant title,
    std::function<void()> on_close = {},
    View extra_actions = {},
    std::optional<ImageResource> leading_icon = std::nullopt) {
    const ThemeSpec& theme = UseTheme();
    const PanitermFonts& fonts = UseEnvironment<PanitermFonts>();
    const ColorScheme& colors = theme.colors;
    std::vector<View> row;
    if (leading_icon.has_value()) {
        row.push_back(
            Row {
                GlyphIcon(*leading_icon, 15.0F, colors.primary),
            }.With(
                Frame{.width = 28.0F, .height = 28.0F},
                MainAlign(MainAxisAlignment::Center),
                CrossAlign(CrossAxisAlignment::Center),
                CornerRadius(7.0F),
                Background(colors.primary_container)));
    }
    row.push_back(
        Text(std::move(title))
            .Style({fonts.Ui(16.0F).WithWeight(FontWeight::SemiBold), colors.on_surface})
            .LineLimit(1)
            .With(Grow(1.0F)));
    if (extra_actions) {
        row.push_back(std::move(extra_actions));
    }
    if (on_close) {
        row.push_back(
            IconActionButton(app::images::icon_close, app::strings::action_close, std::move(on_close), IconButtonSize::Toolbar));
    }
    return Row(std::move(row)).With(
        Frame{.min_height = 32.0F},
        Spacing(10.0F),
        CrossAlign(CrossAxisAlignment::Center));
}

// 根据操作类型设置按钮的常态、禁用态和交互反馈
[[huxerui::composable]]
export View ActionButton(
    StringVariant label,
    std::function<void()> on_click,
    ActionTone tone = ActionTone::Secondary,
    bool enabled = true,
    std::optional<ViewHandle> focus_handle = std::nullopt) {
    const ThemeSpec& theme = UseTheme();
    const DialogStyle& dialog = UseEnvironment<DialogStyle>();
    View btn = Button(std::move(label))
        .OnClick(std::move(on_click))
        .With(Enabled(enabled));
    if (focus_handle.has_value()) {
        btn = std::move(btn).With(*focus_handle);
    }
    if (!enabled || tone == ActionTone::Primary) {
        return btn;
    }

    const auto& pal = UseEnvironment<PanitermPalette>();
    SurfaceStyle surface;
    surface.shadow = pal.fluent
        ? Shadow{pal.border_default, {0.0F, 1.0F}, 0.0F}
        : Shadow{Color::Transparent()};
    if (tone == ActionTone::Danger) {
        surface.background = theme.colors.error;
        surface.foreground = pal.fluent ? pal.on_danger : theme.brightness == ThemeBrightness::Dark
            ? theme.colors.background
            : theme.colors.on_primary;
    } else {
        surface.background = dialog.negative_action_background;
        surface.foreground = tone == ActionTone::DangerText ? theme.colors.error : dialog.negative_action_style.foreground;
        if (tone == ActionTone::Secondary || tone == ActionTone::DangerText) {
            surface.border = dialog.negative_action_border;
        }
        btn = std::move(btn).With(dialog.negative_action_indication);
    }
    return std::move(btn).With(surface);
}

[[huxerui::composable]]
export View DialogActionsBar(std::vector<View> actions) {
    return Flow(std::move(actions))
        .With(
            Spacing(8.0F),
            MainAlign(MainAxisAlignment::End),
            CrossAlign(CrossAxisAlignment::Center));
}

[[huxerui::composable]]
export View DialogScaffold(
    View header,
    View body,
    View actions = {},
    DialogSize size = DialogSize::Form,
    std::optional<float> fixed_height = std::nullopt,
    std::optional<float> fluent_width = std::nullopt) {
    const ViewportClass viewport = UseViewportClass();
    const bool is_compact = viewport == ViewportClass::Compact;
    float target_width = 500.0F;
    if (is_compact) {
        switch (size) {
            case DialogSize::Compact: target_width = 360.0F; break;
            case DialogSize::Form:    target_width = 400.0F; break;
            case DialogSize::Wide:    target_width = 460.0F; break;
            case DialogSize::Large:   target_width = 480.0F; break;
        }
    } else if (viewport == ViewportClass::Medium) {
        switch (size) {
            case DialogSize::Compact: target_width = 380.0F; break;
            case DialogSize::Form:    target_width = 480.0F; break;
            case DialogSize::Wide:    target_width = 520.0F; break;
            case DialogSize::Large:   target_width = 620.0F; break;
        }
    } else {
        switch (size) {
            case DialogSize::Compact: target_width = 380.0F; break;
            case DialogSize::Form:    target_width = 520.0F; break;
            case DialogSize::Wide:    target_width = 580.0F; break;
            case DialogSize::Large:   target_width = 760.0F; break;
        }
    }

    const bool fluent = UseEnvironment<PanitermPalette>().fluent;
    if (fluent && !is_compact) {
        switch (size) {
            case DialogSize::Compact: target_width = 380.0F; break;
            case DialogSize::Form: target_width = 480.0F; break;
            case DialogSize::Wide: target_width = 500.0F; break;
            case DialogSize::Large: target_width = 620.0F; break;
        }
        target_width = fluent_width.value_or(target_width);
    }
    Frame frame{.width = target_width, .max_height = is_compact ? 540.0F : 660.0F};
    if (fixed_height.has_value()) {
        frame.height = *fixed_height;
    }

    std::vector<View> parts;
    if (header) {
        parts.push_back(header);
        parts.push_back(Divider());
    }
    if (body) {
        parts.push_back(body);
    }
    if (actions) {
        parts.push_back(Divider());
        parts.push_back(actions);
    }

    if (fluent) {
        return DialogCard(Column(std::move(parts)).With(
            frame, Spacing(12.0F), CrossAlign(CrossAxisAlignment::Stretch)),
            EdgeInsets::Symmetric(is_compact ? 14.0F : 20.0F, 14.0F));
    }
    return DialogCard(
        Column(std::move(parts))
            .With(
                frame,
                Spacing(12.0F),
                CrossAlign(CrossAxisAlignment::Stretch)),
        EdgeInsets::All(is_compact ? 16.0F : 20.0F));
}

[[huxerui::composable]]
View ConfirmDialogContent(
    DialogContext ctx,
    StringVariant title,
    StringVariant message,
    StringVariant confirm_label,
    StringVariant cancel_label,
    std::function<void()> on_confirm,
    bool danger) {
    const ThemeSpec& theme = UseTheme();
    const PanitermFonts& fonts = UseEnvironment<PanitermFonts>();
    return DialogScaffold(
        DialogHeader(
            std::move(title),
            [ctx] { (void)ctx.Dismiss(); },
            {},
            danger ? std::optional<ImageResource>{app::images::icon_shield} : std::nullopt),
        Text(std::move(message)).Style({fonts.Ui(13.0F), theme.colors.on_surface_variant}),
        DialogActionsBar({
            ActionButton(std::move(cancel_label), [ctx] { (void)ctx.Dismiss(); }, ActionTone::Ghost),
            ActionButton(
                std::move(confirm_label),
                [ctx, on_confirm = std::move(on_confirm)] {
                    (void)ctx.Dismiss();
                    if (on_confirm) on_confirm();
                },
                danger ? ActionTone::Danger : ActionTone::Primary),
        }),
        DialogSize::Compact, std::nullopt, 390.0F);
}

export void ShowConfirmDialog(
    const DialogHandle& dialogs,
    StringVariant title,
    StringVariant message,
    StringVariant confirm_label,
    StringVariant cancel_label,
    std::function<void()> on_confirm,
    bool danger = false) {
    dialogs.Show(
        [title = std::move(title),
         message = std::move(message),
         confirm_label = std::move(confirm_label),
         cancel_label = std::move(cancel_label),
         on_confirm = std::move(on_confirm),
         danger](DialogContext ctx) -> View {
            return ConfirmDialogContent(
                ctx, title, message, confirm_label, cancel_label, on_confirm, danger);
        },
        DialogOptions{.dismiss_on_outside_press = false});
}

// 让滚动视口占满工作区，正文单独按限宽测量，避免父级拉伸覆盖正文宽度
class PreferencesLayout final : public Layout<PreferencesLayout> {
public:
    using Layout::Layout;

    static LayoutResult Measure(LayoutContext& context, ViewNode& node, Constraints limits) {
        const float width = limits.HasBoundedWidth() ? limits.max_width : limits.ConstrainWidth(896.0F);
        const float inner = std::min(width, 896.0F);
        LayoutResult result;
        float height = 0.0F;
        for (std::size_t i = 0; i < node.ChildCount(); ++i) {
            auto& child = node.ChildAt(i);
            const Size size = context.Measure(child, Constraints{inner, inner, 0.0F, limits.max_height});
            result.Place(child, {(width - inner) * 0.5F, height});
            height += size.height;
        }
        result.SetSize(limits.Constrain({width, height}));
        return result;
    }
};

// 设置与密钥管理保持相同的可用宽度，切换分类只更换正文
[[huxerui::composable]]
export View PreferencesPage(StringResource title, View actions, View body) {
    const auto& fonts = UseEnvironment<PanitermFonts>();
    const auto& colors = UseTheme().colors;
    const bool compact = UseViewportClass() != ViewportClass::Expanded;
    View heading = Text(title).Style({fonts.Ui(20.0F).WithWeight(FontWeight::SemiBold), colors.on_surface});
    View header = compact
        ? View(Column {std::move(heading), ScrollPane(std::move(actions), Axis::Horizontal)}
            .With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Stretch)))
        : View(Row {std::move(heading).With(Grow(1.0F)), std::move(actions)}
            .With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Center)));
    return ScrollPane(
        PreferencesLayout {
            Column {std::move(header), std::move(body)}
                .With(Spacing(20.0F), CrossAlign(CrossAxisAlignment::Stretch)),
        }.With(Padding(EdgeInsets::All(compact ? 12.0F : 24.0F))))
        .With(Grow(1.0F), Background(colors.background));
}

[[huxerui::composable]]
export View SettingRow(
    StringResource label,
    View control,
    ImageResource icon,
    StringResource note) {
    const ThemeSpec& theme = UseTheme();
    const PanitermFonts& fonts = UseEnvironment<PanitermFonts>();
    const bool is_compact = UseViewportClass() == ViewportClass::Compact;
    const auto& pal = UseEnvironment<PanitermPalette>();
    if (pal.fluent) {
        View description = Row {
            GlyphIcon(icon, 20.0F, theme.colors.on_surface),
            Column {
                Text(label).Style({fonts.Ui(13.0F).WithWeight(FontWeight::Medium), theme.colors.on_surface}),
                Text(note).Style({fonts.Ui(12.0F), pal.text_muted}),
            }.With(Grow(1.0F), Spacing(3.0F), CrossAlign(CrossAxisAlignment::Stretch)),
        }.With(Spacing(14.0F), CrossAlign(CrossAxisAlignment::Center));
        View line = is_compact
            ? View(Column {std::move(description), control}.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Stretch)))
            : View(Row {std::move(description).With(Grow(1.0F)), control}
                .With(Spacing(16.0F), CrossAlign(CrossAxisAlignment::Center)));
        return std::move(line).With(
            Frame{.min_height = 66.0F}, Padding(EdgeInsets::Symmetric(16.0F, 12.0F)));
    }
    if (is_compact) {
        return Column {
            Text(std::move(label))
                .Style({fonts.Ui(13.0F).WithWeight(FontWeight::Medium), theme.colors.on_surface}),
            control,
        }.With(
            Padding(EdgeInsets::Symmetric(14.0F, 10.0F)),
            Spacing(8.0F),
            CrossAlign(CrossAxisAlignment::Stretch));
    }
    return Row {
        Text(std::move(label))
            .Style({fonts.Ui(13.0F), theme.colors.on_surface})
            .With(Grow(1.0F)),
        control,
    }.With(
        Frame{.min_height = 46.0F},
        Padding(EdgeInsets::Symmetric(14.0F, 8.0F)),
        Spacing(12.0F),
        CrossAlign(CrossAxisAlignment::Center));
}

[[huxerui::composable]]
export View SettingSwitchRow(
    StringResource label,
    bool checked,
    std::function<void(bool)> on_changed,
    bool enabled = true) {
    const ThemeSpec& theme = UseTheme();
    const PanitermFonts& fonts = UseEnvironment<PanitermFonts>();
    if (UseEnvironment<PanitermPalette>().fluent) {
        return SettingRow(label, Switch(checked).With(Enabled(enabled)).OnChanged(std::move(on_changed)),
            app::images::icon_sidebar_toggle, app::strings::settings_tray_note);
    }
    return Row {
        Text(std::move(label))
            .Style({fonts.Ui(13.0F),
                    enabled ? theme.colors.on_surface
                            : WithColorAlpha(theme.colors.on_surface, 0.38F)})
            .With(Grow(1.0F)),
        Switch(checked)
            .With(Enabled(enabled))
            .OnChanged(std::move(on_changed)),
    }.With(
        Frame{.min_height = 46.0F},
        Padding(EdgeInsets::Symmetric(14.0F, 6.0F)),
        Spacing(12.0F),
        CrossAlign(CrossAxisAlignment::Center));
}

[[huxerui::composable]]
export View SettingSectionGroup(StringVariant title, std::vector<View> rows) {
    const ThemeSpec& theme = UseTheme();
    const PanitermFonts& fonts = UseEnvironment<PanitermFonts>();
    const auto& pal = UseEnvironment<PanitermPalette>();
    if (pal.fluent) {
        std::vector<View> cards;
        for (const auto& row : rows) {
            cards.push_back(Column {row}.With(CrossAlign(CrossAxisAlignment::Stretch),
                CornerRadius(6.0F), Background(pal.panel_bg), Border{pal.border_subtle, 1.0F}, ClipChildren()));
        }
        return Column(std::move(cards)).With(Spacing(6.0F), CrossAlign(CrossAxisAlignment::Stretch));
    }
    std::vector<View> card_children;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (i > 0) {
            card_children.push_back(Divider());
        }
        card_children.push_back(std::move(rows[i]));
    }
    return Column {
        Text(std::move(title))
            .Style({fonts.Ui(11.5F).WithWeight(FontWeight::SemiBold), theme.colors.on_surface_variant})
            .With(Padding(EdgeInsets{.left = 4.0F})),
        Column(std::move(card_children))
            .With(
                CornerRadius(theme.shapes.medium),
                Background(theme.colors.surface_container),
                Border{pal.border_subtle, 1.0F},
                CrossAlign(CrossAxisAlignment::Stretch),
                ClipChildren()),
    }.With(Spacing(6.0F), CrossAlign(CrossAxisAlignment::Stretch));
}

// 渲染官方发行版栅格图标，未识别具体发行版时统一回退到官方 Linux 企鹅图标
export ImageResource OsLogoResource(std::string_view os_kind) {
    ImageResource res = app::images::os_linux;
    if (os_kind == "debian") res = app::images::os_debian;
    else if (os_kind == "ubuntu") res = app::images::os_ubuntu;
    else if (os_kind == "centos") res = app::images::os_centos;
    else if (os_kind == "rocky") res = app::images::os_rocky;
    else if (os_kind == "alpine") res = app::images::os_alpine;
    else if (os_kind == "arch") res = app::images::os_arch;
    return res;
}

// 菜单和常规图标共享同一份发行版资源
export View OsLogoIcon(std::string_view os_kind, float size = 18.0F) {
    return Image(OsLogoResource(os_kind))
        .Fit(ImageFit::Contain)
        .With(Frame{.width = size, .height = size});
}

// 解析卡片左下角与列表操作系统列的纯文字系统名称，不附带额外图标
export std::string OsDisplayLabel(std::string_view os_kind, std::string_view os_label) {
    if (!os_label.empty()) return std::string(os_label);
    if (os_kind == "debian") return "Debian";
    if (os_kind == "ubuntu") return "Ubuntu";
    if (os_kind == "centos") return "CentOS";
    if (os_kind == "rocky") return "Rocky Linux";
    if (os_kind == "alpine") return "Alpine Linux";
    if (os_kind == "arch") return "Arch Linux";
    return "Linux";
}

// 负值代表探测超时，毫秒分界与主机表、会话概览和状态栏保持一致
export Color FluentLatencyColor(int ms, const PanitermPalette& pal, Color error) {
    if (ms < 0 || ms >= 250) {
        return error;
    }
    return ms < 100 ? pal.success : pal.warning;
}

[[huxerui::composable]]
export View LatencyBadge(std::optional<int> rtt_ms, bool probing = false) {
    const ThemeSpec& theme = UseTheme();
    const PanitermFonts& fonts = UseEnvironment<PanitermFonts>();
    const ColorScheme& colors = theme.colors;
    const auto& pal = UseEnvironment<PanitermPalette>();

    if (probing && !rtt_ms.has_value()) {
        return Row {
            StatusDot(pal.text_muted, 6.0F),
            Text(app::strings::latency_probing)
                .Style({fonts.Mono(11.5F), pal.text_muted})
                .LineLimit(1),
        }.With(Spacing(5.0F), CrossAlign(CrossAxisAlignment::Center));
    }
    if (!rtt_ms.has_value()) {
        return Text("—")
            .Style({fonts.Mono(11.5F), pal.text_muted})
            .LineLimit(1);
    }
    const int ms = *rtt_ms;
    if (ms < 0) {
        return Row {
            StatusDot(colors.error, 6.0F),
            Text(app::strings::latency_timeout)
                .Style({fonts.Ui(11.5F).WithWeight(FontWeight::Medium), colors.error})
                .LineLimit(1),
        }.With(Spacing(5.0F), CrossAlign(CrossAxisAlignment::Center));
    }
    const Color col = pal.fluent
        ? FluentLatencyColor(ms, pal, colors.error)
        : (ms < 80 ? pal.success : (ms <= 200 ? pal.warning : colors.error));
    return Row {
        StatusDot(col, 6.0F),
        Text(std::to_string(ms) + " ms")
            .Style({fonts.Mono(11.5F).WithWeight(FontWeight::Medium), col})
            .LineLimit(1),
    }.With(Spacing(5.0F), CrossAlign(CrossAxisAlignment::Center));
}

// 列表操作和会话工具栏共享紧凑尺寸，选中状态由调用方控制
[[huxerui::composable]]
export View CompactToolButton(
    StringVariant label,
    std::function<void()> on_click,
    std::optional<ImageResource> icon = std::nullopt,
    bool active = false,
    bool enabled = true) {
    const auto& style = UseEnvironment<ChipStyle>();
    const auto& fonts = UseEnvironment<PanitermFonts>();
    View action = icon ? Chip(*icon, std::move(label), active) : Chip(std::move(label), active);
    return Theme {
        CompactChipTheme(style, fonts.Ui(11.5F).WithWeight(FontWeight::Medium)),
        std::move(action).OnClick(std::move(on_click)).With(Enabled(enabled)),
    };
}

} // namespace paniterm::ui
