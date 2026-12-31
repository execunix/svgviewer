/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "svgdoc.h"
#include <chrono>
#include <filesystem>
#include <fstream>

bool SvgDoc::saveAs(const std::string& path, std::string& error) {
    namespace fs = std::filesystem;
    if (!valid()) {
        error = "No SVG loaded.";
        return false;
    }
    auto target = fs::u8path(path);
    auto ext = target.extension().u8string();
    for (auto& ch : ext) if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
    if (ext != ".svg") {
        error = "Use an .svg filename for the edited document.";
        return false;
    }

    // Stage beside the destination so replacement cannot leave a truncated SVG.
    // Creating a private directory also prevents collisions with existing files.
    std::error_code ec;
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto staging = target.parent_path() / (".svgviewer-" + std::to_string(stamp));
    if (!fs::create_directory(staging, ec)) {
        error = "Cannot write to the destination folder.";
        return false;
    }
    const auto file = staging / "document.svg";
    std::ofstream out(file, std::ios::binary);
    out.write(source.data(), static_cast<std::streamsize>(source.size()));
    out.close();
    if (out) {
        const auto status = fs::symlink_status(target, ec);
        if (fs::is_regular_file(status)) {
#ifndef WIN32
            fs::permissions(file, status.permissions(), ec);
#endif
        } else if (fs::is_symlink(status)) {
            ec = std::make_error_code(std::errc::operation_not_permitted);
        } else if (status.type() == fs::file_type::not_found) {
            ec.clear();
        } else if (!ec) {
            ec = std::make_error_code(std::errc::invalid_argument);
        }
        if (!ec) fs::rename(file, target, ec);
    }
    std::error_code ignored;
    if (!out || ec) fs::remove(file, ignored);
    fs::remove(staging, ignored);
    if (!out || ec) {
        error = "Cannot save SVG. Check the filename and folder permissions.";
        return false;
    }
    filename = path;
    error.clear();
    return true;
}
