export module paniterm.ui.session_monitor;

import std;
import huxerui;
import app.resources;
import paniterm.ssh;
import paniterm.ssh.metrics;
import paniterm.ui.icons;
import paniterm.ui.kit;
import paniterm.ui.palette;

using namespace huxerui;
namespace pssh = paniterm::ssh;

namespace paniterm::ui {
namespace {

struct MonitorState {
    std::optional<pssh::RemoteSample> sample;
    pssh::RemoteRates rates;
    bool failed = false;
};

std::string Magnitude(double bytes) {
    constexpr std::array units{"B", "KiB", "MiB", "GiB", "TiB", "PiB"};
    std::size_t unit = 0;
    while (bytes >= 1024 && unit + 1 < units.size()) {
        bytes /= 1024;
        ++unit;
    }
    return std::format("{:.1f} {}", bytes, units[unit]);
}

} // namespace

// 只在当前会话的概览可见时挂载，切换连接或隐藏面板会取消等待中的请求。
[[huxerui::composable]]
export View SessionMonitor(std::shared_ptr<pssh::SshSessionController> controller) {
    const auto& colors = UseTheme().colors;
    const auto& fonts = UseEnvironment<PanitermFonts>();
    const auto& pal = UseEnvironment<PanitermPalette>();
    const auto tasks = UseTaskScope();
    const auto state = UseState(MonitorState{});
    const auto retry = UseState(0);
    Lifecycle([controller, tasks, state] {
        state = MonitorState{};
        auto poll = tasks.Launch([controller, state]() -> Task<void> {
            pssh::RemoteSample previous;
            while (controller->IsSessionAlive()) {
                auto reply = co_await controller->ExecCommandAsync(pssh::RemoteMetricsCommand(), 6000);
                if (!reply.Succeeded() || reply.Value().exit_code != 0) break;
                auto sample = pssh::ParseRemoteSample(reply.Value().stdout_text);
                if (!sample) break;
                state = MonitorState{sample, pssh::CalculateRemoteRates(previous, *sample)};
                previous = *sample;
                co_await Delay(std::chrono::seconds(3));
            }
            state = MonitorState{.failed = true};
        });
        return [poll]() mutable { poll.Cancel(); };
    }, controller, retry.Get());

    const MonitorState& current = state;
    std::vector<View> rows;
    rows.push_back(Row {
        GlyphIcon(app::images::icon_pulse, 16.0F, colors.primary),
        Text(app::strings::session_sys_panel)
            .Style({fonts.Ui(13.0F).WithWeight(FontWeight::SemiBold), colors.on_surface})
            .LineLimit(1).With(Grow(1.0F)),
        current.failed
            ? IconActionButton(app::images::icon_refresh, app::strings::session_sys_retry,
                  [retry] { retry = retry.Get() + 1; }, IconButtonSize::Compact)
            : StatusDot(current.sample ? pal.success : pal.warning),
    }.With(Spacing(7.0F), CrossAlign(CrossAxisAlignment::Center)));
    rows.push_back(Divider());
    if (!current.sample) {
        rows.push_back(Text(current.failed ? app::strings::session_sys_unavailable : app::strings::session_sys_loading)
            .Style({fonts.Ui(12.0F), pal.text_muted}));
    } else {
        auto metric = [&](StringResource label, std::optional<double> fraction, std::string detail, Color accent) {
            ProgressBarStyle style = ProgressBarStyle::Default();
            style.track_color = pal.border_subtle;
            style.indicator = accent;
            ThemeDefinition overrides;
            overrides.Set(style);
            rows.push_back(Column {
                Row {
                    Text(label).Style({fonts.Ui(12.0F), colors.on_surface}).With(Grow(1.0F)),
                    Text(fraction ? std::format("{:.1f}%", *fraction * 100) : "—")
                        .Style({fonts.Mono(12.0F), colors.on_surface}),
                }.With(CrossAlign(CrossAxisAlignment::Center)),
                Theme {std::move(overrides), ProgressBar(static_cast<float>(fraction.value_or(0)))},
                detail.empty() ? View{} : View(Text(detail).Style({fonts.Mono(11.0F), pal.text_muted}).LineLimit(1)),
            }.With(Spacing(5.0F), CrossAlign(CrossAxisAlignment::Stretch)));
        };
        auto capacity = [&](StringResource label, const std::optional<pssh::MetricCapacity>& value, Color accent) {
            if (!value) return;
            metric(label, value->used_kib / value->total_kib,
                Magnitude(value->used_kib * 1024) + " / " + Magnitude(value->total_kib * 1024), accent);
        };
        const auto& sample = *current.sample;
        if (sample.cpu) metric(app::strings::session_sys_cpu, current.rates.cpu_fraction, {}, colors.primary);
        capacity(app::strings::session_sys_mem, sample.memory, pal.success);
        capacity(app::strings::session_sys_disk, sample.disk, pal.warning);
        if (sample.net) {
            rows.push_back(Divider());
            rows.push_back(Text(app::strings::session_sys_net).Style({fonts.Ui(12.0F), colors.on_surface}));
            auto speed = [&](ImageResource icon, Color color, std::optional<double> bytes) {
                return Row {
                    GlyphIcon(icon, 14.0F, color),
                    Text(bytes ? Magnitude(*bytes) + "/s" : "—")
                        .Style({fonts.Mono(11.0F), colors.on_surface_variant}).LineLimit(1),
                }.With(Grow(1.0F), Spacing(4.0F), CrossAlign(CrossAxisAlignment::Center));
            };
            rows.push_back(Row {
                speed(app::images::icon_download, pal.success, current.rates.rx_per_second),
                speed(app::images::icon_upload, colors.primary, current.rates.tx_per_second),
            }.With(Spacing(4.0F)));
        }
    }
    return Column(std::move(rows))
        .Key("session_metrics")
        .With(Padding(12.0F), Spacing(10.0F), CrossAlign(CrossAxisAlignment::Stretch),
              CornerRadius(pal.fluent ? 6.0F : 9.0F), Background(colors.surface_container),
              Border{pal.border_subtle, 1.0F});
}

} // namespace paniterm::ui
