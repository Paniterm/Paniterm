import std;
import mcpplibs.mtest;
import mcpplibs.os;
import huxerui;
import huxerui.testing;
import app.resources;
import huxerui.terminal;
import paniterm.settings;
import paniterm.ssh;
import paniterm.workspace;
import paniterm.ui.sftp;
import paniterm.ui.connect_types;
import paniterm.ui.session_workspace;
import paniterm.ui.sftp_ops;
import paniterm.ui.sftp_tree;
import paniterm.ui.palette;
import paniterm.ui.fluent_motion;
import paniterm.ui.fluent_navigation;
import paniterm.ui.fluent_theme;
import paniterm.ui.home_layout;
import paniterm.ui.kit;
import paniterm.ui.segmented_bar;
import paniterm.ui.tabs;
import paniterm.ui.theme;

using namespace mcpplibs::mtest;
namespace ssh = paniterm::ssh;
namespace ui = paniterm::ui;
namespace ps = paniterm::session;
namespace hui = huxerui;
namespace ht = huxerui::testing;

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

// 无头窗口与实际应用共用 hrc 生成的资源，测试不读取用户配置
class TestResources final : public hui::PlatformResources {
public:
    // 使用默认语言与缩放比例
    hui::ResourceConfiguration Configuration() const override {
        return {};
    }

    // 从测试程序同目录加载构建好的图标和字符串
    std::optional<hui::InputStream> OpenRead(std::string_view path) override {
        auto stream = folder_.Resolve(path).OpenRead();
        if (stream.Succeeded()) {
            return std::move(stream).Value();
        }
        if (stream.Error().code == hui::IoErrorCode::NotFound) {
            return std::nullopt;
        }
        throw std::runtime_error(stream.Error().message);
    }

private:
    // huxerui.rules 在 macOS 的测试程序旁直接部署 HuxerUI 目录
    const hui::File folder_{(mcpplibs::os::env::image().value().parent_path() /
        (mcpplibs::os::is_macos ? "HuxerUI" : "paniterm.resources")).u8string()};
};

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

    // 返回当前提交的画面，调用方只在下一帧前读取节点
    const hui::RenderNode& Advance() {
        time_ += 1.0 / 60.0;
        return *BuildFrame().render_frame.scene.root;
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

UTest dropdown_width{"Icon dropdown choices stay anchored to the field and remain selectable", [] {
    for (const float width : {1340.0F, 420.0F}) {
        hui::Application application([]() -> hui::View {
            const bool wide = hui::UseWindow().ClientSize().width > 600.0F;
            const auto selected = hui::UseState(std::size_t{0});
            const auto settings = hui::UseState(ps::AppSettings{
                .ui_style = wide ? ps::UiStyle::Huxer : ps::UiStyle::Fluent,
                .theme = wide ? ps::ThemePreference::Dark : ps::ThemePreference::Light,
                .ui_font_family = "Test UI",
                .terminal_font_family = "Test Mono",
            });
            return ui::PanitermWindowTheme(settings, hui::Row {
                hui::Spacer().With(hui::Grow{}),
                ui::DropdownSelect({
                    {.icon = app::images::icon_theme_system, .label = "Automatic", .key = "automatic"},
                    {.icon = app::images::icon_theme_system, .label = "Noto Sans CJK SC", .key = "noto"},
                }, selected.Get(), [selected](std::size_t index) { selected = index; }, app::strings::settings_ui_font_family)
                    .With(hui::Frame{.width = 270.0F}).Key("font-picker"),
            }.With(hui::Padding(hui::EdgeInsets::All(20.0F))));
        }, {.show_debug_overlay = false});
        ht::UiTest window(application, {.viewport = {width, 500.0F},
                               .resource_provider = std::make_shared<TestResources>()});
        window.Pump();
        const ht::UiPointerOptions mouse{.device_kind = hui::PointerDeviceKind::Mouse};
        auto picker = window.Find(ht::UiSelector::Key("font-picker"));
        const auto field = picker.One().bounds;
        picker.Tap(mouse);
        window.Pump();
        window.Pump(std::chrono::milliseconds(300));
        auto option = window.Find(ht::UiSelector::Key("noto"));
        const auto row = option.One().bounds;
        expect(row.width > 0.0F && row.width <= field.width);
        expect(row.x >= field.x && row.x + row.width <= field.x + field.width);
        option.Tap(mouse);
        window.Pump();
        expect(picker.Find(ht::UiSelector::Key("noto")).Exists());
    }
}};

UTest live_style{"Changing UI style keeps the mounted content and terminal color mode", [] {
    hui::State<ps::AppSettings> settings;
    hui::State<int> draft;
    ps::UiStyle window_style = ps::UiStyle::Huxer;
    ui::PanitermPalette palette;
    hui::Color accent;
    float switch_width = 0.0F;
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
            palette = hui::UseEnvironment<ui::PanitermPalette>();
            accent = hui::UseTheme().colors.primary;
            switch_width = hui::UseEnvironment<hui::SwitchStyle>().width;
            return hui::Theme {
                ui::TerminalThemeDefinition(style, hui::UseTheme()),
                hui::Scope([&]() -> hui::View {
                    terminal_style = hui::UseEnvironment<ui::PanitermStyle>().value;
                    expect(hui::UseEnvironment<ui::PanitermPalette>().fluent == (terminal_style == ps::UiStyle::Fluent));
                    brightness = hui::UseTheme().brightness;
                    expect(hui::UseTheme().interactions.focus_ring.width == 0.0F);
                    return hui::Spacer();
                }),
            };
        }));
    }, {.viewport = {480.0F, 240.0F}});
    (void)window.BuildFrame();
    expect(brightness == hui::ThemeBrightness::Dark);
    expect(!palette.fluent);
    draft = 42;
    settings.Update([](ps::AppSettings& value) { value.ui_style = ps::UiStyle::Fluent; });
    (void)window.BuildFrame();
    expect(window_style == ps::UiStyle::Fluent);
    expect(palette.fluent);
    expect(switch_width == 40.0F);
    expect(accent == hui::Color::Rgb(76, 194, 255));
    expect(palette.terminal_bg == hui::Color::Rgb(24, 25, 28));
    expect(terminal_style == ps::UiStyle::Fluent);
    expect(brightness == hui::ThemeBrightness::Dark);
    expect(draft.Get() == 42);

    settings.Update([](ps::AppSettings& value) { value.theme = ps::ThemePreference::Light; });
    (void)window.BuildFrame();
    expect(brightness == hui::ThemeBrightness::Light);
    expect(accent == hui::Color::Rgb(0, 103, 192));
    expect(palette.terminal_bg == hui::Color::White());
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

