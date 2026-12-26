export module paniterm.ui.theme;

import std;
import huxerui;
import huxerui.terminal;
import paniterm.ui.palette;

using namespace huxerui;
namespace ht = huxerui::terminal;

namespace paniterm::ui {

// 沿用 Huxer Design 的明暗主题，只替换用户选择的界面字体
export ThemeSpec BuildPanitermThemeSpec(ThemeBrightness brightness, const PanitermFonts& fonts) {
    ThemeSpec spec = brightness == ThemeBrightness::Dark ? HuxerDarkThemeSpec() : HuxerLightThemeSpec();
    spec.typography.family = fonts.ui;
    return spec;
}

// 胶囊从静止平滑启动并减速停在目标，保留减少动态效果时的瞬时切换
export SegmentedButtonStyle PanitermSegmentedButtonStyle(SegmentedButtonStyle style) {
    // SDK 会将选中项加粗，统一字重可避免最长标签切换时改变整条轨道的宽度
    if (style.track_background) {
        style.label_style.font = style.label_style.font.WithWeight(FontWeight::SemiBold);
    }
    if (style.selection_animation && std::holds_alternative<SpringSpec>(*style.selection_animation)) {
        style.selection_animation = TweenSpec{
            .duration = 0.20,
            .easing = CubicBezierCurve{0.30F, 0.0F, 0.70F, 1.0F},
        };
    }
    return style;
}

// 读取控件所在位置的明暗样式，只覆盖当前分段选择器
[[huxerui::composable]]
export View WithSegmentedButtonMotion(View content) {
    const auto& style = UseEnvironment<SegmentedButtonStyle>();
    ThemeDefinition overrides;
    overrides.Set(PanitermSegmentedButtonStyle(style));
    return Theme {std::move(overrides), std::move(content)};
}

// 收紧 SFTP 工具栏的路径和搜索框，保留大字号需要的自然行高
export ThemeDefinition SftpToolbarTheme(TextFieldStyle style) {
    style.outlined.minimum_height = 32.0F;
    style.padding.top = 5.0F;
    style.padding.bottom = 5.0F;
    ThemeDefinition overrides;
    overrides.Set(std::move(style));
    return overrides;
}

// 粘贴确认和 SFTP 编辑器共享等宽字体，保留输入框的其他主题属性
export ThemeDefinition MonospaceEditorTheme(TextFieldStyle style, Font font) {
    style.text_style.font = std::move(font);
    ThemeDefinition overrides;
    overrides.Set(std::move(style));
    return overrides;
}

// 终端画布单独隐藏焦点环，保留完整主题以便弹窗和菜单继承样式
export ThemeDefinition TerminalThemeDefinition(ThemeSpec spec) {
    spec.interactions.focus_ring = FocusRing{Color::Transparent(), 0.0F, 0.0F};
    return HuxerThemeDefinition(std::move(spec));
}

// 终端底色和前景跟随当前界面，ANSI 配色与选区使用终端库默认值
export ht::TerminalStyle BuildPanitermTerminalStyle(
    const ThemeSpec& theme,
    const PanitermFonts& fonts,
    int font_size,
    bool cursor_visible = true) {
    const float clamped = static_cast<float>(std::clamp(font_size, 10, 24));
    return ht::TerminalStyle{
        .font = fonts.Mono(clamped),
        // Nerd Font 的行盒已包含行距，避免再次拉高光标
        .line_height_scale = 1.0F,
        .foreground = theme.colors.on_surface,
        .background = theme.colors.surface,
        .cursor = cursor_visible ? theme.colors.primary : Color::Transparent(),
    };
}

// 列表和工具栏保留 26px 的紧凑布局，交互与配色继承当前主题
export ThemeDefinition CompactChipTheme(ChipStyle style, Font font) {
    style.minimum_height = 26.0F;
    style.padding = EdgeInsets::Symmetric(10.0F, 0.0F);
    style.icon_size = 13.0F;
    style.icon_spacing = 5.0F;
    style.label_style.font = std::move(font);
    ThemeDefinition overrides;
    overrides.Set(std::move(style));
    return overrides;
}

} // namespace paniterm::ui
