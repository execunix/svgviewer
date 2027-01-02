/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef __files_h__
#define __files_h__

#include <string>
#include <string_view>
#include <vector>

struct FileRow {
    std::string path;
    std::string name;
    int depth;
    bool folder;
    bool expanded;
};

bool svgName(std::string_view path, bool allowCompressed = true) noexcept;
bool listSvgFolder(const std::string& folder, std::vector<FileRow>& rows, std::string& error);

class FileTree {
public:
    const std::vector<FileRow>& rows() const noexcept { return visible; }
    bool init(const std::string& root, std::string& error);
    bool toggle(int index, std::string& error);
    // Expand directories along the path. Return -1 for missing or outside paths.
    int reveal(const std::string& path, std::string& error);
    bool refresh(std::string& error);
    void collapse();

private:
    std::string cwd;
    std::vector<FileRow> visible;
};

#endif//__files_h__