UTest fluent_grid{"Host cards share the measured row without a trailing gap", [] {
    for (const auto [width, columns] : std::array{
            std::pair{240.0F, 1U}, std::pair{617.0F, 1U}, std::pair{618.0F, 2U},
            std::pair{884.0F, 2U}, std::pair{1176.0F, 3U}, std::pair{1246.0F, 4U}}) {
        const auto grid = ui::MeasureCardGrid(width);
        expect(grid.columns == columns);
        expect(std::abs(grid.width * columns + (columns - 1) * 10.0F - width) < 0.001F);
    }
}};

UTest fluent_measurements{"Indicator stretch is bounded and latency uses the same thresholds in both modes", [] {
    const hui::Rect home{8.0F, 0.0F, 28.0F, 2.5F};
    const hui::Rect tab{530.0F, 0.0F, 64.0F, 2.5F};
    const auto middle = ui::IndicatorMidpoint(home, tab, ui::IndicatorKind::Tabs);
    expect(middle.width == 91.0F);
    expect(middle.x > home.x && middle.x < tab.x);
    const auto rail = ui::IndicatorMidpoint({0, 58, 3, 16}, {0, 218, 3, 16}, ui::IndicatorKind::Navigation);
    expect(rail.height == 36.0F);
    expect(rail.y == 96.0F);
    for (const auto brightness : {hui::ThemeBrightness::Dark, hui::ThemeBrightness::Light}) {
        const auto palette = ui::FluentPalette(brightness);
        const auto theme = ui::FluentThemeSpec(ui::BuildPanitermThemeSpec(brightness, {}), palette);
        const auto terminal = ui::BuildPanitermTerminalStyle(theme, {}, 14, true, {ps::UiStyle::Fluent});
        expect(terminal.background == palette.terminal_bg);
        expect(terminal.foreground == palette.terminal_fg);
        expect(!terminal.ansi.has_value());
        expect(!terminal.selection.has_value());
        const auto error = theme.colors.error;
        expect(ui::FluentLatencyColor(99, palette, error) == palette.success);
        expect(ui::FluentLatencyColor(100, palette, error) == palette.warning);
        expect(ui::FluentLatencyColor(249, palette, error) == palette.warning);
        expect(ui::FluentLatencyColor(250, palette, error) == error);
        expect(ui::FluentLatencyColor(-1, palette, error) == error);
    }
}};

