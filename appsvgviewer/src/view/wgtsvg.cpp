/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "wgtsvg.h"
#include "res.h"
#include <appgl.h>
#include <algorithm>
#include <cmath>

namespace {

void paintPaper(cairo_t* cr, WgtSvg::Paper paper, double x, double y, double w, double h) {
    // Paint only the visible part, even at high zoom.
    for (int i = 9; i > 0; --i) {
        Ui::color(cr, 0, .035);
        cairo_rectangle(cr, x - i, y - i + 3, w + i * 2, h + i * 2);
        cairo_fill(cr);
    }
    cairo_rectangle(cr, x, y, w, h);
    cairo_clip(cr);
    Ui::color(cr, paper == WgtSvg::Paper::Dark ? 0x303640 : 0xffffff);
    cairo_paint(cr);
    if (paper != WgtSvg::Paper::Grid) return;
    double left, top, right, bottom;
    cairo_clip_extents(cr, &left, &top, &right, &bottom);
    Ui::color(cr, 0xdde2e8);
    for (int row = int(top) / 12; row * 12 < bottom; ++row) {
        for (int col = int(left) / 12; col * 12 < right; ++col) {
            if ((row + col) % 2) cairo_rectangle(cr, col * 12, row * 12, 12, 12);
        }
    }
    cairo_fill(cr);
}

} // namespace

bool WgtSvg::init(ExWidget* parent) {
    if (ExWidget::init(parent, "WgtSvg", nullptr)) return false;
    setFlags(Ex_Selectable);
    setOpaque(true);
    drawFunc = ExDrawFunc(this, &WgtSvg::onDraw);
    addListener(this, &WgtSvg::onInput, Ex_CbActivate);
    return true;
}

void WgtSvg::show(Page* selected) {
    page = selected ? selected : &empty;
    if (page->autoFit) fit();
    else changed();
}

void WgtSvg::arrange(const ExRect& bounds) {
    setArea(bounds);
    if (page->autoFit) fit();
    else changed();
}

double WgtSvg::fitScale() const noexcept {
    if (!page->doc.valid()) return 1.;
    const int margin = std::min({36, area.w / 12, area.h / 12});
    return std::min((area.w - 2. * margin) / page->doc.width(), (area.h - 2. * margin) / page->doc.height());
}

void WgtSvg::changed() {
    // Keep a strip of the page in reach when dragging or shrinking the window.
    const auto limit = [](double delta, double view, double page) {
        const double bound = (view + page) / 2 - std::min({32., view / 2, page / 2});
        return std::clamp(delta, -bound, bound);
    };
    page->offsetX = limit(page->offsetX, area.w, page->doc.width() * page->zoomLevel);
    page->offsetY = limit(page->offsetY, area.h, page->doc.height() * page->zoomLevel);
    dirty = true;
    damage();
}

void WgtSvg::fit() {
    page->autoFit = true;
    page->zoomLevel = fitScale();
    page->offsetX = page->offsetY = 0.;
    changed();
}

void WgtSvg::actualSize() {
    page->autoFit = false;
    page->zoomLevel = 1.;
    page->offsetX = page->offsetY = 0.;
    changed();
}

void WgtSvg::zoom(double factor, double x, double y) {
    if (!page->doc.valid() || factor <= 0) return;
    const double fit = fitScale();
    const double next = std::clamp(page->zoomLevel * factor, std::min(.01, fit), std::max(64., fit));
    if (next == page->zoomLevel) return;
    // Keep the document point under the pointer fixed in window coordinates.
    const double ratio = next / page->zoomLevel;
    page->offsetX += (x - area.x - area.w / 2. - page->offsetX) * (1. - ratio);
    page->offsetY += (y - area.y - area.h / 2. - page->offsetY) * (1. - ratio);
    page->zoomLevel = next;
    page->autoFit = false;
    changed();
}

void WgtSvg::pan(double dx, double dy) {
    if (!page->doc.valid() || (!dx && !dy)) return;
    page->autoFit = false;
    page->offsetX += dx;
    page->offsetY += dy;
    changed();
}

void WgtSvg::switchPaper() {
    switch (background) {
    case Paper::White: background = Paper::Grid; break;
    case Paper::Grid: background = Paper::Dark; break;
    case Paper::Dark: background = Paper::White; break;
    }
    changed();
}

uint32 WgtSvg::onInput(ExWidget*, ExCbInfo* info) {
    if (!info->exmsg) return Ex_Continue;
    auto* const window = getWindow();
    const auto pt = info->exmsg->pt;
    if (info->type == Ex_CbButPress) {
        window->giveFocus(this);
        last = pt;
        window->setCapture(this);
    } else if (info->type == Ex_CbPtrMove && window->getCapture() == this) {
        const bool wasFit = fitting();
        pan(pt.x - last.x, pt.y - last.y);
        last = pt;
        if (wasFit && !fitting()) window->damage();
    } else if (info->type == Ex_CbButRelease) {
        window->setCapture(nullptr);
    }
    return Ex_Continue;
}

bool WgtSvg::prepare(std::string& error) {
    if (!dirty) return true;
    if (!image || cairo_image_surface_get_width(image.get()) != area.w ||
        cairo_image_surface_get_height(image.get()) != area.h) {
        image.reset(cairo_image_surface_create(CAIRO_FORMAT_ARGB32, area.w, area.h));
    }
    const std::unique_ptr<cairo_t, decltype(&cairo_destroy)> context(cairo_create(image.get()), cairo_destroy);
    cairo_t* const cr = context.get();
    Ui::color(cr, Ui::Workspace);
    cairo_paint(cr);
    if (page->doc.valid()) {
        const double w = page->doc.width() * page->zoomLevel, h = page->doc.height() * page->zoomLevel;
        const double x = std::round((area.w - w) / 2 + page->offsetX);
        const double y = std::round((area.h - h) / 2 + page->offsetY);
        paintPaper(cr, background, x, y, w, h);
        cairo_translate(cr, x, y);
        cairo_scale(cr, page->zoomLevel, page->zoomLevel);
        if (!page->doc.render(cr, error)) return false;
    } else {
        Ui::label(cr, "Open an SVG", 0, (area.h - Ui::rowHeight()) / 2, area.w, Ui::Ink, true, true);
        Ui::label(cr, "Select a file in Explorer or press Ctrl+O", 0, (area.h + Ui::rowHeight()) / 2,
                  area.w, Ui::Muted, false, true);
    }
    if (cairo_status(cr) != CAIRO_STATUS_SUCCESS) {
        error = cairo_status_to_string(cairo_status(cr));
        return false;
    }
    dirty = false;
    return true;
}

void WgtSvg::onDraw(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage) {
    if (!image) return;
    const auto bounds = widget->calcRect();
    AppGl gl(canvas, damage);
    cairo_set_source_surface(gl, image.get(), bounds.x, bounds.y);
    cairo_paint(gl);
}
