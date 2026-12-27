export module paniterm.ui.fluent_motion;

import std;
import huxerui;

using namespace huxerui;

namespace paniterm::ui {

// 标记由布局节点保存，父容器统一读取滚动和裁剪之后的窗口坐标
export struct IndicatorTarget {
    using Value = bool;
};

export enum class IndicatorKind { Navigation, Tabs, Panes };

// 方向相反时交换领先边，长距离移动时限制中点伸展量
export Rect IndicatorMidpoint(Rect start, Rect end, IndicatorKind kind) {
    if (kind == IndicatorKind::Navigation) {
        const float distance = std::abs(end.y - start.y);
        const float height = std::min(36.0F, std::round(16.0F + 0.46F * distance));
        const float y = end.y > start.y ? start.y + 0.24F * distance
            : end.y - 0.35F * (height - 16.0F) + 0.22F * distance;
        return {end.x, std::round(y), 3.0F, height};
    }
    const bool right = end.x + end.width * 0.5F >= start.x + start.width * 0.5F;
    const float left_edge = std::lerp(start.x, end.x, right ? 0.28F : 0.72F);
    const float right_edge = std::lerp(start.x + start.width, end.x + end.width, right ? 0.72F : 0.28F);
    const float width = std::clamp(std::round(right_edge - left_edge), std::min(start.width, end.width),
        std::round(1.42F * std::max(start.width, end.width)));
    return {std::round((left_edge + right_edge - width) * 0.5F), end.y, width, end.height};
}

// 在父层保留唯一指示条，快速改选从当帧位置接续，单纯滚动和缩放直接跟随
export struct SelectionIndicator {
    IndicatorKind kind;
    std::uint64_t selected;
    Color color;
    bool enabled;
    bool operator==(const SelectionIndicator&) const = default;

    class Extension;
};

class SelectionIndicator::Extension final : public NodeExtension {
public:
    Extension(ViewNode&, const SelectionIndicator& spec) : spec_(spec) {}

    void Update(ViewNode&, const SelectionIndicator& spec) {
        animate_ = spec_.enabled && spec.enabled && spec.selected != spec_.selected;
        spec_ = spec;
        InvalidatePaint();
    }

    FrameResult OnFrame(ViewNode&, const FrameInfo& frame) override {
        const bool running = progress_.IsRunning();
        const auto result = progress_.Advance(frame);
        if (running) InvalidatePaint();
        return {.needs_frame = animate_ || result.needs_frame, .wake_after = result.wake_after};
    }

    PaintInvalidation PrepareGeometry(ViewNode& node, TextMeasurer&) override {
        const auto* target = spec_.enabled ? FindTarget(node) : nullptr;
        if (!target) {
            animate_ = false;
            if (!visible_) return PaintInvalidation::None;
            visible_ = false;
            return PaintInvalidation::Foreground;
        }
        const Rect bounds = target->PresentationBounds();
        const auto local = node.WindowToLocal({bounds.x, bounds.y});
        if (!local) return PaintInvalidation::None;
        Rect next;
        if (spec_.kind == IndicatorKind::Navigation) {
            next = {local->x, local->y + (bounds.height - 16.0F) * 0.5F, 3.0F, 16.0F};
        } else {
            const bool pane = spec_.kind == IndicatorKind::Panes;
            const bool home = !pane && !spec_.selected;
            const float width = pane ? 44.0F : home ? 28.0F : std::round(std::clamp(bounds.width * 0.4F, 44.0F, 68.0F));
            next = {std::round(local->x + (bounds.width - width) * 0.5F),
                local->y + bounds.height - 3.5F, width, pane ? 2.0F : 2.5F};
            if (!pane && !home && node.ChildCount() > 2) {
                const auto viewport = node.ChildAt(2).PresentationBounds();
                const float center = bounds.x + bounds.width * 0.5F;
                if (center < viewport.x || center > viewport.x + viewport.width) {
                    visible_ = false;
                    animate_ = false;
                    return PaintInvalidation::Foreground;
                }
            }
        }
        if (visible_ && next == goal_) {
            animate_ = false;
            return PaintInvalidation::None;
        }
        if (visible_ && animate_) {
            origin_ = Current();
            middle_ = IndicatorMidpoint(origin_, next, spec_.kind);
            progress_.Set(0.0F);
            progress_.AnimateTo(1.0F, TweenSpec{spec_.kind == IndicatorKind::Navigation ? 0.24 : 0.23,
                CubicBezierCurve{0.33F, 0.0F, 0.1F, 1.0F}});
        } else {
            progress_.Set(1.0F);
        }
        visible_ = true;
        goal_ = next;
        animate_ = false;
        return PaintInvalidation::Foreground;
    }

