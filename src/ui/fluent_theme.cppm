export module paniterm.ui.fluent_theme;

import std;
import huxerui;
import paniterm.ui.palette;

using namespace huxerui;

namespace paniterm::ui {

// 交互色位于内容下方，保留按钮图标、标签与焦点环的对比度
export Indication FluentFeedback(Color hover, Color press, float radius = 5.0F) {
    auto layer = [](Color fill) {
        return IndicationLayer{
            .fill = fill,
            .placement = IndicationPlacement::BehindContent,
            .enter = TweenSpec{0.12, Easing::EaseOut},
            .exit = TweenSpec{0.16, Easing::EaseOut},
        };
    };
    return Indication{
        .geometry = IndicationGeometry{.clip_corner_radii = CornerRadii{radius}},
        .hover = layer(hover),
        .press = layer(press),
    };
}

// 先确定所有语义色，再由 SDK 派生不需定制的控件
export ThemeSpec FluentThemeSpec(ThemeSpec spec, const PanitermPalette& p) {
    const bool dark = spec.brightness == ThemeBrightness::Dark;
    auto& c = spec.colors;
    c.primary = p.accent_text;
    c.on_primary = dark ? Color::Rgb(0, 33, 59) : Color::White();
    c.primary_container = p.accent_soft;
    c.on_primary_container = c.primary;
    c.background = p.chrome_bg;
    c.surface = dark ? Color::Rgb(43, 43, 43) : Color::White();
    c.surface_container_low = p.panel_bg;
    c.surface_container = dark ? Color::Rgb(47, 47, 47) : Color::Rgb(253, 253, 253);
    c.surface_container_high = p.flyout;
    c.surface_container_highest = dark ? Color::Rgb(27, 28, 31) : Color::Rgb(236, 236, 239);
    c.on_surface = dark ? Color::Rgb(241, 242, 246) : Color::Rgb(27, 28, 34);
    c.on_surface_variant = p.text_muted;
    c.secondary_container = p.icon_well;
    c.on_secondary_container = c.on_surface;
    c.secondary = p.text_muted;
    c.on_tertiary_container = p.success;
    c.tertiary_container = p.success_container;
    c.outline = p.border_default;
    c.error = dark ? Color::Rgb(255, 106, 92) : Color::Rgb(196, 43, 28);
    c.scrim = Color::Rgb(0, 0, 0, dark ? 0.46F : 0.28F);
    spec.typography.body_medium = 12.5F;
    spec.typography.label_large = 12.5F;
    spec.typography.title_weight = FontWeight::Medium;
    spec.typography.label_weight = FontWeight::Medium;
    spec.shapes = ShapeScheme{4.0F, 5.0F, 6.0F, 8.0F, 11.0F};
    spec.interactions.focus_ring = FocusRing{c.primary, 1.5F, 1.0F};
    spec.interactions.indication = FluentFeedback(p.surface_hover, p.press);
    return spec;
}

// 用渐变首段表现反光边缘，滤镜只作用在浮层后面的画面
SurfaceStyle GlassSurface(bool dark) {
    const Color top = dark ? Color::Rgb(42, 46, 58, 0.62F) : Color::Rgb(255, 255, 255, 0.60F);
    const Color bottom = dark ? Color::Rgb(26, 29, 38, 0.52F) : Color::Rgb(244, 248, 255, 0.50F);
    const Color edge = dark ? Color::Rgb(255, 255, 255, 0.145F) : Color::Rgb(15, 23, 42, 0.115F);
    return SurfaceStyle{
        .background = VisualFill{LinearGradient{
            .start = {0.5F, 0.0F},
            .end = {0.5F, 1.0F},
            .stops = {{0.0F, Color::Rgb(255, 255, 255, dark ? 0.22F : 0.92F)}, {0.008F, top}, {1.0F, bottom}},
        }},
        .border = Border{edge},
        .corner_radii = CornerRadii{11.0F},
        .shadow = dark
            ? Shadow{Color::Rgb(0, 0, 0, 0.54F), {0.0F, 18.0F}, 40.0F, -6.0F}
            : Shadow{Color::Rgb(15, 23, 42, 0.16F), {0.0F, 14.0F}, 34.0F, -6.0F},
        .backdrop = BackdropFilter::GaussianBlur(14.0F),
    };
}

// 弹层的挂载、点击拦截和退出时机交给 HuxerUI 管理
std::optional<PresentationMotion> FlyoutMotion(bool reduced) {
    if (reduced) {
        return std::nullopt;
    }
    return PresentationMotion{
        .enter = PresentationEffect{TweenSpec{0.210, CubicBezierCurve{0.16F, 1.0F, 0.3F, 1.0F}}}
            .Opacity(0.0F).Offset({0.0F, -7.0F}).Scale(0.955F).Origin({0.0F, 0.0F}),
        .exit = PresentationEffect{TweenSpec{0.170, CubicBezierCurve{0.32F, 0.0F, 0.2F, 1.0F}}}
            .Opacity(0.0F).Offset({0.0F, -6.0F}).Scale(0.955F).Origin({0.0F, 0.0F}),
    };
}

// 输入框下沿的聚焦阴影独立于边框，输入时不改变文本布局
void SetFluentFields(ThemeDefinition& definition, const ThemeSpec& spec, const PanitermPalette& p) {
    const auto& c = spec.colors;
    const Font font = Font::FromFamily(spec.typography.family, 12.5F);
    const auto feedback = FluentFeedback(p.surface_hover, p.press);
    TextFieldStyle field;
    field.variant = TextFieldVariant::Outlined;
    field.label_placement = TextFieldLabelPlacement::Above;
    field.outlined = TextFieldVariantStyle{
        .background = p.input_bg,
        .disabled_background = p.surface_hover,
        .border = p.border_subtle,
        .hovered_border = p.border_default,
        .focused_border = p.border_default,
        .disabled_border = p.border_subtle,
        .focused_shadow = Shadow{c.primary, {0.0F, 2.0F}, 0.0F, 0.0F},
        .corner_radii = CornerRadii{5.0F},
        .minimum_height = 32.0F,
    };
    field.standard = field.outlined;
    field.filled = field.outlined;
    field.text_style = {font, c.on_surface};
    field.label_style = {font, p.text_muted};
    field.floating_label_style = field.label_style;
    field.placeholder_style = {font, p.subtle_text};
    field.leading_icon = field.trailing_icon = p.text_muted;
    field.focused_leading_icon = field.focused_trailing_icon = c.primary;
    field.disabled_text = field.disabled_label = field.disabled_placeholder = p.subtle_text;
    field.caret = field.focused_label = field.composition = c.primary;
    field.selection = p.selected_row;
    field.error_caret = field.error_label = field.validation_error = c.error;
    field.focused_border_width = 1.0F;
    field.padding = EdgeInsets::Symmetric(10.0F, 5.0F);
    field.leading_icon_size = field.trailing_icon_size = 14.0F;
    field.icon_spacing = 6.0F;
    definition.Set(field);

    SelectStyle select;
    select.background = p.input_bg;
    select.foreground = c.on_surface;
    select.border = Border{p.border_subtle};
    select.focused_border = Border::Bottom(c.primary, 2.0F);
    select.trigger_shadow = Shadow{p.border_default, {0.0F, 1.0F}, 0.0F, 0.0F};
    select.indicator = p.text_muted;
    select.popup_surface = GlassSurface(spec.brightness == ThemeBrightness::Dark);
    select.selected_item_background = p.accent_soft;
    select.active_item_background = p.surface_hover;
    select.trigger_padding = select.item_padding = EdgeInsets::Symmetric(10.0F, 4.0F);
    select.popup_padding = EdgeInsets::All(5.0F);
    select.minimum_width = 0.0F;
    select.minimum_height = select.minimum_item_height = 32.0F;
    select.indicator_size = 14.0F;
    select.corner_radii = CornerRadii{5.0F};
    select.item_corner_radii = CornerRadii{7.0F};
    select.indication = feedback;
    select.item_indication = FluentFeedback(p.surface_hover, p.press, 7.0F);
    definition.Set(select);

    SpinBoxStyle spin;
    spin.minimum_height = 32.0F;
    spin.padding = EdgeInsets::Symmetric(8.0F, 4.0F);
    spin.split_button_width = 32.0F;
    spin.button_foreground = spin.affix_foreground = p.text_muted;
    spin.hovered_button_foreground = spin.pressed_button_foreground = c.on_surface;
    spin.divider = p.border_subtle;
    spin.button_hover_background = p.surface_hover;
    spin.button_press_background = p.press;
    definition.Set(spin);
}

// 分段条保留 SDK 的键盘导航、命中测试和换向动画
void SetFluentButtons(ThemeDefinition& definition, const ThemeSpec& spec, const PanitermPalette& p) {
    const auto& c = spec.colors;
    const auto feedback = FluentFeedback(p.surface_hover, p.press);
    const auto font = Font::FromFamily(spec.typography.family, 12.5F).WithWeight(FontWeight::Medium);
    const Shadow edge{p.border_default, {0.0F, 1.0F}, 0.0F, 0.0F};
    const SurfaceStyle disabled{.background = p.surface_hover, .foreground = p.subtle_text};
    ButtonStyle button;
    button.normal = SurfaceStyle{
        .background = c.primary, .foreground = c.on_primary, .corner_radii = CornerRadii{5.0F}, .shadow = edge,
    };
    button.label_style = {font, c.on_primary};
    button.disabled = disabled;
    button.padding = EdgeInsets::Symmetric(11.0F, 5.0F);
    button.minimum_height = 30.0F;
    button.indication = FluentFeedback(p.accent_hover, p.press);
    definition.Set(button);

    IconButtonStyle icon;
    icon.normal.foreground = p.text_muted;
    icon.normal.corner_radii = CornerRadii{5.0F};
    icon.disabled.foreground = p.subtle_text;
    icon.icon_size = 16.0F;
    icon.minimum_interactive_size = icon.state_layer_size = 30.0F;
    icon.indication = feedback;
    icon.indication->hover->foreground = c.on_surface;
    definition.Set(icon);

    ChipStyle chip;
    chip.normal = SurfaceStyle{
        .background = p.input_bg, .foreground = c.on_surface, .border = Border{p.border_subtle},
        .corner_radii = CornerRadii{5.0F}, .shadow = edge,
    };
    chip.selected = SurfaceStyle{
        .background = p.accent_soft, .foreground = c.primary, .border = Border{p.accent_border},
    };
    chip.disabled = disabled;
    chip.label_style = {font, c.on_surface};
    chip.padding = EdgeInsets::Symmetric(10.0F, 4.0F);
    chip.icon_size = 14.0F;
    chip.icon_spacing = 6.0F;
    chip.minimum_height = 28.0F;
    chip.indication = chip.selected_indication = feedback;
    definition.Set(chip);

    SegmentedButtonStyle segments;
    segments.track_background = p.surface_hover;
    segments.track_border = Border{p.border_subtle};
    segments.track_padding = EdgeInsets::All(2.0F);
    segments.corner_radii = CornerRadii{6.0F};
    segments.segment_corner_radii = CornerRadii{4.0F};
    segments.background = Color::Transparent();
    segments.border = Border{Color::Transparent(), 0.0F};
    segments.selected_background = p.checked;
    segments.selected_border = Border{p.border_subtle};
    segments.selected_shadow = Shadow{Color::Rgb(0, 0, 0, 0.05F), {0.0F, 1.0F}, 2.0F, 0.0F};
    segments.label_style = {Font::FromFamily(spec.typography.family, 12.0F).WithWeight(FontWeight::SemiBold), p.text_muted};
    segments.selected_label = c.on_surface;
    segments.padding = EdgeInsets::Symmetric(9.0F, 3.0F);
    segments.icon_size = 13.0F;
    segments.icon_spacing = 5.0F;
    segments.minimum_segment_width = 32.0F;
    segments.minimum_height = 25.0F;
    segments.indication = FluentFeedback(p.surface_hover, p.press, 4.0F);
    if (!spec.motion.reduced_motion) {
        segments.selection_animation = TweenSpec{0.20, CubicBezierCurve{0.30F, 0.0F, 0.70F, 1.0F}};
    }
    definition.Set(segments);

    SwitchStyle toggle;
    toggle.width = 40.0F;
    toggle.height = toggle.minimum_interactive_height = toggle.state_layer_size = 20.0F;
    toggle.unchecked_track = Color::Transparent();
    toggle.unchecked_track_border = p.subtle_text;
    toggle.checked_track = toggle.checked_track_border = c.primary;
    toggle.track_border_width = 1.5F;
    toggle.unchecked_thumb = p.text_muted;
    toggle.checked_thumb = c.on_primary;
    toggle.unchecked_thumb_radius = toggle.checked_thumb_radius = 6.0F;
    toggle.pressed_thumb_extension = 3.0F;
    toggle.motion = TweenSpec{spec.motion.reduced_motion ? 0.0 : 0.167, CubicBezierCurve{0.33F, 0.0F, 0.1F, 1.0F}};
    definition.Set(toggle);

    CheckboxStyle box;
    box.size = 18.0F;
    box.checked_background = c.primary;
    box.checkmark = c.on_primary;
    box.unchecked_border = Border{p.subtle_text, 1.5F};
    definition.Set(box);
}

// 所有独立窗口、终端右键菜单与表单浮层共用完整样式
export void SetFluentStyles(ThemeDefinition& definition, const ThemeSpec& spec, const PanitermPalette& p) {
    const bool dark = spec.brightness == ThemeBrightness::Dark;
    const auto& c = spec.colors;
    const auto motion = FlyoutMotion(spec.motion.reduced_motion);
    const auto font = Font::FromFamily(spec.typography.family, 12.5F);
    SetFluentButtons(definition, spec, p);
    SetFluentFields(definition, spec, p);
    definition.Set(DividerStyle{p.border_subtle});
    ScrollBarStyle scroll;
    scroll.thickness = 6.0F;
    scroll.thumb_color = dark ? Color::Rgb(255, 255, 255, 0.22F) : Color::Rgb(0, 0, 0, 0.22F);
    definition.Set(scroll);

    MenuStyle menu;
    menu.surface = GlassSurface(dark);
    menu.foreground = c.on_surface;
    menu.shortcut_foreground = menu.icon_tint = p.text_muted;
    menu.item_indication = FluentFeedback(
        dark ? Color::Rgb(255, 255, 255, 0.1F) : Color::Rgb(15, 23, 42, 0.07F), p.press, 7.0F);
    menu.separator_color = dark ? Color::Rgb(255, 255, 255, 0.095F) : Color::Rgb(15, 23, 42, 0.085F);
    menu.separator_mode = MenuSeparatorMode::BetweenSections;
    menu.content_padding = EdgeInsets::All(5.0F);
    menu.item_padding = EdgeInsets::Symmetric(10.0F, 5.0F);
    menu.item_corner_radii = CornerRadii{7.0F};
    menu.item_content_spacing = 9.0F;
    menu.icon_size = 15.0F;
    menu.minimum_item_height = 32.0F;
    menu.minimum_width = 176.0F;
    menu.motion = motion;
    definition.Set(menu);
    definition.Set(PopupStyle{motion});
    ToastStyle toast;
    toast.surface = menu.surface;
    toast.text_style = {font, c.on_surface};
    toast.viewport_padding.bottom = 40.0F;
    toast.viewport_padding.right = 20.0F;
    toast.motion = motion;
    definition.Set(toast);

    DialogStyle dialog;
    dialog.scrim = c.scrim;
    dialog.surface = SurfaceStyle{
        .background = p.flyout,
        .border = Border{p.border_default},
        .corner_radii = CornerRadii{8.0F},
        .shadow = Shadow{Color::Rgb(0, 0, 0, dark ? 0.55F : 0.20F), {0.0F, dark ? 24.0F : 20.0F}, dark ? 56.0F : 48.0F},
    };
    dialog.content_padding = EdgeInsets::Symmetric(20.0F, 14.0F);
    dialog.title_style = {Font::FromFamily(spec.typography.family, 15.0F).WithWeight(FontWeight::Medium), c.on_surface};
    dialog.message_style = {font, c.on_surface};
    dialog.negative_action_background = p.input_bg;
    dialog.negative_action_border = Border{p.border_subtle};
    dialog.negative_action_style = {font, c.on_surface};
    dialog.positive_action_background = c.primary;
    dialog.positive_action_style = {font, c.on_primary};
    dialog.negative_action_indication = FluentFeedback(p.control_hover, p.press);
    dialog.positive_action_indication = FluentFeedback(p.accent_hover, p.press);
    definition.Set(dialog);
}

} // namespace paniterm::ui
