export module paniterm.ui.palette;

import std;
import mcpplibs.os;
import huxerui;
import paniterm.settings;

using namespace huxerui;

namespace paniterm::ui {

// 供主题定义与各 UI 模块共享的扩展语义色，独立成轻量模块避免与 ThemeDefinition 产生跨 BMI 合并
export struct PanitermPalette {
    Color terminal_bg;
    Color chrome_bg;
    Color panel_bg;
    Color surface_hover;
    Color input_bg;
    Color icon_well;
    Color border_subtle;
    Color border_default;
    Color text_muted;
    Color accent_soft;
    Color accent_border;
    Color accent_text;
    Color success;
    Color success_container;
    Color warning;
    Color warning_container;
    Color danger_container;
    Color terminal_fg;
    Color subtle_text;
    Color control_hover;
    Color checked;
    Color hover_strong;
    Color press;
    Color selected_row;
    Color flyout;
    Color accent_hover;
    Color on_danger;
    bool fluent = false;

    // 主题边界以外的控件使用 SDK 默认调色板
    static PanitermPalette Default();
    bool operator==(const PanitermPalette&) const = default;
};

// 全应用统一字体配置：经由根 Environment 下发，确保常规界面、等宽数据与终端画布共享单一解析来源
export struct PanitermFonts {
    FontFamily ui = FontFamily::System();
    FontFamily mono = FontFamily::Monospace();

    static PanitermFonts Default() { return {}; }
    bool operator==(const PanitermFonts&) const = default;