    void PaintAboveContent(const ViewNode&, PaintContext& paint) const override {
        if (visible_) paint.DrawRect(Current(), spec_.color, CornerRadii{2.0F});
    }

private:
    // 搜索仅限导航或标签条子树，不保存可能被卸载的节点地址
    static const ViewNode* FindTarget(const ViewNode& node) {
        if (node.LayoutValueOr<IndicatorTarget>(false)) return &node;
        for (std::size_t i = 0; i < node.ChildCount(); ++i) {
            if (const auto* child = FindTarget(node.ChildAt(i))) return child;
        }
        return nullptr;
    }

    Rect Current() const {
        const float t = progress_.Value();
        if (t >= 1.0F) return goal_;
        const bool first = t < 0.42F;
        const Rect a = first ? origin_ : middle_;
        const Rect b = first ? middle_ : goal_;
        const float f = first ? t / 0.42F : (t - 0.42F) / 0.58F;
        return {std::lerp(a.x, b.x, f), std::lerp(a.y, b.y, f),
            std::lerp(a.width, b.width, f), std::lerp(a.height, b.height, f)};
    }

    SelectionIndicator spec_;
    MotionController progress_{1.0F};
    Rect origin_{};
    Rect middle_{};
    Rect goal_{};
    bool visible_ = false;
    bool animate_ = false;
};

// 记录正文在窗口内的实际范围，布局和滚动都可能改变它
export struct PageRegion {
    std::shared_ptr<Rect> bounds = std::make_shared<Rect>();
    bool operator==(const PageRegion&) const = default;

    class Extension final : public NodeExtension {
    public:
        // 保留测量结果，事件回调不需要读取已卸载的视图节点
        Extension(ViewNode&, const PageRegion& region) : bounds_(region.bounds) {}

        // 视图被复用时切换到新页面的几何记录
        void Update(ViewNode&, const PageRegion& region) {
            bounds_ = region.bounds;
        }

        // 仅在布局完成后记录坐标，不使组合或绘制失效
        PaintInvalidation PrepareGeometry(ViewNode& node, TextMeasurer&) override {
            *bounds_ = node.PresentationBounds();
            return PaintInvalidation::None;
        }

    private:
        std::shared_ptr<Rect> bounds_;
    };
};

// 保持新页面完全不透明，只淡出上一帧的正文，避免两层同时半透明时露出窗口底色
struct PageFade {
    Rect region;
    bool operator==(const PageFade&) const = default;

    // 裁剪旧画面，让导航指示条、分段控件和当前终端独立刷新
    TransitionFrame Evaluate(const TransitionContext& context) const {
        TransitionFrame frame;
        frame.order = TransitionOrder::OutgoingAbove;
        frame.outgoing.clip = ClipShape::Rectangle(region.Intersection(context.bounds));
        frame.outgoing.opacity = 1.0F - std::clamp(context.progress, 0.0F, 1.0F);
        return frame;
    }
};

export struct PageMotion {
    SceneTransitionHandle scene;
    PageRegion region;

