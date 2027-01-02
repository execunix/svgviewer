/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef __svgpath_h__
#define __svgpath_h__

#include <string_view>
#include <vector>

namespace Drawing {

struct Point {
    double x = 0, y = 0;
};

struct PathCommand {
    char type;
    Point end, control1, control2;
};

// Convert SVG path data to absolute M, L, C and Z commands. Keep path intact on failure.
bool parsePath(std::string_view data, std::vector<PathCommand>& path);

} // namespace Drawing

#endif//__svgpath_h__
