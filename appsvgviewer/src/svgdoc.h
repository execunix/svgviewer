/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef __svgdoc_h__
#define __svgdoc_h__

#include "drawing.h"
#include <exglapi.h>
#include <string>

class SvgDoc {
public:
    // A failed open or reload leaves the previous document intact.
    bool load(const std::string& path, std::string& error);
    bool saveAs(const std::string& path, std::string& error);
    bool setXml(std::string xml, std::string& error);
    const std::string& xml() const noexcept { return source; }
    const Drawing::Document& drawing() const noexcept { return page; }
    // Return the source of the open page even after the file changes on disk.
    bool svgData(std::string& data, std::string& error) const;
    bool valid() const noexcept { return !source.empty(); }
    bool partial() const noexcept { return page.partial; }
    const std::string& path() const noexcept { return filename; }
    double width() const noexcept { return page.width; }
    double height() const noexcept { return page.height; }

    // Render at natural size under the caller's translation, zoom and clip.
    bool render(exgl_t* cr, std::string& error) const;

private:
    friend class SvgEditor;
    Drawing::Document page;
    std::string filename, source;
};

#endif//__svgdoc_h__
