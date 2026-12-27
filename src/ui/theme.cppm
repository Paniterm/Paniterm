export module paniterm.ui.theme;

import std;
import huxerui;
import huxerui.terminal;
import paniterm.settings;
import paniterm.ui.palette;
import paniterm.ui.fluent_theme;

using namespace huxerui;
namespace ht = huxerui::terminal;
namespace ps = paniterm::session;

namespace paniterm::ui {

// 将界面风格单独下发给自绘控件，避免它们依赖整份应用设置
export struct PanitermStyle {
    ps::UiStyle value = ps::UiStyle::Huxer;

    // 未进入窗口主题的视图沿用默认风格
    static PanitermStyle Default() { return {}; }
    bool operator==(const PanitermStyle&) const = default;
};

// 沿用 Huxer Design 的明暗主题，只替换用户选择的界面字体
export ThemeSpec BuildPanitermThemeSpec(ThemeBrightness brightness, const PanitermFonts& fonts) {
    ThemeSpec spec = brightness == ThemeBrightness::Dark ? HuxerDarkThemeSpec() : HuxerLightThemeSpec();
    spec.typography.family = fonts.ui;
    return spec;
}

// 窗口和终端共用完整样式，终端传入的主题已单独隐藏焦点环
ThemeDefinition BuildPanitermTheme(PanitermStyle style, ThemeSpec spec) {
    auto definition = HuxerThemeDefinition(spec);
    if (style.value == ps::UiStyle::Fluent) {
        const auto palette = FluentPalette(spec.brightness);
        definition.Set(palette);
        SetFluentStyles(definition, spec, palette);
    } else {
        definition.Set(BuildPanitermPalette(spec));
    }
    definition.Set(style);
    return definition;
}

// 每个窗口独立观察系统明暗偏好，共享应用的风格、字体与语言设置
[[huxerui::composable]]
export View PanitermWindowTheme(State<ps::AppSettings> settings, View content) {
    const ps::AppSettings& current = settings;
    const ThemeBrightness brightness = current.theme == ps::ThemePreference::System
        ? UseSystemThemeBrightness()
        : (current.theme == ps::ThemePreference::Dark ? ThemeBrightness::Dark : ThemeBrightness::Light);
    const PanitermFonts fonts = ResolvePanitermFonts(current);
    auto spec = BuildPanitermThemeSpec(brightness, fonts);
    if (current.ui_style == ps::UiStyle::Fluent) {
        spec = FluentThemeSpec(std::move(spec), FluentPalette(brightness));
    }
    Environment env;
    env.Set(fonts);
    if (!current.language.empty()) {
        env.Set(Locale::FromLanguageTag(current.language));
    }

    return ProvideEnvironment(
        std::move(env),
        Theme {
            BuildPanitermTheme(PanitermStyle{current.ui_style}, std::move(spec)),
            std::move(content),
        });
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
export ThemeDefinition SftpToolbarTheme(TextFieldStyle style, bool fluent = false) {
    style.outlined.minimum_height = fluent ? 28.0F : 32.0F;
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
export ThemeDefinition TerminalThemeDefinition(PanitermStyle style, ThemeSpec spec) {
    spec.interactions.focus_ring = FocusRing{Color::Transparent(), 0.0F, 0.0F};
    return BuildPanitermTheme(style, std::move(spec));
}

// 终端底色和前景跟随当前界面，ANSI 配色与选区使用终端库默认值
export ht::TerminalStyle BuildPanitermTerminalStyle(
    const ThemeSpec& theme,
    const PanitermFonts& fonts,
    int font_size,
    bool cursor_visible = true,
    PanitermStyle style = {}) {
    const auto palette = style.value == ps::UiStyle::Fluent
        ? FluentPalette(theme.brightness)
        : BuildPanitermPalette(theme);
    const float clamped = static_cast<float>(std::clamp(font_size, 10, 24));
    return ht::TerminalStyle{
        .font = fonts.Mono(clamped),
        // Nerd Font 的行盒已包含行距，避免再次拉高光标
        .line_height_scale = 1.0F,
        .foreground = palette.terminal_fg,
        .background = palette.terminal_bg,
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
