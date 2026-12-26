export module paniterm.ui.segmented_bar;

import std;
import huxerui;
import app.resources;
import paniterm.ui.theme;

using namespace huxerui;

namespace paniterm::ui {

// 在每个控件所在的主题内统一胶囊动效，图标、键盘导航与可访问性仍由 SDK 处理
export View SegmentedBar(
    std::vector<SegmentedButtonItem> items,
    std::size_t selected_index,
    std::function<void(std::size_t)> on_changed) {
    return WithSegmentedButtonMotion(
        SegmentedButton(std::move(items), selected_index).OnChanged(std::move(on_changed)));
}

// 纯文字选项也走同一套组件，在进入组合前持有标签内容
export View SegmentedBar(
    std::initializer_list<StringVariant> labels,
    std::size_t selected_index,
    std::function<void(std::size_t)> on_changed) {
    std::vector<SegmentedButtonItem> items;
    items.reserve(labels.size());
    for (const auto& label : labels) {
        items.emplace_back(label);
    }
    return SegmentedBar(std::move(items), selected_index, std::move(on_changed));
}

// 主页的计数并入选项标签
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
        return SegmentedBar({app::strings::home_scope_hosts, recent}, selected_index, std::move(on_changed));
    }

    const auto system = counted(UseString(app::strings::home_scope_system_ssh), system_count);
    return SegmentedBar(
        std::vector<SegmentedButtonItem>{
            SegmentedButtonItem(app::images::icon_hosts, app::strings::home_scope_hosts),
            SegmentedButtonItem(app::images::icon_clock, recent),
            SegmentedButtonItem(app::images::icon_shield, system),
        },
        selected_index,
        std::move(on_changed));
}

} // namespace paniterm::ui
