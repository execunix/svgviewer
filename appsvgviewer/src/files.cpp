/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "files.h"
#include <exiconv.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <iterator>
#include <unordered_set>
#include <utility>

namespace fs = std::filesystem;

bool svgName(const std::string& path) {
    auto ext = fs::path(path).extension().string();
    for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return ext == ".svg" || ext == ".svgz";
}

bool listSvgFolder(const std::string& folder, std::vector<FileRow>& rows, std::string& error) {
    error.clear();
    rows.clear();
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        const auto name = it->path().filename().string();
        if (!exValidUtf8(name) || name.find_first_of("\r\n") != name.npos) continue;
        std::error_code statusError;
        const bool dir = it->is_directory(statusError);
        if (!dir && (!svgName(name) || !it->is_regular_file(statusError))) continue;
        rows.push_back({it->path().string(), name, 0, dir, false});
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
    auto path = (launch / root).lexically_normal();
    if (!path.has_filename()) path = path.parent_path();
    const auto name = path.has_filename() ? path.filename() : path;
    cwd = launch.string();
    visible = {{path.string(), name.string(), 0, true, false}};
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
    if (fs::is_symlink(row.path, ec)) {
        fs::path parent(row.path);
        for (int i = 0; i < row.depth; ++i) {
            parent = parent.parent_path();
            if (fs::equivalent(row.path, parent, ec)) {
                error = "Folder link points to an ancestor: " + row.path;
                return false;
            }
        }
    }
    std::vector<FileRow> children;
    if (!listSvgFolder(row.path, children, error)) return false;
    for (auto& child : children) child.depth = row.depth + 1;
    row.expanded = true;
    visible.insert(first, std::make_move_iterator(children.begin()), std::make_move_iterator(children.end()));
    return true;
}

int FileTree::reveal(const std::string& path, std::string& error) {
    error.clear();
    if (path.empty() || visible.empty()) return -1;
    const auto target = (fs::path(cwd) / path).lexically_normal();
    const auto relative = target.lexically_relative(visible.front().path);
    if (relative.empty() || *relative.begin() == "..") return -1;
    std::error_code ec;
    if (!fs::exists(target, ec)) return -1;
    int index = 0;
    for (const auto& part : relative) {
        if (part.empty() || part == ".") continue;
        if (!visible[index].expanded && !toggle(index, error)) return -1;
        const int depth = visible[index].depth + 1;
        const auto name = part.string();
        do {
            ++index;
            if (static_cast<size_t>(index) == visible.size() || visible[index].depth < depth) return -1;
        } while (visible[index].depth != depth || visible[index].name != name);
    }
    if (visible[index].folder && !visible[index].expanded && !toggle(index, error)) return -1;
    return index;
}

bool FileTree::refresh(std::string& error) {
    error.clear();
    if (visible.empty() || !visible.front().expanded) return true;
    std::unordered_set<std::string> expanded;
    for (const auto& row : visible) {
        if (row.expanded) expanded.insert(row.path);
    }
    // Only reopen previously expanded folders. A failed scan keeps the old listing.
    FileTree next;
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