UTest fluent_grid_layout{"A partial host row keeps the same columns across live resizing", [] {
    ControlWindow window;
    int selected = -1;
    window.Start([&]() -> hui::View {
        std::vector<hui::View> cards;
        for (int i = 0; i < 3; ++i) {
            cards.push_back(hui::Row{}.With(hui::Frame{.height = 80.0F})
                .OnClick([&selected, i] { selected = i; }));
        }
        return ui::HostCardGrid(std::move(cards));
    }, {.viewport = {884.0F, 360.0F}});
    window.Advance();
    window.Click({875.0F, 25.0F});
    expect(selected == 1);
    window.Click({400.0F, 120.0F});
    expect(selected == 2);
    window.SetWindowMetrics({.viewport = {1176.0F, 360.0F}});
    window.Advance();
    window.Click({425.0F, 30.0F});
    expect(selected == 1);
    window.Click({1174.0F, 30.0F});
    expect(selected == 2);
}};

UTest fluent_tab_strip{"Session tabs shrink equally and retain a draggable gap", [] {
    ControlWindow window;
    int selected = -1;
    window.Start([&]() -> hui::View {
        std::vector<hui::View> tabs;
        for (int i = 0; i < 3; ++i) {
            tabs.push_back(hui::Row{}.OnClick([&selected, i] { selected = i; }));
        }
        return hui::Column {
            hui::WindowTitleBar {ui::TitleBarTabs(std::move(tabs), true)},
        }.With(hui::CrossAlign(hui::CrossAxisAlignment::Stretch));
    }, {.viewport = {428.0F, 150.0F}, .title_bar = hui::WindowTitleBarMetrics{.height = 44.0F}});
    window.Advance();
    window.Click({128.0F, 20.0F});
    expect(selected == 0);
    window.Click({149.0F, 20.0F});
    expect(selected == 1);
    window.Click({416.0F, 20.0F});
    expect(selected == 2);
    expect(window.IsWindowDragRegion({142.0F, 20.0F}));
}};

// 仅提供本地目录树，意外的写操作必须让测试失败
class DirectoryTree final : public ssh::SftpClient {
    template<class T>
    using Result = hui::terminal::TerminalResult<T>;

public:
    // 记录界面请求的路径，在根目录下提供两个可以进入的文件夹
    hui::Task<Result<std::vector<ssh::SftpEntry>>> ListDirAsync(std::string path) override {
        requests.push_back(path);
        std::vector<ssh::SftpEntry> entries;
        if (path == "/") {
            entries.push_back({"docs", "/docs", ssh::SftpEntryKind::Directory});
            entries.push_back({"etc", "/etc", ssh::SftpEntryKind::Directory});
        } else if (path == "/docs") {
            entries.push_back({"guide", "/docs/guide", ssh::SftpEntryKind::Directory});
        } else if (path == "/docs/guide") {
            entries.push_back({"index.md", "/docs/guide/index.md", ssh::SftpEntryKind::File});
        } else if (path == "/etc") {
            entries.push_back({"app.conf", "/etc/app.conf", ssh::SftpEntryKind::File});
        }
        co_return Result<std::vector<ssh::SftpEntry>>::Success(std::move(entries));
    }

    // 测试不依赖真实用户目录
    hui::Task<Result<std::string>> RealPathAsync(std::string) override {
        co_return Result<std::string>::Success("/");
    }

