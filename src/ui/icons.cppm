export module paniterm.ui.icons;

import std;
import huxerui;

using namespace huxerui;

namespace paniterm::ui {

// 装饰图标沿用 SDK 的矢量资源、缩放和着色，交互语义由外层控件提供
export View GlyphIcon(ImageResource icon, float size, Color color) {
    return Image(icon)
        .Fit(ImageFit::Contain)
        .Tint(color)
        .With(
            Frame{.width = size, .height = size},
            Semantics{.hidden = true});
}

// 连接和隧道状态圆点由相邻文字提供语义
export View StatusDot(Color color, float diameter = 7.0F) {
    return Row {}.With(
        Frame{.width = diameter, .height = diameter},
        CornerRadius(diameter * 0.5F),
        Background(color),
        Semantics{.hidden = true});
}

} // namespace paniterm::ui
