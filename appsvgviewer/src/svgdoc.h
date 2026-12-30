/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef __svgdoc_h__
#define __svgdoc_h__

#include <cairo.h>
#include <memory>
#include <string>

struct _RsvgHandle;

class SvgDoc {
public:
    // A failed open or reload leaves the previous document intact.
    bool load(const std::string& path, std::string& error);
    // Return the source of the open page even after the file changes on disk.
    bool svgData(std::string& data, std::string& error) const;
    bool valid() const noexcept { return handle != nullptr; }
    const std::string& path() const noexcept { return filename; }
    double width() const noexcept { return pageWidth; }
    double height() const noexcept { return pageHeight; }

    // Render at natural size under the caller's translation, zoom and clip.
    bool render(cairo_t* cr, std::string& error) const;

private:
    struct Unref {
        void operator()(_RsvgHandle* svg) const noexcept;
    };
    std::unique_ptr<_RsvgHandle, Unref> handle;
    std::string filename;
    std::string source;
    double pageWidth = 0;
    double pageHeight = 0;
};

#endif//__svgdoc_h__
