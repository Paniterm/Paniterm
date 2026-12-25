export module paniterm.ui.segmented_bar;

import std;
import huxerui;
import paniterm.ui.icons;
import paniterm.ui.palette;

using namespace huxerui;

namespace paniterm::ui {

export enum class CapsuleBarTone {
    Accent,
    Surface,
};

export struct CapsuleSegmentItem {
    StringVariant label;
    std::optional<IconGlyph> icon{};
    std::optional<std::size_t> badge_count{};
};

export struct CapsuleBarStyle {
    CapsuleBarTone tone = CapsuleBarTone::Accent;
    bool expand = true;
    float item_height = 28.0F;
    float font_size = 12.5F;
    float track_padding = 3.0F;
    float item_gap = 3.0F;
    float horizontal_padding = 10.0F;
    float corner_radius = 6.0F;
};

namespace {

Color WithCapsuleAlpha(Color c, float alpha) noexcept {
    c.alpha = alpha;
    return c;
}

// 挂载在分段行节点上的保留态胶囊轨道扩展：基于 VSync FrameInfo 与二阶阻尼弹簧驱动胶囊位置和宽度连续插值
struct SlidingCapsuleTrack {
    class Extension;

    std::size_t selected_index = 0;
    std::size_t item_count = 0;
    Color pill_bg;
    Color pill_border;
    float corner_radius = 6.0F;

    bool operator==(const SlidingCapsuleTrack&) const = default;
};

class SlidingCapsuleTrack::Extension final : public NodeExtension {
public:
    Extension(ViewNode&, const SlidingCapsuleTrack& spec)
        : spec_(spec),
          last_selected_index_(spec.selected_index) {
    }

    void Update(ViewNode&, const SlidingCapsuleTrack& next) {
        if (spec_ != next) {
            spec_ = next;
            InvalidatePaint(PaintInvalidation::Content);
        }
    }

    FrameResult OnFrame(ViewNode& node, const FrameInfo& frame) override {
        const std::optional<Rect> target = ResolveSegmentRect(node, spec_.selected_index);
        if (!target.has_value()) {
            return {};
        }

        if (!initialized_ || frame.reduced_motion) {
            const bool changed = !initialized_ ||
                std::abs(pill_x_.Value() - target->x) > 0.05F ||
                std::abs(pill_w_.Value() - target->width) > 0.05F ||
                std::abs(pill_y_ - target->y) > 0.05F ||
                std::abs(pill_h_ - target->height) > 0.05F;
            pill_x_.Set(target->x);
            pill_w_.Set(target->width);
            pill_y_ = target->y;
            pill_h_ = target->height;
            initialized_ = true;
            last_selected_index_ = spec_.selected_index;
            if (changed) {
                InvalidatePaint(PaintInvalidation::Content);
            }
            return {};
        }

        // 近临界阻尼弹簧：在中途快速连点切换时继承当前瞬时速度，避免位置跳变或过冲抖动
        constexpr SpringSpec kCapsuleSpring{
            .stiffness = 460.0F,
            .damping_ratio = 0.88F,
        };
        const bool selection_changed = last_selected_index_ != spec_.selected_index;
        last_selected_index_ = spec_.selected_index;

        if (selection_changed || pill_x_.IsRunning() || pill_w_.IsRunning()) {
            if (std::abs(pill_x_.Target() - target->x) > 0.1F) {
                pill_x_.AnimateTo(target->x, kCapsuleSpring);
            }
            if (std::abs(pill_w_.Target() - target->width) > 0.1F) {
                pill_w_.AnimateTo(target->width, kCapsuleSpring);
            }
        } else {
            if (std::abs(pill_x_.Value() - target->x) > 0.1F ||
                std::abs(pill_w_.Value() - target->width) > 0.1F ||
                std::abs(pill_y_ - target->y) > 0.05F ||
                std::abs(pill_h_ - target->height) > 0.05F) {
                pill_x_.Set(target->x);
                pill_w_.Set(target->width);
                pill_y_ = target->y;
                pill_h_ = target->height;
                InvalidatePaint(PaintInvalidation::Content);
            }
            return {};
        }

        const MotionAdvanceResult rx = pill_x_.Advance(frame);
        const MotionAdvanceResult rw = pill_w_.Advance(frame);
        const bool cross_changed =
            std::abs(pill_y_ - target->y) > 0.05F ||
            std::abs(pill_h_ - target->height) > 0.05F;
        pill_y_ = target->y;
        pill_h_ = target->height;
        if (rx.changed || rw.changed || cross_changed) {
            InvalidatePaint(PaintInvalidation::Content);
        }
        return FrameResult{
            .needs_frame = rx.needs_frame || rw.needs_frame,
        };
    }