    // 目录浏览不应调用以下传输和修改接口
    hui::Task<Result<void>> MkdirAsync(std::string) override {
        throw std::logic_error("Unexpected mkdir");
    }
    hui::Task<Result<void>> RenameAsync(std::string, std::string) override {
        throw std::logic_error("Unexpected rename");
    }
    hui::Task<Result<void>> RemoveAsync(std::string, bool) override {
        throw std::logic_error("Unexpected remove");
    }
    hui::Task<Result<std::uint64_t>> UploadFileAsync(
        hui::FileReference, std::string, ssh::TransferProgressFn, std::shared_ptr<std::atomic<bool>>) override {
        throw std::logic_error("Unexpected upload");
    }
    hui::Task<Result<std::uint64_t>> UploadLocalPathAsync(
        std::string, std::string, ssh::TransferProgressFn, std::shared_ptr<std::atomic<bool>>) override {
        throw std::logic_error("Unexpected upload");
    }
    hui::Task<Result<std::uint64_t>> DownloadFileAsync(
        std::string, hui::File, std::uint64_t, ssh::TransferProgressFn, std::shared_ptr<std::atomic<bool>>) override {
        throw std::logic_error("Unexpected download");
    }

    // 内存客户端没有外部连接
    hui::Task<Result<void>> CloseAsync() override {
        co_return Result<void>::Success();
    }

    std::vector<std::string> requests;
};

class MonitorConnection final : public ssh::SshSessionController {
    template<class T>
    using Result = hui::terminal::TerminalResult<T>;

public:
    int requests = 0;

    hui::Task<Result<ssh::SshExecResult>> ExecCommandAsync(std::string, int) override {
        ++requests;
        co_return Result<ssh::SshExecResult>::Success({
            .exit_code = 0, .stdout_text = "CPU 10 0 5 50 0 0 0 0\nMEM 2048 512\nROOT 8192 4096\n"});
    }
    bool IsSessionAlive() const noexcept override { return true; }
    hui::Task<Result<std::unique_ptr<hui::terminal::TerminalBackend>>> OpenTerminalAsync(
        hui::terminal::TerminalSize) override {
        throw std::logic_error("Unexpected terminal open");
    }
    hui::Task<Result<void>> CloseAsync() override { co_return Result<void>::Success(); }
};

UTest ssh_columns{"SSH workspace docks files and monitor around the terminal and suspends hidden polling", [] {
    const auto connection = std::make_shared<MonitorConnection>();
    hui::Application app([]() -> hui::View {
        const auto settings = hui::UseState(ps::AppSettings{
            .ui_font_family = "Test UI", .terminal_font_family = "Test Mono"});
        const auto files = hui::UseState(true);
        const auto sidebar = hui::UseState(true);
        const auto drawer = hui::UseState(ui::SessionDrawer::None);
        ps::WorkspaceTabs tabs;
        tabs.AppendTab(ps::SessionKind::Ssh, "Test", false, ssh::HostConfig{});
        auto& tab = tabs.tabs.front();
        tab.sftp_open = files.Get();
        tab.sftp = hui::UseService<DirectoryTree>();
        tab.ssh_controller = hui::UseService<MonitorConnection>();
        return ui::PanitermWindowTheme(settings, ui::SessionWorkspaceView(
            tab, {}, tabs, {}, settings.Get(), sidebar, drawer,
            {.on_toggle_sftp = [files] { files = !files.Get(); }}));
    }, {
        .show_debug_overlay = false,
        .application_hooks = {[connection](hui::ApplicationContext& context) {
            context.Provide(std::make_shared<DirectoryTree>());
            context.Provide(std::make_shared<ui::SftpStoreRegistry>());
            context.Provide(connection);
        }},
    });
    ht::UiTest window(app, {.viewport = {1340.0F, 800.0F}, .resource_provider = std::make_shared<TestResources>()});
    window.Pump();
    window.Pump();
    auto by_key = [&](std::string key) { return window.Find(ht::UiSelector::Key(key)); };
    // 组合函数的 Scope 和内部布局可能共享键，两者边界相同。
    auto bounds = [&](std::string key) { return by_key(key).All().at(0).bounds; };
    auto toggle = [&](std::string key) {
        const auto button = bounds(key);
        window.TapAt({button.x + button.width / 2, button.y + button.height / 2},
                     {.device_kind = hui::PointerDeviceKind::Mouse});
    };
    const auto left = bounds("session_files");
    const auto center = bounds("terminal_stage");
    const auto right = bounds("session_sidebar");
    expect(left.width >= 230 && left.x + left.width <= center.x);
    expect(center.width > 600 && center.x + center.width <= right.x);
    expect(right.width >= 240 && bounds("session_metrics").x >= right.x);
    expect(bounds("sftp_filter").width > 150 && bounds("sftp_path").width > 120);
    expect(connection->requests == 1);
    window.Pump(std::chrono::seconds(4));
    window.Pump();
    expect(connection->requests == 2);
    toggle("toggle_overview");
    window.Pump();
    expect(!by_key("session_sidebar").Exists());
    expect(bounds("terminal_stage").width > center.width);
    window.Pump(std::chrono::seconds(4));
    window.Pump();
    expect(connection->requests == 2);
    toggle("toggle_files");
    window.Pump();
    expect(!by_key("session_files").Exists());
    expect(bounds("terminal_stage").width >= 1330);
    toggle("toggle_overview");
    window.Pump();
    expect(connection->requests == 3);
    window.SetWindowMetrics({.viewport = {520.0F, 560.0F}});
    window.Pump();
    expect(!by_key("session_sidebar").Exists());
    expect(bounds("terminal_stage").width >= 510);
    toggle("toggle_overview");
    window.Pump(std::chrono::milliseconds(400));
    expect(by_key("session_metrics").Exists());
}};

