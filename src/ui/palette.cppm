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
    const std::string ui_name = paniterm::session::ResolveUiFontFamily(settings.ui_font_family);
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
    };
}

} // namespace paniterm::ui
