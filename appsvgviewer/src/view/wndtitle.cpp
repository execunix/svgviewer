/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "wndmain.h"
#include "res.h"
#include <appgl.h>
#include <cmath>
#include <cstdio>

namespace {

void line(cairo_t* cr, double x1, double y1, double x2, double y2) {
    cairo_move_to(cr, x1, y1);
    cairo_line_to(cr, x2, y2);
}

void logo(cairo_t* cr) {
    Ui::color(cr, Ui::Accent);
    cairo_set_line_width(cr, 2.4);
    cairo_move_to(cr, 24, 39);
    cairo_curve_to(cr, 24, 17, 49, 43, 49, 20);
    cairo_stroke(cr);
    Ui::box(cr, 20, 35, 8, 8, 2, Ui::Accent);
    Ui::box(cr, 45, 16, 8, 8, 2, Ui::Accent);
    Ui::box(cr, 33, 26, 7, 7, 3.5, Ui::Ink);
}

} // namespace

void WndMain::onDrawTitle(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage) {
    AppGl gl(canvas, damage);
    const int width = widget->area.w;
    Ui::box(gl, 0, 0, width, Ui::Header, 0, Ui::Panel);
    Ui::box(gl, 0, Ui::Header - 1, width, 1, 0, Ui::Edge);
    if (width >= 730) {
        logo(gl);
        Ui::label(gl, "SVG Viewer", 62, 30, 100, 17, Ui::Ink, true);
        Ui::box(gl, 162, 17, 1, 26, 0, 0x414852);
    }
    Ui::box(gl, width - 370, 13, 142, 34, 7, 0x191d23);
    Ui::box(gl, width - 73, 17, 1, 26, 0, 0x414852);
    char percent[40];
    const double scale = svg.scale() * 100.;
    std::snprintf(percent, sizeof(percent), scale < 10 ? "%.2g%%" : "%.0f%%", scale);
    Ui::label(gl, active < 0 ? "--" : percent, width - 336, 30, 74, 14, Ui::Ink, true, true);
}

void WndMain::onDrawButton(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage) {
    AppGl gl(canvas, damage);
    auto* const cr = gl.cr();
    const ExRect rc = widget->calcRect();
    const auto action = static_cast<Action>(widget->id);
    const bool pressed = widget->getFlags(Ex_ButPressed);
    const bool hover = widget->getFlags(Ex_PtrEntered);
    const bool selected = active >= 0 && ((action == Fit && svg.fitting()) ||
                          (action == Original && !svg.fitting() && svg.scale() == 1.));
    const unsigned ink = action == OpenFile ? Ui::Workspace : selected ? Ui::Accent : Ui::Ink;
    cairo_translate(cr, rc.x, rc.y);
    if (action == OpenFile) {
        Ui::box(cr, 0, 0, rc.w, rc.h, 7, pressed ? 0x56c4a4 : hover ? 0x93f2d6 : Ui::Accent);
    } else if (hover || pressed || selected) {
        Ui::box(cr, 0, 0, rc.w, rc.h, 7, pressed ? 0x485360 : hover ? 0x3b424c : 0x25443f);
    }
    if (widget->getFlags(Ex_Focused)) {
        Ui::box(cr, 7, rc.h - 2, rc.w - 14, 2, 1, ink);
    }
    Ui::color(cr, ink);
    cairo_set_line_width(cr, 1.7);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    switch (action) {
    case OpenFile:
        cairo_move_to(cr, 15, 24);
        cairo_line_to(cr, 15, 10);
        cairo_line_to(cr, 22, 10);
        cairo_line_to(cr, 25, 13);
        cairo_line_to(cr, 31, 13);
        cairo_line_to(cr, 31, 16);
        cairo_move_to(cr, 15, 24);
        cairo_line_to(cr, 18, 16);
        cairo_line_to(cr, 34, 16);
        cairo_line_to(cr, 31, 24);
        cairo_close_path(cr);
        cairo_stroke(cr);
        Ui::label(cr, "Open", 42, 17, 48, 15, ink, true);
        break;
    case Reload:
        cairo_arc(cr, 18, 17, 7.5, -.63, 4.27);
        cairo_move_to(cr, 24.5, 7);
        cairo_line_to(cr, 24.5, 13);
        cairo_line_to(cr, 18.5, 13);
        cairo_stroke(cr);
        break;
    case Larger:
    case Smaller:
        line(cr, 11, 17, 23, 17);
        if (action == Larger) line(cr, 17, 11, 17, 23);
        cairo_stroke(cr);
        break;
    case Original:
        Ui::label(cr, "1:1", 0, 17, rc.w, 14, ink, true, true);
        break;
    case Fit:
        for (int i = 0; i < 4; ++i) {
            const int x = (i & 1) ? 29 : 13, y = (i & 2) ? 24 : 10;
            cairo_move_to(cr, x + ((i & 1) ? -5 : 5), y);
            cairo_line_to(cr, x, y);
            cairo_line_to(cr, x, y + ((i & 2) ? -4 : 4));
        }
        cairo_stroke(cr);
        Ui::label(cr, "Fit", 38, 17, 30, 14, ink, true);
        break;
    case Sidebar:
        cairo_rectangle(cr, 9, 10, 18, 14);
        line(cr, 15, 10, 15, 24);
        cairo_stroke(cr);
        if (tree.isFlagVisible()) Ui::box(cr, 11, 12, 2, 10, 0, Ui::Accent);
        break;
    case Background:
        Ui::box(cr, 11, 8, 18, 18, 3, Ui::Ink);
        if (svg.paper() == WgtSvg::Paper::White) break;
        if (svg.paper() == WgtSvg::Paper::Dark) {
            Ui::box(cr, 13, 10, 14, 14, 2, 0x303640);
            break;
        }
        for (int i = 0; i < 9; i += 2)
            Ui::box(cr, 11 + 6 * (i % 3), 8 + 6 * (i / 3), 6, 6, 1, 0x8592a1);
        break;
    default: break;
    }
}