    PaintInvalidation PrepareGeometry(ViewNode& node, TextMeasurer&) override {
        const std::optional<Rect> target = ResolveSegmentRect(node, spec_.selected_index);
        if (!target.has_value()) {
            return PaintInvalidation::None;
        }
        if (!initialized_) {
            pill_x_.Set(target->x);
            pill_w_.Set(target->width);
            pill_y_ = target->y;
            pill_h_ = target->height;
            initialized_ = true;
            last_selected_index_ = spec_.selected_index;
            return PaintInvalidation::Content;
        }
        return PaintInvalidation::None;
    }

    void PaintBehindContent(const ViewNode&, PaintContext& ctx) const override {
        if (!initialized_ || pill_w_.Value() <= 1.0F || pill_h_ <= 1.0F) {
            return;
        }
        const Rect pill{
            pill_x_.Value(),
            pill_y_,
            std::max(1.0F, pill_w_.Value()),
            pill_h_,
        };
        const CornerRadii radii{spec_.corner_radius};
        ctx.DrawRect(pill, spec_.pill_bg, radii);
        if (spec_.pill_border.alpha > 0.0F) {
            ctx.DrawBorder(pill, spec_.pill_border, StrokeStyle{.width = 1.0F}, radii);
        }
    }

private:
    static std::optional<Rect> ResolveSegmentRect(const ViewNode& node, std::size_t index) {
        const std::size_t count = node.ChildCount();
        if (count == 0) {
            return std::nullopt;
        }
        const std::size_t clamped = std::min(index, count - 1U);
        const ViewNode& child = node.ChildAt(clamped);
        const Point offset = child.LayoutOffset();
        const Size size = child.LayoutSize();
        if (size.width <= 0.5F || size.height <= 0.5F) {
            return std::nullopt;
        }
        return Rect{offset.x, offset.y, size.width, size.height};
    }