    // HUI 冻结已提交的画面，切页后数据加载或重绘不会提前结束过渡
    void Run(std::function<void()> select) const {
        if (region.bounds->IsEmpty()) {
            select();
            return;
        }
        scene.Run(Transition{PageFade{*region.bounds},
            TweenSpec{0.195, CubicBezierCurve{0.33F, 1.0F, 0.68F, 1.0F}}}, std::move(select));
    }
};

export enum class IconMotion { Pop, Gear, Refresh, Up, Down, Swing };

// 仅在悬停进入的边沿触发一次。动效在节点本地推进，避免每帧重组整个工具栏
export struct HoverMotion {
    IconMotion kind;
    std::optional<bool> row_hovered;
    bool operator==(const HoverMotion&) const = default;

    class Extension final : public NodeExtension {
    public:
        // 工具按钮读取自己的交互状态，导航图标由整行驱动
        Extension(ViewNode&, const HoverMotion& motion) : kind_(motion.kind), row_hovered_(motion.row_hovered) {}

        // 导航行只在进出时更新悬停状态
        void Update(ViewNode&, const HoverMotion& motion) {
            kind_ = motion.kind;
            row_hovered_ = motion.row_hovered;
            if (row_hovered_.has_value()) {
                SetHovered(*row_hovered_);
            }
        }

        // 独立按钮通过原生交互状态触发
        void OnInteraction(ViewNode&, const InteractionState& state, const std::optional<InteractionEvent>&) override {
            if (!row_hovered_.has_value()) {
                SetHovered(state.enabled && state.hovered);
            }
        }

        // 仅响应进入边沿，持续悬停不重复播放
        void SetHovered(bool inside) {
            if (inside && !hovered_) {
                const double duration = kind_ == IconMotion::Refresh ? 0.62 : kind_ == IconMotion::Swing ? 0.46
                    : kind_ == IconMotion::Pop ? 0.32 : 0.42;
                const bool spin = kind_ == IconMotion::Gear || kind_ == IconMotion::Refresh;
                progress_.Set(0.0F);
                if (spin) {
                    progress_.AnimateTo(1.0F, TweenSpec{duration, CubicBezierCurve{0.33F, 0.0F, 0.1F, 1.0F}});
                } else {
                    // 两段各自缓出，让峰值固定在总时长的四分之一处
                    const CubicBezierCurve ease_out{0.1F, 0.9F, 0.2F, 1.0F};
                    progress_.AnimateTo(1.0F, KeyframeSpec{duration, {
                        {0.0F, 0.0F, ease_out},
                        {0.25F, 0.25F, ease_out},
                        {1.0F, 1.0F},
                    }});
                }
                InvalidatePaint();
            }
            hovered_ = inside;
        }

        FrameResult OnFrame(ViewNode& node, const FrameInfo& frame) override {
            if (!progress_.IsRunning()) return {};
            const auto result = progress_.Advance(frame);
            const float t = progress_.Value();
            if (frame.reduced_motion || t >= 1.0F) return {};
            const float pulse = t <= 0.25F ? t * 4.0F : (1.0F - t) / 0.75F;
            const float angle = kind_ == IconMotion::Gear ? -60.0F * (1.0F - t)
                : kind_ == IconMotion::Refresh ? -360.0F * (1.0F - t)
                : kind_ == IconMotion::Swing ? -11.0F * pulse : 0.0F;
            const float scale = kind_ == IconMotion::Pop ? 1.0F + 0.14F * pulse : 1.0F;
            const float lift = kind_ == IconMotion::Up ? -2.0F * pulse : kind_ == IconMotion::Down ? 2.0F * pulse : 0.0F;
            const float radians = angle * std::numbers::pi_v<float> / 180.0F;
            const float c = scale * std::cos(radians);
            const float s = scale * std::sin(radians);
            const float x = node.Bounds().width * 0.5F;
            const float y = node.Bounds().height * 0.5F;
            return {.needs_frame = result.needs_frame,
                .presentation_transform = {c, s, -s, c, x - c * x + s * y, y - s * x - c * y + lift}};
        }

    private:
        IconMotion kind_;
        std::optional<bool> row_hovered_;
        MotionController progress_{1.0F};
        bool hovered_ = false;
    };
};

} // namespace paniterm::ui