UTest sftp_sidebar_tree{"SFTP sidebar expands siblings in place and prunes hidden selections", [] {
    const auto client = std::make_shared<DirectoryTree>();
    const auto registry = std::make_shared<ui::SftpStoreRegistry>();
    const auto store = registry->GetOrCreate(1);
    hui::Application app([]() -> hui::View {
        const auto settings = hui::UseState(ps::AppSettings{
            .ui_style = ps::UiStyle::Fluent, .theme = ps::ThemePreference::Light,
            .ui_font_family = "Test UI", .terminal_font_family = "Test Mono"});
        return ui::PanitermWindowTheme(settings,
            ui::SftpPanel(1, hui::UseService<DirectoryTree>(), "/", ui::SftpLayout::Sidebar));
    }, {
        .show_debug_overlay = false,
        .application_hooks = {[registry, client](hui::ApplicationContext& context) {
            context.Provide(registry);
            context.Provide(client);
        }},
    });
    ht::UiTest window(app, {.viewport = {292.0F, 600.0F}, .resource_provider = std::make_shared<TestResources>()});
    auto pump = [&] {
        window.Pump(std::chrono::milliseconds(40));
        window.Pump();
    };
    auto find = [&](std::string key) { return window.Find(ht::UiSelector::Key(key)); };
    auto tap = [&](std::string key) {
        const auto rect = find(key).All().at(0).bounds;
        window.TapAt({rect.x + rect.width / 2, rect.y + rect.height / 2},
                     {.device_kind = hui::PointerDeviceKind::Mouse});
        pump();
    };
    pump();
    expect(client->requests.size() == 1 && !find("/docs/guide").Exists());
    tap("/docs");
    expect(client->requests.size() == 2 && client->requests.back() == "/docs");
    expect(find("/docs/guide").Exists() && find("/etc").Exists());
    const auto first = find("sftp:toggle:/docs").All().at(0).bounds;
    const auto child = find("sftp:toggle:/docs/guide").All().at(0).bounds;
    expect(child.x > first.x && child.y > first.y);
    tap("sftp:toggle:/docs/guide");
    tap("/etc");
    expect(store->current_path == "/" && client->requests.size() == 4);
    expect(find("/docs/guide/index.md").Exists() && find("/etc/app.conf").Exists());

    auto matches = store->tree.Rows(store->entries, "INDEX");
    expect(matches.entries.size() == 3 && matches.entries.front().full_path == "/docs");
    expect(matches.selectable_paths.size() == 1 && matches.selectable_paths.front() == "/docs/guide/index.md");
    ui::RemoveNestedTargets(matches.entries);
    expect(matches.entries.size() == 1 && matches.entries.front().full_path == "/docs");
    std::vector<ssh::SftpEntry> duplicates{
        {"index.md", "/docs/index.md", ssh::SftpEntryKind::File},
        {"index.md", "/docs/guide/index.md", ssh::SftpEntryKind::File}};
    ui::DistinguishDownloadNames(duplicates);
    expect(duplicates.back().name == "index (2).md" && duplicates.back().full_path == "/docs/guide/index.md");
    tap("/docs/guide/index.md");
    expect(store->selection.IsSelected("/docs/guide/index.md"));
    tap("sftp:toggle:/docs");
    expect(!find("/docs/guide").Exists() && find("/etc/app.conf").Exists());
    expect(store->selection.selected.empty());
    tap("sftp:collapse_all");
    expect(!find("/etc/app.conf").Exists() && store->tree.branches.empty());
    expect(client->requests.size() == 4);
}};

