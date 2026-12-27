export module paniterm.ui.windows;

import std;
import huxerui;
import paniterm.settings;
import paniterm.ui.theme;

using namespace huxerui;
namespace ps = paniterm::session;

namespace paniterm::ui {

// 在窗口主题内读取背景色，确保工具窗口能跟随主窗口切换
[[huxerui::composable]]
View ToolWindowRoot(std::function<View(WindowHandle)> content_factory) {
    const ThemeSpec& theme = UseTheme();
    return Column {
        content_factory(UseWindow()),
    }.With(
        Grow(1.0F),
        CrossAlign(CrossAxisAlignment::Stretch),
        Background(theme.colors.background));
}

export struct ToolWindowRegistry {
    struct Entry {
        WindowHandle handle;
    };

    std::unordered_map<std::string, Entry> windows;

    void PruneClosed() {
        std::erase_if(windows, [](const auto& kv) { return !kv.second.handle.IsOpen(); });
    }

    void Close(const std::string& key) {
        if (const auto it = windows.find(key); it != windows.end()) {
            if (it->second.handle.IsOpen()) {
                it->second.handle.Close();
            }
            windows.erase(it);
        }
    }

    void CloseAll() {
        auto current = std::move(windows);
        windows.clear();
        for (auto& [_, entry] : current) {
            if (entry.handle.IsOpen()) {
                entry.handle.Close();
            }
        }
    }

    void OpenOrFocus(
        const ApplicationHandle& application,
        const std::string& key,
        State<ps::AppSettings> settings_state,
        WindowOptions options,
        std::function<View(WindowHandle)> content_factory) {
        PruneClosed();
        if (const auto it = windows.find(key); it != windows.end() && it->second.handle.IsOpen()) {
            it->second.handle.Show();
            it->second.handle.Activate();
            return;
        }

        WindowHandle handle = application.OpenWindow(
            [settings_state, content_factory = std::move(content_factory)]() -> View {
                return PanitermWindowTheme(settings_state, ToolWindowRoot(content_factory));
            },
            std::move(options));

        windows.insert_or_assign(key, Entry{.handle = handle});
    }
};

} // namespace paniterm::ui
