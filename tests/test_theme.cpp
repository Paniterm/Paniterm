import std;
import mcpplibs.mtest;
import huxerui;
import huxerui.terminal;
import paniterm.settings;
import paniterm.ui.palette;
import paniterm.ui.segmented_bar;
import paniterm.ui.tabs;
import paniterm.ui.theme;

using namespace mcpplibs::mtest;
namespace ui = paniterm::ui;
namespace ps = paniterm::session;
namespace hui = huxerui;

namespace {

// 从原生控件的绘制命令取出选中胶囊，连同父节点的布局位移一起检查
std::optional<hui::Rect> FindGlider(const hui::RenderNode& node, const hui::VisualFill& fill, hui::Point origin = {}) {
    origin.x += node.offset.x;
    origin.y += node.offset.y;
    for (const auto& command : node.content.Commands()) {
        const auto* rect = std::get_if<hui::DrawRectCommand>(&command);
        if (rect && hui::VisualFill(rect->brush) == fill) {
            auto bounds = rect->rect;
            bounds.x += origin.x;
            bounds.y += origin.y;
            return bounds;
        }
    }
    for (const auto* child : node.children) {
        if (auto bounds = FindGlider(*child, fill, origin)) {
            return bounds;
        }
    }
    return std::nullopt;
}

// 用可控时钟驱动真实的 SDK 控件，使测试不依赖系统刷新率和本机字体
class ControlWindow final : public hui::UiWindow, public hui::Runtime {
public:
    ControlWindow() : hui::Runtime([](std::function<void()> callback) { callback(); }) {}

    ~ControlWindow() override {
        hui::UiWindow::Retire();
        hui::Runtime::Retire();
    }

    // 将待测视图挂载到指定尺寸的无头窗口
    void Start(hui::ViewFactory content, hui::WindowMetrics metrics) {
        InitializeApplication(app_);
        InitializeWindow(*this, std::move(content), app_.options.window);
        SetWindowMetrics(metrics);
    }

    // 用完整的按下和抬起事件检查选项命中和回调
    void Click(hui::Point position) {
        HandlePointerEvent({
            .type = hui::PointerEventType::Down,
            .position = position,
            .changed_button = hui::PointerButton::Primary,
            .pressed_buttons = hui::PointerButton::Primary,
        });
        HandlePointerEvent({
            .type = hui::PointerEventType::Up,
            .position = position,
            .changed_button = hui::PointerButton::Primary,
        });
    }

    // 模拟 60 Hz 下的下一帧，读取胶囊在窗口中的实际位置
    hui::Rect NextFrame() {
        time_ += 1.0 / 60.0;
        const auto& frame = BuildFrame().render_frame;
        return FindGlider(*frame.scene.root, fill_).value();
    }

    void OnRuntimeStopped() override {}
    void RequestFrameAt(double) override {}
    double Now() const noexcept override { return time_; }
    hui::FontMetrics Metrics(const hui::Font&) override { return {}; }
    hui::TextRunMetrics MeasureRun(
        std::string_view, const hui::TextStyle&, const hui::TextShapingOptions&) override {
        return {};
    }

    // 模拟不同字重的字宽差异，避免等宽测量掩盖切换造成的布局变化
    hui::TextLayoutMetrics MeasureText(
        const hui::AttributedText& text, const hui::TextStyle& style, float width,
        const hui::TextLayoutOptions&) override {
        const float advance = style.font.Weight() == hui::FontWeight::SemiBold ? 8.0F : 7.5F;
        const float natural = advance * static_cast<float>(text.PlainText().size());
        return {.size = {std::min(natural, width), 16.0F}, .line_count = 1};
    }

    hui::State<std::size_t> selected;

private:
    // 与主窗口一致，避免调试浮层拦截右上角选项的点击
    const hui::Application app_{[]() -> hui::View { return hui::Spacer(); }, {.show_debug_overlay = false}};
    double time_ = 0.0;
    const hui::VisualFill fill_ = hui::SegmentedButtonStyle::Default().selected_background;
};

} // namespace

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