    [[nodiscard]] Font Ui(float size) const { return Font::FromFamily(ui, size); }
    [[nodiscard]] Font Mono(float size) const { return Font::FromFamily(mono, size); }
};

// 根据平台与用户配置解析界面字体：优先采用显式配置，自动模式使用单一系统界面族名
export Font PanitermUiFont(float size, std::string_view configured_family = {}) {
    const std::string resolved =
        paniterm::session::ResolveUiFontFamily(configured_family);
    if (!resolved.empty()) {
        return Font::FromFamily(FontFamily::Named(resolved), size);
    }
    return Font::System(size);
}

// 根据平台与用户配置解析终端与等宽字体：自动模式优先匹配支持 Nerd Font / Powerline 的单一已安装字体
export Font PanitermMonospaceFont(float size, std::string_view configured_family = {}) {
    const std::string resolved =
        paniterm::session::ResolveTerminalFontFamily(configured_family);
    if (!resolved.empty()) {
        return Font::FromFamily(FontFamily::Named(resolved), size);
    }
    return Font::Monospace(size);
}

// 从应用设置构建主窗口与所有子窗口共享的统一字体对
export PanitermFonts ResolvePanitermFonts(const paniterm::session::AppSettings& settings) {
    const bool fluent_auto = mcpplibs::os::is_windows &&
        settings.ui_style == paniterm::session::UiStyle::Fluent && settings.ui_font_family.empty();
    const std::string ui_name = fluent_auto
        ? "Segoe UI Variable Text"
        : paniterm::session::ResolveUiFontFamily(settings.ui_font_family);
    const std::string mono_name = paniterm::session::ResolveTerminalFontFamily(settings.terminal_font_family);
    return PanitermFonts{
        .ui = ui_name.empty() ? FontFamily::System() : FontFamily::Named(ui_name),
        .mono = mono_name.empty() ? FontFamily::Monospace() : FontFamily::Named(mono_name),
    };
}

// 自绘控件使用当前 Huxer 主题的表面、描边和文字颜色，警告保留独立的琥珀色
export PanitermPalette BuildPanitermPalette(const ThemeSpec& theme) noexcept {
    const auto& colors = theme.colors;
    const auto tinted = [](Color color, float opacity) {
        color.alpha *= opacity;
        return color;
    };
    const Color warning = theme.brightness == ThemeBrightness::Dark
        ? Color::Rgb(229, 169, 60)
        : Color::Rgb(160, 91, 8);
    return PanitermPalette{
        .terminal_bg = colors.surface,
        .chrome_bg = colors.surface,
        .panel_bg = colors.surface_container_low,
        .surface_hover = colors.surface_container,
        .input_bg = colors.surface,
        .icon_well = colors.secondary_container,
        .border_subtle = tinted(colors.outline, 0.55F),
        .border_default = colors.outline,
        .text_muted = colors.on_surface_variant,
        .accent_soft = colors.primary_container,
        .accent_border = tinted(colors.primary, 0.4F),
        .accent_text = colors.on_primary_container,
        .success = colors.on_tertiary_container,
        .success_container = colors.tertiary_container,
        .warning = warning,
        .warning_container = tinted(warning, 0.12F),
        .danger_container = tinted(colors.error, 0.12F),
        .terminal_fg = colors.on_surface,
        .subtle_text = colors.on_surface_variant,
    };
}

PanitermPalette PanitermPalette::Default() {
    return BuildPanitermPalette(ThemeSpec::Default());
}

// 混合后的实色用于独立滚动和切换的面板，避免半透明层重复叠加
export PanitermPalette FluentPalette(ThemeBrightness brightness) {
    const bool dark = brightness == ThemeBrightness::Dark;
    const auto white = [](float alpha) { return Color::Rgb(255, 255, 255, alpha); };
    const auto black = [](float alpha) { return Color::Rgb(0, 0, 0, alpha); };
    const auto accent = [dark](float alpha) {
        return dark ? Color::Rgb(76, 194, 255, alpha) : Color::Rgb(0, 103, 192, alpha);
    };
    return PanitermPalette{
        .terminal_bg = dark ? Color::Rgb(24, 25, 28) : Color::White(),
        .chrome_bg = dark ? Color::Rgb(32, 32, 32) : Color::Rgb(243, 243, 243),
        .panel_bg = dark ? Color::Rgb(41, 41, 41) : Color::Rgb(250, 250, 250),
        .surface_hover = dark ? white(0.045F) : black(0.04F),
        .input_bg = white(dark ? 0.06F : 0.76F),
        .icon_well = dark ? white(0.045F) : black(0.04F),
        .border_subtle = dark ? white(0.072F) : black(0.075F),
        .border_default = dark ? white(0.13F) : black(0.14F),
        .text_muted = dark ? Color::Rgb(169, 173, 187) : Color::Rgb(91, 95, 109),
        .accent_soft = accent(dark ? 0.12F : 0.09F),
        .accent_border = accent(dark ? 0.34F : 0.30F),
        .accent_text = accent(1.0F),
        .success = dark ? Color::Rgb(79, 209, 139) : Color::Rgb(31, 157, 85),
        .success_container = dark ? Color::Rgb(79, 209, 139, 0.14F) : Color::Rgb(31, 157, 85, 0.12F),
        .warning = dark ? Color::Rgb(244, 180, 70) : Color::Rgb(194, 122, 0),
        .warning_container = dark ? Color::Rgb(244, 180, 70, 0.14F) : Color::Rgb(194, 122, 0, 0.12F),
        .danger_container = dark ? Color::Rgb(255, 106, 92, 0.15F) : Color::Rgb(196, 43, 28, 0.11F),
        .terminal_fg = dark ? Color::Rgb(232, 234, 239) : Color::Rgb(27, 28, 34),
        .subtle_text = dark ? Color::Rgb(111, 115, 132) : Color::Rgb(142, 146, 160),
        .control_hover = dark ? white(0.088F) : Color::Rgb(250, 250, 250, 0.60F),
        .checked = white(dark ? 0.125F : 1.0F),
        .hover_strong = dark ? white(0.08F) : black(0.062F),
        .press = dark ? white(0.032F) : black(0.075F),
        .selected_row = accent(dark ? 0.15F : 0.12F),
        .flyout = dark ? Color::Rgb(40, 41, 48) : Color::Rgb(250, 250, 252),
        .accent_hover = dark ? Color::Rgb(108, 205, 255) : Color::Rgb(25, 117, 197),
        .on_danger = dark ? Color::Rgb(42, 4, 0) : Color::White(),
        .fluent = true,
    };
}

} // namespace paniterm::ui
