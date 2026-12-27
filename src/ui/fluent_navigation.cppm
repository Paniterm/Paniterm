export module paniterm.ui.fluent_navigation;

import std;
import huxerui;
import app.resources;
import paniterm.ui.fluent_theme;
import paniterm.ui.palette;
import paniterm.ui.icons;
import paniterm.ui.fluent_motion;

using namespace huxerui;

namespace paniterm::ui {

export enum class HomePage { Hosts, Recent, SystemSsh, Keys, Settings };

// 导航、筛选和视图偏好随窗口保留，切入会话时不销毁草稿
export struct HomeNavigation {
    HomePage page = HomePage::Hosts;
    TextEditingValue search;
    bool cards = false;
    bool known_hosts = false;
    bool collapsed = false;
    float width = 184.0F;
    std::unordered_set<std::string> collapsed_groups;
};

// 导航与顶部快捷入口共用路由，已哈希记录直接定位到已知主机
export void OpenHomePage(State<HomeNavigation> navigation, HomePage page, bool known_hosts = false) {
    navigation.Update([page, known_hosts](HomeNavigation& next) {
        next.page = page;
        next.known_hosts = known_hosts;
    });
}

// 计数取自完整数据源，不随关键字过滤缩小
[[huxerui::composable]]
export View NavigationRail(State<HomeNavigation> navigation, std::array<std::size_t, 3> counts, bool compact,
    std::function<void(HomePage)> on_navigate) {
    const auto& colors = UseTheme().colors;
    const auto& fonts = UseEnvironment<PanitermFonts>();
    const auto& pal = UseEnvironment<PanitermPalette>();
    const HomeNavigation& nav = navigation;
    const bool narrow = compact || nav.collapsed;
    const std::array labels{
        app::strings::home_scope_hosts, app::strings::home_scope_recent, app::strings::home_scope_system_ssh,
        app::strings::action_keys, app::strings::action_settings,
    };
    const std::array icons{
        app::images::icon_hosts, app::images::icon_clock, app::images::icon_shield,
        app::images::icon_key, app::images::icon_settings,
    };
    const auto resize = UseSharedTransition();
    const auto hovered = UseState(std::optional<ImageResource>{});
    std::vector<View> items;
    auto item = [&](ImageResource icon, StringResource title, bool active, View badge, std::function<void()> click) {
        const auto effect = icon == app::images::icon_settings ? IconMotion::Gear : IconMotion::Pop;
        return Row {
            GlyphIcon(icon, 16.0F, active ? colors.primary : colors.on_surface)
                .With(HoverMotion{effect, hovered.Get() == icon}),
            narrow ? View{} : View(Text(title)
                .Style({fonts.Ui(13.0F).WithWeight(active ? FontWeight::Medium : FontWeight::Regular), colors.on_surface})
                .LineLimit(1).With(Grow(1.0F))),
            std::move(badge),
        }.With(
            Frame{.height = 36.0F},
            Padding(EdgeInsets::Symmetric(narrow ? 0.0F : 10.0F, 0.0F)),
            Spacing(narrow ? 0.0F : 11.0F),
            MainAlign(narrow ? MainAxisAlignment::Center : MainAxisAlignment::Start),
            CrossAlign(CrossAxisAlignment::Center),
            CornerRadius(5.0F),
            Background(active ? pal.hover_strong : Color::Transparent()),
            FluentFeedback(pal.surface_hover, pal.press),
            Tooltip(title))
        .LayoutValue<IndicatorTarget>(active)
        .On<ViewEvents::Hover>([hovered, icon, compact](const HoverEvent& event) {
            if (compact && icon == app::images::icon_sidebar_toggle) {
                return;
            }
            if (event.type == HoverEventType::Enter) {
                hovered = icon;
            } else if (event.type == HoverEventType::Leave && hovered.Get() == icon) {
                hovered = std::nullopt;
            }
        })
        .OnClick(std::move(click));
    };
    items.push_back(item(app::images::icon_sidebar_toggle, app::strings::nav_menu, false, {}, [navigation, compact, resize] {
        if (!compact) resize.Run(TweenSpec{0.25, CubicBezierCurve{0.33F, 0.0F, 0.1F, 1.0F}}, [navigation] {
            navigation.Update([](HomeNavigation& n) { n.collapsed = !n.collapsed; });
        });
    }).With(Tooltip(narrow ? app::strings::nav_expand : app::strings::nav_collapse), Enabled(!compact)));
    for (std::size_t i = 0; i < labels.size(); ++i) {
        const auto page = static_cast<HomePage>(i);
        View badge;
        if (i < counts.size() && !narrow) {
            badge = Text(std::to_string(counts[i]))
                .Style({fonts.Ui(11.0F), pal.text_muted})
                .With(Padding(EdgeInsets::Symmetric(6.0F, 1.0F)), CornerRadius(9.0F), Background(pal.surface_hover));
        }
        items.push_back(item(icons[i], labels[i], nav.page == page, std::move(badge),
            [on_navigate, page] { on_navigate(page); }).Key("nav-" + std::to_string(i)));
    }
    View handle;
    if (!narrow) {
        handle = Column {}.With(
            Frame{.width = 8.0F},
            Background(Color::Transparent()),
            PointerCursor(PointerCursorKind::ResizeHorizontal),
            FluentFeedback(pal.surface_hover, pal.accent_soft),
            DragGesture{.axis = Axis::Horizontal, .minimum_distance = 1.0F},
            MultiTapGesture{})
            .On<DragEvents::Changed>([navigation](const DragEvent& e) {
                navigation.Update([x = e.window_position.x](HomeNavigation& n) {
                    n.width = std::clamp(x + 4.0F, 150.0F, 280.0F);
                });
            })
            .On<MultiTapEvents::Recognized>([navigation](const MultiTapEvent&) {
                navigation.Update([](HomeNavigation& n) { n.width = 184.0F; });
            });
    }
    View rail = Row {
        Column(std::move(items)).With(
            Grow(1.0F), Padding(EdgeInsets{.top = 8.0F, .right = narrow ? 6.0F : 0.0F, .bottom = 8.0F, .left = 6.0F}),
            Spacing(4.0F), CrossAlign(CrossAxisAlignment::Stretch)),
        std::move(handle),
    }.With(Frame{.width = narrow ? 48.0F : nav.width}, CrossAlign(CrossAxisAlignment::Stretch), Background(pal.chrome_bg),
        SelectionIndicator{IndicatorKind::Navigation, static_cast<std::uint64_t>(nav.page), colors.primary, true},
        SharedBounds("rail-width"));
    return Row {std::move(rail)}.With(resize.Scope(), CrossAlign(CrossAxisAlignment::Stretch));
}

} // namespace paniterm::ui