UTest live_style{"Changing UI style keeps the mounted content and terminal color mode", [] {
    hui::State<ps::AppSettings> settings;
    hui::State<int> draft;
    ps::UiStyle window_style = ps::UiStyle::Huxer;
    ps::UiStyle terminal_style = ps::UiStyle::Huxer;
    hui::ThemeBrightness brightness = hui::ThemeBrightness::Light;
    ControlWindow window;
    window.Start([&]() -> hui::View {
        settings = hui::UseState(ps::AppSettings{
            .theme = ps::ThemePreference::Dark,
            .ui_font_family = "Test UI",
            .terminal_font_family = "Test Mono",
        });
        return ui::PanitermWindowTheme(settings, hui::Scope([&]() -> hui::View {
            draft = hui::UseState(0);
            const auto style = hui::UseEnvironment<ui::PanitermStyle>();
            window_style = style.value;
            return hui::Theme {
                ui::TerminalThemeDefinition(style, hui::UseTheme()),
                hui::Scope([&]() -> hui::View {
                    terminal_style = hui::UseEnvironment<ui::PanitermStyle>().value;
                    brightness = hui::UseTheme().brightness;
                    expect(hui::UseTheme().interactions.focus_ring.width == 0.0F);
                    return hui::Spacer();
                }),
            };
        }));
    }, {.viewport = {480.0F, 240.0F}});
    (void)window.BuildFrame();
    expect(brightness == hui::ThemeBrightness::Dark);
    draft = 42;
    settings.Update([](ps::AppSettings& value) { value.ui_style = ps::UiStyle::Fluent; });
    (void)window.BuildFrame();
    expect(window_style == ps::UiStyle::Fluent);
    expect(terminal_style == ps::UiStyle::Fluent);
    expect(brightness == hui::ThemeBrightness::Dark);
    expect(draft.Get() == 42);

    settings.Update([](ps::AppSettings& value) { value.theme = ps::ThemePreference::Light; });
    (void)window.BuildFrame();
    expect(brightness == hui::ThemeBrightness::Light);
    expect(terminal_style == ps::UiStyle::Fluent);
    expect(draft.Get() == 42);
}};

UTest segment_motion{"Segment selection accelerates and decelerates symmetrically", [] {
    auto original = hui::SegmentedButtonStyle::Default();
    const auto style = ui::PanitermSegmentedButtonStyle(original);
    expect(std::holds_alternative<hui::TweenSpec>(style.selection_animation.value()));
    expect(style.selected_label == original.selected_label);
    expect(style.label_style.foreground == original.label_style.foreground);
    expect(style.minimum_height == original.minimum_height);
    expect(style.minimum_segment_width == original.minimum_segment_width);

    const auto& animation = style.selection_animation.value();
    const double duration = std::get<hui::TweenSpec>(animation).duration;
    hui::MotionController right{0.0F};
    hui::MotionController left{200.0F};
    right.AnimateTo(200.0F, animation);
    left.AnimateTo(0.0F, animation);
    std::array<float, 13> positions{};
    for (std::size_t i = 0; i < positions.size(); ++i) {
        hui::FrameInfo frame{.timestamp = i * duration / 12.0, .delta_time = duration / 12.0};
        right.Advance(frame);
        left.Advance(frame);
        positions[i] = right.Value();
        expect(std::abs(right.Value() + left.Value() - 200.0F) < 0.001F);
    }
    expect(positions[1] > 0.0F && positions[1] < 10.0F);
    expect(positions[11] > 190.0F && positions[11] < 200.0F);
    expect(positions.back() == 200.0F);

    original.selection_animation = hui::SnapSpec{};
    const auto reduced = ui::PanitermSegmentedButtonStyle(original);
    expect(std::holds_alternative<hui::SnapSpec>(reduced.selection_animation.value()));
}};

