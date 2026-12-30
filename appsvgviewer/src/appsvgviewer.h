/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef __appsvgviewer_h__
#define __appsvgviewer_h__

#include <string>
#include <vector>

struct Options {
    std::vector<std::string> files;
    std::string snapshot;
};

#endif//__appsvgviewer_h__
