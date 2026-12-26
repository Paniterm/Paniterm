export module paniterm.ui.segmented_bar;

import std;
import huxerui;
import app.resources;

using namespace huxerui;

namespace paniterm::ui {

// 主页的计数并入选项标签，选中动画、键盘导航和配色交给 SDK
[[huxerui::composable]]
export View HomeScopeBar(
    std::size_t selected_index,
    std::size_t recent_count,
    std::size_t system_count,
    bool compact,
    std::function<void(std::size_t)> on_changed) {
    const auto counted = [](std::string label, std::size_t count) {
        if (count > 0) {
            label += " (" + std::to_string(count) + ")";
        }
        return label;
    };
    const auto recent = counted(UseString(app::strings::home_scope_recent), recent_count);
    if (compact) {
        return SegmentedButton({app::strings::home_scope_hosts, recent}, selected_index)
            .OnChanged(std::move(on_changed));
    }

    const auto system = counted(UseString(app::strings::home_scope_system_ssh), system_count);
    return SegmentedButton(
        std::vector<SegmentedButtonItem>{
            SegmentedButtonItem(app::images::icon_hosts, app::strings::home_scope_hosts),
            SegmentedButtonItem(app::images::icon_clock, recent),
            SegmentedButtonItem(app::images::icon_shield, system),
        },
        selected_index)
        .OnChanged(std::move(on_changed));
}

} // namespace paniterm::ui
