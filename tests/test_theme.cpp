import std;
import mcpplibs.mtest;
import huxerui;
import huxerui.terminal;
import paniterm.ui.palette;
import paniterm.ui.theme;

using namespace mcpplibs::mtest;
namespace ui = paniterm::ui;
namespace hui = huxerui;

UTest theme_defaults{"Light and dark windows use Huxer Design with the configured font", [] {
    ui::PanitermFonts fonts;
    fonts.ui = hui::FontFamily::Named("Paniterm Test");
    for (auto expected : {hui::HuxerLightThemeSpec(), hui::HuxerDarkThemeSpec()}) {
        const auto theme = ui::BuildPanitermThemeSpec(expected.brightness, fonts);
        expected.typography.family = fonts.ui;
        expect(theme == expected);

        const auto palette = ui::BuildPanitermPalette(theme);
        expect(palette.chrome_bg == theme.colors.surface);
        expect(palette.text_muted == theme.colors.on_surface_variant);
        expect(palette.accent_soft == theme.colors.primary_container);
    }
}};

UTest segment_motion{"Segment selection glides to the target without overshoot or stretch", [] {
    auto original = hui::SegmentedButtonStyle::Default();
    const auto style = ui::PanitermSegmentedButtonStyle(original);
    expect(std::holds_alternative<hui::TweenSpec>(style.selection_animation.value()));
    expect(style.selected_label == original.selected_label);
    expect(style.label_style.foreground == original.label_style.foreground);
    expect(style.minimum_height == original.minimum_height);
    expect(style.minimum_segment_width == original.minimum_segment_width);

    hui::MotionController position{0.0F};
    position.AnimateTo(200.0F, style.selection_animation.value());
    for (int frame = 0; frame <= 16; ++frame) {
        const float previous = position.Value();
        position.Advance(hui::FrameInfo{.timestamp = frame / 60.0, .delta_time = 1.0 / 60.0});
        expect(position.Value() >= previous);
        expect(position.Value() <= 200.0F);
    }
    expect(position.Value() == 200.0F);

    original.selection_animation = hui::SnapSpec{};
    const auto reduced = ui::PanitermSegmentedButtonStyle(original);
    expect(std::holds_alternative<hui::SnapSpec>(reduced.selection_animation.value()));
}};

UTest terminal_theme{"Terminal canvas follows the window and keeps the library ANSI palette", [] {
    const ui::PanitermFonts fonts;
    for (const auto& theme : {hui::HuxerLightThemeSpec(), hui::HuxerDarkThemeSpec()}) {
        const auto style = ui::BuildPanitermTerminalStyle(theme, fonts, 14);
        expect(style.foreground == theme.colors.on_surface);
        expect(style.background == ui::BuildPanitermPalette(theme).terminal_bg);
        expect(style.cursor == theme.colors.primary);
        expect(!style.ansi.has_value());
        expect(!style.selection.has_value());

        const auto hidden = ui::BuildPanitermTerminalStyle(theme, fonts, 14, false);
        expect(hidden.cursor == hui::Color::Transparent());
    }
}};
