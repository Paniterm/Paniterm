export module paniterm.ui.sftp_tree;

import std;
import paniterm.ssh;

namespace paniterm::ui {
namespace pssh = paniterm::ssh;

export struct SftpRows {
    std::vector<pssh::SftpEntry> entries;
    // 用于范围选择和全选，不包含仅为展示搜索结果而保留的祖先。
    std::vector<std::string> selectable_paths;
    struct Node {
        std::size_t depth;
        bool expanded;
        bool loading;
        bool empty;
    };
    std::vector<Node> nodes;
};

export bool SftpNameMatchesFilter(std::string_view name, std::string_view query) {
    if (query.empty()) {
        return true;
    }
    const auto low = [](unsigned char c) noexcept {
        return (c >= 'A' && c <= 'Z') ? static_cast<unsigned char>(c + ('a' - 'A')) : c;
    };
    return std::search(name.begin(), name.end(), query.begin(), query.end(), [&](char a, char b) {
               return low(static_cast<unsigned char>(a)) == low(static_cast<unsigned char>(b));
           }) != name.end();
}

// 只保留已展开的目录。每个分支独立加载，收起或重新请求后丢弃旧结果。
export struct SftpTree {
    struct Branch {
        std::vector<pssh::SftpEntry> entries;
        std::uint64_t pending = 0;
    };
    std::unordered_map<std::string, Branch> branches;
    std::uint64_t sequence = 0;

    void Collapse(const std::string& path) {
        const std::string prefix = path + "/";
        std::erase_if(branches, [&](const auto& pair) {
            return pair.first == path || pair.first.starts_with(prefix);
        });
    }

    // 父目录重新列举后，清除已删除、改名或变成软链接的子树。
    void Prune(const std::vector<pssh::SftpEntry>& roots) {
        if (branches.empty()) return;
        std::unordered_set<std::string_view> reachable;
        auto visit = [&](auto& self, const auto& entries) -> void {
            for (const auto& entry : entries) {
                if (entry.kind != pssh::SftpEntryKind::Directory) continue;
                const auto it = branches.find(entry.full_path);
                if (it != branches.end() && reachable.insert(it->first).second) self(self, it->second.entries);
            }
        };
        visit(visit, roots);
        std::erase_if(branches, [&](const auto& pair) { return !reachable.contains(pair.first); });
    }

    // 生成虚拟列表的先序快照。搜索只遍历已加载的条目，并保留命中项的祖先。
    SftpRows Rows(const std::vector<pssh::SftpEntry>& roots, std::string_view filter = {}) const {
        SftpRows rows;
        auto append = [&](auto& self, const auto& entries, std::size_t depth) -> void {
            for (const auto& entry : entries) {
                const auto branch = entry.kind == pssh::SftpEntryKind::Directory
                    ? branches.find(entry.full_path) : branches.end();
                const bool matches = SftpNameMatchesFilter(entry.name, filter);
                if (!matches && branch == branches.end()) continue;
                rows.entries.push_back(entry);
                if (matches) rows.selectable_paths.push_back(entry.full_path);
                const bool open = branch != branches.end();
                rows.nodes.push_back({depth, open, open && branch->second.pending != 0,
                                      open && branch->second.entries.empty()});
                if (branch == branches.end()) continue;
                const auto size = rows.entries.size();
                self(self, branch->second.entries, depth + 1);
                if (!matches && size == rows.entries.size()) {
                    rows.entries.pop_back();
                    rows.nodes.pop_back();
                }
            }
        };
        append(append, roots, 0);
        return rows;
    }
};

// 批量递归下载或删除时，选中的父目录已包含其后代。
export void RemoveNestedTargets(std::vector<pssh::SftpEntry>& entries) {
    std::unordered_set<std::string> directories;
    for (const auto& entry : entries) {
        if (entry.kind == pssh::SftpEntryKind::Directory) directories.insert(entry.full_path);
    }
    if (directories.empty()) return;
    std::erase_if(entries, [&](const auto& entry) {
        const auto& path = entry.full_path;
        for (auto slash = path.find('/'); slash != std::string::npos; slash = path.find('/', slash + 1)) {
            if (directories.contains(path.substr(0, slash))) return true;
        }
        return false;
    });
}

// 来自不同分支的同名条目会落到同一个本地目录。只改本地名称，远端路径保持不变。
export void DistinguishDownloadNames(std::vector<pssh::SftpEntry>& entries) {
    std::unordered_set<std::string> names;
    for (auto& entry : entries) {
        if (names.insert(entry.name).second) continue;
        const auto dot = entry.name.rfind('.');
        const bool suffix = entry.kind == pssh::SftpEntryKind::File && dot != 0 && dot != std::string::npos;
        const auto stem = suffix ? entry.name.substr(0, dot) : entry.name;
        const auto extension = suffix ? entry.name.substr(dot) : std::string{};
        for (std::size_t i = 2; ; ++i) {
            auto name = stem + " (" + std::to_string(i) + ")" + extension;
            if (names.insert(name).second) {
                entry.name = std::move(name);
                break;
            }
        }
    }
}

} // namespace paniterm::ui
