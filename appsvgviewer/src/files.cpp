/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "files.h"
#include <exiconv.h>
#include <explat.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <iterator>
#include <unordered_set>
#include <utility>

namespace fs = std::filesystem;

namespace {

#ifdef WIN32
std::string volume(const fs::path& path) {
    const auto root = path.root_path();
    const auto relative = path.relative_path();
    // A UNC path starts with a server and a share, not a drive letter.
    if (root.native().compare(0, 2, L"\\\\") == 0 && !relative.empty())
        return (root / *relative.begin()).u8string();
    return root.u8string();
}

bool listVolumes(const std::string& cwd, std::vector<FileRow>& rows, std::string& error) {
    const DWORD drives = GetLogicalDrives();
    for (unsigned i = 0; i < 26; ++i) {
        if (!(drives & (1UL << i))) continue;
        std::string drive = "A:\\";
        drive[0] += i;
        rows.push_back({drive, drive, 1, true, false});
    }
    const auto root = volume(fs::u8path(cwd));
    if (root.compare(0, 2, "\\\\") == 0) rows.push_back({root, root, 1, true, false});
    if (rows.empty()) error = "Cannot list drives.";
    return !rows.empty();
}
#endif

bool equalName(const std::string& a, const std::string& b) {
#ifdef WIN32
    if (a == b) return true;
    return CompareStringOrdinal(fs::u8path(a).c_str(), -1, fs::u8path(b).c_str(), -1, TRUE) == CSTR_EQUAL;
#else
    return a == b;
#endif
}

} // namespace

bool svgName(std::string_view path, bool allowCompressed) noexcept {
    const auto ext = ExPath::extension(path);
    if (ext.size() != 3 && !(allowCompressed && ext.size() == 4)) return false;
    return std::equal(ext.begin(), ext.end(), "svgz", [](unsigned char c, char expected) {
        return std::tolower(c) == expected;
    });
}

bool listSvgFolder(const std::string& folder, std::vector<FileRow>& rows, std::string& error) {
    error.clear();
    rows.clear();
    std::error_code ec;
    for (fs::directory_iterator it(fs::u8path(folder), ec), end; !ec && it != end; it.increment(ec)) {
        const auto name = it->path().filename().u8string();
        if (!exValidUtf8(name) || name.find_first_of("\r\n") != name.npos) continue;
        std::error_code statusError;
        const bool dir = it->is_directory(statusError);
        if (!dir && (!svgName(name) || !it->is_regular_file(statusError))) continue;
        rows.push_back({it->path().u8string(), name, 0, dir, false});
    }
    if (ec) {
        error = "Cannot read folder " + folder;
        rows.clear();
        return false;
    }
    std::sort(rows.begin(), rows.end(), [](const FileRow& a, const FileRow& b) {
        if (a.folder != b.folder) return a.folder;
        if ((a.name.front() == '.') != (b.name.front() == '.')) return b.name.front() == '.';
        return a.name < b.name;
    });
    return true;
}

bool FileTree::init(const std::string& root, std::string& error) {
    std::error_code ec;
    const auto launch = fs::current_path(ec);
    if (ec) {
        error = "Cannot determine the working directory.";
        return false;
    }
    cwd = launch.u8string();
#ifdef WIN32
    if (root == "/") {
        visible = {{"", "This PC", 0, true, false}};
        return toggle(0, error);
    }
#endif
    auto path = (launch / fs::u8path(root)).lexically_normal();
    if (!path.has_filename()) path = path.parent_path();
    const auto name = path.has_filename() ? path.filename() : path;
    visible = {{path.u8string(), name.u8string(), 0, true, false}};
    return toggle(0, error);
}