UTest sftp_folder{"SFTP selection survives a committed frame and a second click opens a folder", [] {
    const auto store = std::make_shared<ui::SftpBrowserStore>();
    const auto tree = std::make_shared<DirectoryTree>();
    const auto registry = std::make_shared<ui::SftpStoreRegistry>();
    registry->stores[1] = store;
    hui::Application app([]() -> hui::View {
        const auto settings = hui::UseState(ps::AppSettings{
            .ui_style = ps::UiStyle::Fluent,
            .theme = ps::ThemePreference::Dark,
            .ui_font_family = "Test UI",
            .terminal_font_family = "Test Mono",
        });
        return ui::PanitermWindowTheme(settings, ui::SftpPanel(1, hui::UseService<DirectoryTree>(), "/"));
    }, {
        .show_debug_overlay = false,
        .application_hooks = {[registry, tree](hui::ApplicationContext& context) {
            context.Provide(registry);
            context.Provide(tree);
        }},
    });
    ht::UiTest window(app, {.viewport = {1120.0F, 238.0F}, .resource_provider = std::make_shared<TestResources>()});
    window.Pump();
    window.Pump();
    expect(store->current_path == "/");
    expect(store->entries.size() == 2);

    const ht::UiPointerOptions mouse{.device_kind = hui::PointerDeviceKind::Mouse};
    auto click = [&](const std::string& key) {
        window.Find(ht::UiSelector::Key(key)).Tap(mouse);
        window.Pump(std::chrono::milliseconds(40));
    };
    click("/docs");
    expect(store->selection.IsSelected("/docs"));
    expect(tree->requests.size() == 1);

    // 跨过双击时间窗的第二次点击只选中，第三次才打开
    window.Pump(std::chrono::milliseconds(850));
    click("/docs");
    expect(store->current_path == "/");
    click("/docs");
    expect(store->current_path == "/docs");
    click("sftp:parent");
    click("sftp:parent");
    expect(store->current_path == "/");
    expect(tree->requests.size() == 3);

    // 快速点击不同目录也不能误打开，箭头单击直接进入
    click("/docs");
    click("/etc");
    expect(store->current_path == "/");
    expect(store->selection.IsSelected("/etc"));
    click("sftp:open:/etc");
    expect(store->current_path == "/etc");
    click("sftp:open:/");
    expect(store->current_path == "/");
    expect(tree->requests.size() == 5);

    // 在名称处使用真实鼠标事件，组合键多选不应打开目录
    auto select_name = [&](std::string key, hui::KeyModifiers modifiers) {
        const auto bounds = window.Find(ht::UiSelector::Key(key)).One().bounds;
        hui::PointerEvent event{
            .type = hui::PointerEventType::Down,
            .pointer_id = 1,
            .position = {bounds.x + 50.0F, bounds.y + bounds.height * 0.5F},
            .changed_button = hui::PointerButton::Primary,
            .pressed_buttons = hui::PointerButton::Primary,
            .modifiers = modifiers,
        };
        window.SendPointer(event);
        window.Pump();
        event.type = hui::PointerEventType::Up;
        event.pressed_buttons = hui::PointerButton::None;
        window.SendPointer(event);
        window.Pump(std::chrono::milliseconds(40));
    };
    select_name("/docs", {});
    select_name("/etc", {.control = !mcpplibs::os::is_macos, .meta = mcpplibs::os::is_macos});
    expect(store->selection.selected.size() == 2);
    select_name("/docs", {});
    select_name("/etc", {.shift = true});
    expect(store->selection.selected.size() == 2);
    expect(tree->requests.size() == 5);
    select_name("/etc", {});
    expect(store->current_path == "/");
    window.PressKey(hui::Key::Enter);
    window.Pump();
    expect(store->current_path == "/etc");
}};