void WndMain::onDrawSplitter(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage) {
    AppGl gl(canvas, damage);
    const auto r = widget->calcRect();
    const int x = r.x + r.w / 2;
    Ui::box(gl, r.x, r.y, r.w, r.h, 0, resizeHover ? 0x28423f : 0x20242b);
    Ui::box(gl, x - 1, r.y, 2, r.h, 0, resizeHover ? Ui::Accent : Ui::Edge);
    Ui::box(gl, x - 2, r.y + r.h / 2 - 20, 4, 40, 2, resizeHover ? Ui::Ink : 0x758090);
}

void WndMain::onDrawStatus(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage) {
    AppGl gl(canvas, damage);
    const auto r = widget->calcRect();
    cairo_translate(gl, r.x, r.y);
    Ui::box(gl, 0, 0, r.w, r.h, 0, Ui::Panel);
    Ui::box(gl, 0, 0, r.w, 1, 0, Ui::Edge);
    if (!error.empty()) {
        Ui::label(gl, error, 20, 18, r.w - 40, 14, 0xffaaa2);
        return;
    }
    if (resizeHover) {
        Ui::label(gl, "Drag to resize Explorer     Double-click to reset", 20, 18, r.w - 40, 14, Ui::Accent);
        return;
    }
    if (!svg.document().valid()) {
        Ui::label(gl, "No file open", 20, 18, 200, 14, Ui::Muted);
        return;
    }
    Ui::box(gl, 19, 8, 38, 20, 4, 0x26453f);
    Ui::label(gl, "SVG", 19, 18, 38, 11, Ui::Accent, true, true);
    const char* const hints[] = {"Open an SVG    Ctrl+O", "Reload file    R", "Zoom out    -",
                                 "Zoom in    +", "Actual size    1", "Fit to window    F",
                                 "Cycle page background    B", "Toggle Explorer    Ctrl+B"};
    const char* hint = "Scroll to zoom     \xc2\xb7     Drag to pan";
    for (const auto& button : buttons) {
        if (button.getFlags(Ex_PtrEntered)) hint = hints[button.id];
    }
    const int fileWidth = std::min(370, r.w - 478);
    Ui::label(gl, filename, 68, 18, fileWidth, 14, Ui::Ink, true);
    Ui::box(gl, fileWidth + 84, 11, 1, 14, 0, 0x474d57);
    Ui::label(gl, dimensions, fileWidth + 100, 18, 144, 13, Ui::Muted);
    Ui::label(gl, hint, r.w - 232, 18, 220, 13, Ui::Muted, false, true);
}