    SlidingCapsuleTrack spec_;
    MotionController pill_x_{0.0F};
    MotionController pill_w_{0.0F};
    float pill_y_ = 0.0F;
    float pill_h_ = 0.0F;
    std::size_t last_selected_index_ = 0;
    bool initialized_ = false;
};

} // namespace

// 统一丝滑胶囊分段切换器：支持等宽与自适应宽度分段、前置图标与计数徽标，全程固定 Medium 字重防止 DirectWrite 中文回退字形跳变
[[huxerui::composable]]
export View CapsuleSegmentedBar(
    std::vector<CapsuleSegmentItem> items,
    std::size_t selected_index,
    std::function<void(std::size_t)> on_changed,
    CapsuleBarStyle style = {}) {
    const ThemeSpec& theme = UseTheme();
    const PanitermFonts& fonts = UseEnvironment<PanitermFonts>();
    const ColorScheme& colors = theme.colors;
    const PanitermPalette pal = BuildPanitermPalette(theme.brightness);
    const bool dark = theme.brightness == ThemeBrightness::Dark;
    const bool is_compact = UseViewportClass() == ViewportClass::Compact;
    const std::size_t count = items.size();
    const std::size_t clamped_idx = count == 0 ? 0U : std::min(selected_index, count - 1U);

    const bool accent_tone = style.tone == CapsuleBarTone::Accent;
    const Color pill_bg = accent_tone ? colors.primary_container : colors.surface_container_high;
    const Color pill_border = accent_tone
        ? WithCapsuleAlpha(colors.primary, dark ? 0.50F : 0.38F)
        : (dark ? WithCapsuleAlpha(colors.primary, 0.30F) : pal.border_default);

    std::vector<View> cells;
    cells.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const bool selected = i == clamped_idx;
        const Color text_fg = selected
            ? (accent_tone ? colors.on_primary_container : colors.on_surface)
            : colors.on_surface_variant;
        const Color icon_fg = selected
            ? (accent_tone ? colors.on_primary_container : colors.primary)
            : colors.on_surface_variant;
        const std::string label_str = UseString(items[i].label);

        std::vector<View> inner;
        if (items[i].icon.has_value()) {
            inner.push_back(GlyphIcon(*items[i].icon, 13.5F, icon_fg));
        }
        // 选中与未选中态统一保持 FontWeight::Medium，避免 Windows DirectWrite 在 msyh.ttc 与 msyhbd.ttc 之间切换字体面
        inner.push_back(
            Text(items[i].label)
                .Style({fonts.Ui(is_compact ? std::max(11.0F, style.font_size - 1.0F) : style.font_size)
                            .WithWeight(FontWeight::Medium),
                        text_fg})
                .LineLimit(1));

        if (items[i].badge_count.has_value() && *items[i].badge_count > 0) {
            const Color badge_fg = selected ? pal.accent_text : pal.text_muted;
            const Color badge_bg = selected
                ? (accent_tone ? WithCapsuleAlpha(colors.primary, dark ? 0.24F : 0.16F) : pal.accent_soft)
                : WithCapsuleAlpha(colors.on_surface, 0.06F);
            inner.push_back(
                Text(std::to_string(*items[i].badge_count))
                    .Style({fonts.Mono(10.5F).WithWeight(FontWeight::Medium), badge_fg})
                    .LineLimit(1)
                    .With(
                        Padding(EdgeInsets::Symmetric(5.0F, 1.0F)),
                        CornerRadius(4.0F),
                        Background(badge_bg)));
        }

        View cell = Row(std::move(inner))
            .With(
                Frame{.height = style.item_height},
                Padding(EdgeInsets::Symmetric(is_compact ? std::min(6.0F, style.horizontal_padding) : style.horizontal_padding, 0.0F)),
                Spacing(is_compact ? 4.0F : 6.0F),
                CrossAlign(CrossAxisAlignment::Center),
                CornerRadius(style.corner_radius),
                Background(Color::Transparent()),
                Indication{
                    .geometry = IndicationGeometry{.clip_corner_radii = CornerRadii{style.corner_radius}},
                    .hover = IndicationLayer{
                        .fill = selected ? Color::Transparent() : WithCapsuleAlpha(colors.on_surface, 0.06F),
                        .placement = IndicationPlacement::BehindContent,
                        .enter = TweenSpec{.duration = 0.12, .easing = Easing::EaseOut},
                        .exit = TweenSpec{.duration = 0.18, .easing = Easing::EaseOut},
                    },
                    .press = IndicationLayer{
                        .fill = WithCapsuleAlpha(colors.on_surface, 0.11F),
                        .placement = IndicationPlacement::BehindContent,
                        .enter = TweenSpec{.duration = 0.06, .easing = Easing::EaseOut},
                        .exit = TweenSpec{.duration = 0.14, .easing = Easing::EaseOut},
                    },
                },
                Focusable(true),
                Semantics{.role = SemanticRole::Tab, .label = label_str, .selected = selected})
            .OnClick([on_changed, i] {
                if (on_changed) {
                    on_changed(i);
                }
            });

        // HuxerUI 的 Row 在非 Start 主轴对齐且父级 max_width 有界时会撑满整条可用宽度，仅在等宽拉伸模式下启用居中对齐
        if (style.expand) {
            cell = std::move(cell).With(
                Grow(1.0F),
                MainAlign(MainAxisAlignment::Center));
        }
        cells.push_back(std::move(cell).Key(static_cast<int>(i)));
    }

    View track_row = Row(std::move(cells))
        .With(
            Spacing(style.item_gap),
            CrossAlign(CrossAxisAlignment::Center),
            SlidingCapsuleTrack{
                .selected_index = clamped_idx,
                .item_count = count,
                .pill_bg = pill_bg,
                .pill_border = pill_border,
                .corner_radius = style.corner_radius,
            });

    return Row {
        style.expand ? std::move(track_row).With(Grow(1.0F)) : std::move(track_row),
    }.With(
        Padding(EdgeInsets::All(style.track_padding)),
        CrossAlign(CrossAxisAlignment::Center),
        CornerRadius(style.corner_radius + style.track_padding - 1.0F),
        Background(pal.input_bg),
        Border{accent_tone ? pal.border_default : pal.border_subtle, 1.0F});
}

} // namespace paniterm::ui