UTest fluent_hover{"Fluent rail animates the icon once when entering anywhere in the row", [] {
    hui::Application app([]() -> hui::View {
        const auto settings = hui::UseState(ps::AppSettings{.ui_style = ps::UiStyle::Fluent,
            .theme = ps::ThemePreference::Light, .ui_font_family = "Test UI", .terminal_font_family = "Test Mono"});
        const auto nav = hui::UseState(ui::HomeNavigation{});
        return ui::PanitermWindowTheme(settings, hui::Row {
            ui::NavigationRail(nav, {3, 2, 1}, false, [](ui::HomePage) {}),
        }.With(hui::CrossAlign(hui::CrossAxisAlignment::Stretch)));
    }, {.show_debug_overlay = false});
    ht::UiTest window(app, {.viewport = {960.0F, 500.0F}, .resource_provider = std::make_shared<TestResources>()});
    window.Pump();
    auto hover = [&](float x, float y) {
        window.SendPointer({.type = hui::PointerEventType::Move, .position = {x, y},
            .device_kind = hui::PointerDeviceKind::Mouse});
        window.Pump();
        window.Pump(std::chrono::milliseconds(32));
    };
    auto hosts = window.Find(ht::UiSelector::Key("nav-0"));
    auto icon = hosts.Find(ht::UiSelector::Type<hui::Image>());
    auto gear = window.Find(ht::UiSelector::Key("nav-4")).Find(ht::UiSelector::Type<hui::Image>());
    const auto row = hosts.One().bounds;
    const auto initial = icon.One().bounds;
    hover(row.x + row.width * 0.5F, row.y + row.height * 0.5F);
    expect(icon.One().bounds.width > initial.width);
    window.Pump(std::chrono::milliseconds(48));
    expect(std::abs(icon.One().bounds.width - initial.width * 1.14F) < 0.01F);
    expect(hosts.One().bounds == row);
    window.Pump(std::chrono::milliseconds(360));
    hover(row.x + row.width * 0.5F + 4.0F, row.y + row.height * 0.5F);
    expect(icon.One().bounds == initial);
    const auto upright = gear.One().bounds;
    hover(row.x + row.width * 0.5F, upright.y + upright.height * 0.5F);
    expect(gear.One().bounds.width > upright.width);
    window.Pump(std::chrono::milliseconds(450));
    expect(gear.One().bounds == upright);
}};

// HUI 把冻结的旧画面绘制在真实页面上方，顶层只裁剪切换的区域
float OutgoingOpacity(const hui::RenderNode& root, hui::Rect bounds) {
    if (root.children.size() != 2) {
        return 0.0F;
    }
    const auto& old = *root.children.back();
    for (const auto& clip : old.child_clips) {
        const auto* rect = std::get_if<hui::PushClipCommand>(&clip);
        if (rect && rect->rect == bounds) {
            expect(root.children.front()->opacity == 1.0F);
            expect(old.children_transform.IsIdentity());
            return old.opacity;
        }
    }
    return 0.0F;
}

UTest fluent_scene{"Only the old page fades while its replacement keeps repainting", [] {
    hui::State<int> revision;
    ControlWindow window;
    window.Start([&]() -> hui::View {
        revision = hui::UseState(0);
        const ui::PageMotion motion{hui::UseSceneTransition(), hui::UseState(ui::PageRegion{}).Get()};
        return hui::Row {
            hui::Row{}.With(hui::Frame{.width = 184.0F}),
            hui::Column{}.With(hui::Grow(1.0F), motion.region,
                hui::Background(revision.Get() == 1 ? hui::Color::White() : hui::Color::Black()))
                .OnClick([motion, revision] {
                    motion.Run([revision] { revision = 1; });
                }),
        }.With(hui::CrossAlign(hui::CrossAxisAlignment::Stretch));
    }, {.viewport = {960.0F, 500.0F}});
    window.Advance();
    window.Click({400.0F, 120.0F});
    window.Advance();
    expect(revision.Get() == 1);
    const hui::Rect body{184.0F, 0.0F, 776.0F, 500.0F};
    const float start = OutgoingOpacity(window.Advance(), body);
    expect(start > 0.0F);
    revision = 2;
    window.Advance();
    const float middle = OutgoingOpacity(window.Advance(), body);
    expect(middle > 0.0F && middle < start);
    for (int i = 0; i < 12; ++i) {
        window.Advance();
    }
    expect(OutgoingOpacity(window.Advance(), body) == 0.0F);
}};