bool FileTree::toggle(int index, std::string& error) {
    error.clear();
    if (index < 0 || static_cast<size_t>(index) >= visible.size() || !visible[index].folder) return false;
    auto& row = visible[index];
    const auto first = visible.begin() + index + 1;
    if (row.expanded) {
        const auto end = std::find_if(first, visible.end(), [&](const FileRow& next) {
            return next.depth <= row.depth;
        });
        row.expanded = false;
        visible.erase(first, end);
        return true;
    }

    // Preserve the user's link paths, but never expand a link back to an ancestor.
    std::error_code ec;
    const auto path = fs::u8path(row.path);
    if (!path.empty() && fs::is_symlink(path, ec)) {
        auto parent = path;
        for (int i = 0; i < row.depth; ++i) {
            parent = parent.parent_path();
            if (fs::equivalent(path, parent, ec)) {
                error = "Folder link points to an ancestor: " + row.path;
                return false;
            }
        }
    }
    std::vector<FileRow> children;
#ifdef WIN32
    if (row.path.empty()) {
        if (!listVolumes(cwd, children, error)) return false;
    } else
#endif
    if (!listSvgFolder(row.path, children, error)) return false;
    for (auto& child : children) child.depth = row.depth + 1;
    row.expanded = true;
    visible.insert(first, std::make_move_iterator(children.begin()), std::make_move_iterator(children.end()));
    return true;
}

int FileTree::reveal(const std::string& path, std::string& error) {
    error.clear();
    if (path.empty() || visible.empty()) return -1;
    const auto target = (fs::u8path(cwd) / fs::u8path(path)).lexically_normal();
    std::error_code ec;
    if (!fs::exists(target, ec)) return -1;
    int index = 0;
    auto root = fs::u8path(visible.front().path);
#ifdef WIN32
    if (root.empty()) {
        if (!visible.front().expanded && !toggle(0, error)) return -1;
        const auto drive = volume(target);
        const auto it = std::find_if(visible.begin() + 1, visible.end(), [&](const FileRow& row) {
            return row.depth == 1 && equalName(row.path, drive);
        });
        if (it == visible.end()) return -1;
        index = static_cast<int>(it - visible.begin());
        root = fs::u8path(drive);
    }
#endif
    const auto relative = target.lexically_relative(root);
    if (relative.empty() || *relative.begin() == "..") return -1;
    for (const auto& part : relative) {
        if (part.empty() || part == ".") continue;
        if (!visible[index].expanded && !toggle(index, error)) return -1;
        const int depth = visible[index].depth + 1;
        const auto name = part.u8string();
        do {
            ++index;
            if (static_cast<size_t>(index) == visible.size() || visible[index].depth < depth) return -1;
        } while (visible[index].depth != depth || !equalName(visible[index].name, name));
    }
    if (visible[index].folder && !visible[index].expanded && !toggle(index, error)) return -1;
    return index;
}

bool FileTree::refresh(std::string& error) {
    error.clear();
    if (visible.empty() || !visible.front().expanded) return true;
    FileTree next;
    // The views borrow the old rows, which move to next at the final swap.
    std::unordered_set<std::string_view> expanded;
    for (const auto& row : visible) {
        if (row.expanded) expanded.insert(row.path);
    }
    // Only reopen previously expanded folders. A failed scan keeps the old listing.
    next.cwd = cwd;
    next.visible.push_back(visible.front());
    next.visible.front().expanded = false;
    for (size_t i = 0; i < next.visible.size(); ++i) {
        const auto& row = next.visible[i];
        if (row.folder && expanded.count(row.path) && !next.toggle(static_cast<int>(i), error)) return false;
    }
    visible.swap(next.visible);
    return true;
}

void FileTree::collapse() {
    if (visible.empty()) return;
    if (!visible.front().expanded) {
        std::string ignored;
        toggle(0, ignored);
        return;
    }
    visible.erase(std::remove_if(visible.begin() + 1, visible.end(), [](const FileRow& row) {
        return row.depth > 1;
    }), visible.end());
    for (auto& row : visible) row.expanded = row.depth == 0;
}
