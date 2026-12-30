/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef __wgtsvg_h__
#define __wgtsvg_h__

#include <extk2.h>
#include <memory>
#include "svgdoc.h"

class WgtSvg final : public ExWidget {
public:
    enum class Paper { White, Grid, Dark };

    // One viewport buffer is shared by all pages. Each tab owns its vector and transform.
    struct Page {
        SvgDoc doc;
        bool autoFit = true;
        double zoomLevel = 1.;
        double offsetX = 0., offsetY = 0.;
    };

    bool init(ExWidget* parent);
    void show(Page* selected);
    void arrange(const ExRect& bounds);
    void fit();
    void actualSize();
    void zoom(double factor, double x, double y);
    void pan(double dx, double dy);
    void switchPaper();
    bool prepare(std::string& error);
    const SvgDoc& document() const noexcept { return page->doc; }
    double scale() const noexcept { return page->zoomLevel; }
    bool fitting() const noexcept { return page->autoFit; }
    Paper paper() const noexcept { return background; }

private:
    Page empty;
    Page* page = &empty;
    std::unique_ptr<exgl_surface_t, decltype(&exgl_surface_destroy)> image{nullptr, exgl_surface_destroy};
    Paper background = Paper::White;
    bool dirty = true;
    ExPoint last{0};

    double fitScale() const noexcept;
    void changed();
    uint32 onInput(ExWidget* widget, ExCbInfo* info);
    void onDraw(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage);
};

#endif//__wgtsvg_h__
