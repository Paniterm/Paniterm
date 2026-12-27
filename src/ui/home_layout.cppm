export module paniterm.ui.home_layout;

import std;
import huxerui;

using namespace huxerui;

namespace paniterm::ui {

export struct CardGridMetrics {
    std::size_t columns;
    float width;
};

// 每个分组在布局阶段拿到的是扣除导航、表单和滚动内边距后的真实可用宽度
export CardGridMetrics MeasureCardGrid(float available) {
    const auto columns = std::max(std::size_t{1}, static_cast<std::size_t>((available + 10.0F) / 314.0F));
    return {columns, (available + 10.0F) / static_cast<float>(columns) - 10.0F};
}

// 分组共享外层滚动条，因此网格按每行最高项求固有高度
export class HostCardGrid final : public Layout<HostCardGrid> {
public:
    using Layout::Layout;

    static LayoutResult Measure(LayoutContext& context, ViewNode& node, Constraints limits) {
        const float width = limits.HasBoundedWidth() ? limits.max_width : limits.ConstrainWidth(304.0F);
        const auto grid = MeasureCardGrid(width);
        LayoutResult result;
        float top = 0.0F;
        float height = 0.0F;
        for (std::size_t i = 0; i < node.ChildCount(); ++i) {
            const auto column = i % grid.columns;
            if (i && !column) {
                top += height + 10.0F;
                height = 0.0F;
            }
            auto& child = node.ChildAt(i);
            const Size size = context.Measure(child, Constraints{.min_width = grid.width, .max_width = grid.width});
            result.Place(child, {static_cast<float>(column) * (grid.width + 10.0F), top});
            height = std::max(height, size.height);
        }
        result.SetSize(limits.Constrain({width, top + height}));
        return result;
    }
};

// 表头与内容行使用同一列宽算法，最后一列独占操作区，避免长主机名挤动相邻列
export class HostTableLine final : public Layout<HostTableLine> {
public:
    using Layout::Layout;

    static LayoutResult Measure(LayoutContext& context, ViewNode& node, Constraints limits) {
        constexpr std::array saved{25, 17, 20, 10, 10, 7};
        constexpr std::array system{27, 26, 13, 14, 10};
        const bool trusted_column = node.ChildCount() == 6;
        const float width = limits.HasBoundedWidth() ? limits.max_width : limits.ConstrainWidth(680.0F);
        const float unit = std::max(0.0F, width - 118.0F) / (trusted_column ? 90.0F : 89.0F);
        float x = 0.0F;
        LayoutResult result;
        for (std::size_t i = 0; i < node.ChildCount(); ++i) {
            const bool actions = i + 1 == node.ChildCount();
            const float column = actions ? 118.0F : unit * static_cast<float>(trusted_column ? system[i] : saved[i]);
            const float content = std::max(0.0F, column - (actions ? 0.0F : 5.0F));
            auto& child = node.ChildAt(i);
            const auto size = context.Measure(child, Constraints{content, content, 0.0F, limits.max_height});
            result.Place(child, {x, (limits.min_height - size.height) * 0.5F});
            x += column;
        }
        result.SetSize(limits.Constrain({width, limits.min_height}));
        return result;
    }
};

} // namespace paniterm::ui