UTest segment_geometry{"SegmentedButton moves both edges toward the latest selection", [] {
    ControlWindow window;
    window.Start([&window]() -> hui::View {
        window.selected = hui::UseState(std::size_t{0});
        return hui::HuxerTheme {
            hui::HuxerLightThemeSpec(),
            hui::Row {
                ui::SegmentedBar(
                    {"Hosts", "Recent", "System SSH"},
                    window.selected.Get(),
                    [selected = window.selected](std::size_t index) { selected = index; }),
            },
        };
    }, {.viewport = {480.0F, 60.0F}});
    const auto first = window.NextFrame();
    const float last_x = first.x + 2.0F * first.width;
    auto previous = first;
    const auto move = [&](std::size_t index, int frames) {
        window.selected = index;
        const float target = first.x + static_cast<float>(index) * first.width;
        for (int i = 0; i < frames; ++i) {
            const auto pill = window.NextFrame();
            expect(pill.width == first.width);
            expect(pill.x >= std::min(previous.x, target));
            expect(pill.x <= std::max(previous.x, target));
            previous = pill;
        }
    };
    move(2, 18);
    expect(previous.x == last_x);
    move(0, 6);
    expect(previous.x > first.x && previous.x < last_x);
    move(2, 18);
    expect(previous.x == last_x);
    move(0, 18);
    expect(previous.x == first.x);
    move(2, 6);
    expect(previous.x > first.x && previous.x < last_x);
    move(0, 18);
    expect(previous.x == first.x);
    move(1, 18);
    expect(previous.x == first.x + first.width);
}};

UTest segment_auth{"Stretched authentication segments move smoothly when fields change", [] {
    ControlWindow window;
    window.Start([&window]() -> hui::View {
        window.selected = hui::UseState(std::size_t{0});
        const auto index = window.selected.Get();
        return hui::HuxerTheme {
            hui::HuxerLightThemeSpec(),
            hui::Column {
                ui::SegmentedBar(
                    {"自动", "公钥", "密码"},
                    index,
                    [selected = window.selected](std::size_t value) { selected = value; }),
                index == 1 ? hui::View{} : hui::View(hui::Text("Password")),
                index == 2 ? hui::View{} : hui::View(hui::Text("Key")),
            }.With(
                hui::Padding(hui::EdgeInsets::All(12.0F)),
                hui::CrossAlign(hui::CrossAxisAlignment::Stretch)),
        };
    }, {.viewport = {288.0F, 140.0F}});

    const auto first = window.NextFrame();
    expect(first.x == 15.0F && first.width == 86.0F);
    const auto select = [&](std::size_t index) {
        window.Click({
            first.x + (static_cast<float>(index) + 0.5F) * first.width,
            first.y + first.height * 0.5F,
        });
        expect(window.selected.Get() == index);
    };
    select(1);
    auto pill = first;
    for (int i = 0; i < 6; ++i) {
        pill = window.NextFrame();
    }
    expect(pill.x > first.x && pill.x < first.x + first.width);
    select(0);
    for (int i = 0; i < 18; ++i) {
        const auto next = window.NextFrame();
        expect(next.width == first.width);
        expect(next.x >= first.x && next.x <= pill.x);
        pill = next;
    }
    expect(pill.x == first.x);
    select(2);
    for (int i = 0; i < 18; ++i) {
        pill = window.NextFrame();
    }
    expect(pill.x == first.x + 2.0F * first.width);
}};

UTest title_drag{"Title bar gaps remain draggable after opening session tabs", [] {
    for (int count : {0, 1, 2}) {
        ControlWindow window;
        window.Start([count]() -> hui::View {
            std::vector<hui::View> tabs;
            for (int i = 0; i < count; ++i) {
                tabs.push_back(hui::Row{}.With(hui::Frame{.width = 90.0F, .height = 28.0F}).OnClick([] {}));
            }
            return hui::Column {
                hui::WindowTitleBar {
                    ui::TitleBarTabs(std::move(tabs)),
                    hui::Row{}.With(hui::Frame{.width = 60.0F, .height = 28.0F}).OnClick([] {}),
                },
            }.With(hui::CrossAlign(hui::CrossAxisAlignment::Stretch));
        }, {.viewport = {480.0F, 100.0F}, .title_bar = hui::WindowTitleBarMetrics{.height = 40.0F}});
        (void)window.BuildFrame();
        expect(window.IsWindowDragRegion({220.0F, 20.0F}));
        expect(window.IsWindowDragRegion({20.0F, 20.0F}) == (count == 0));
        expect(window.IsWindowDragRegion({92.0F, 20.0F}));
        expect(window.IsWindowDragRegion({110.0F, 20.0F}) == (count < 2));
        expect(!window.IsWindowDragRegion({450.0F, 20.0F}));
        expect(!window.IsWindowDragRegion({220.0F, 70.0F}));
    }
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
