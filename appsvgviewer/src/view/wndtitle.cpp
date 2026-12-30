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
    const int height = Ui::px(Ui::Header);
    Ui::box(gl, 0, 0, width, height, 0, Ui::Panel);
    Ui::box(gl, 0, height - 1, width, 1, 0, Ui::Edge);
    if (width >= Ui::px(976)) {
        cairo_save(gl);
        cairo_scale(gl, Ui::scale(), Ui::scale());
        logo(gl);
        Ui::label(gl, "SVG Viewer", 62, 30, 100, Ui::Ink, true);
        Ui::box(gl, 162, 17, 1, 26, 0, 0x414852);
        cairo_restore(gl);
    }
    const auto group = [&](Action first, Action last) {
        const auto& a = buttons[first].area;
        Ui::box(gl, a.x, a.y, buttons[last].area.right() - a.x, a.h, Ui::px(7), 0x191d23);
    };
    group(FontSmaller, FontLarger);
    group(Smaller, Larger);
    if (width >= Ui::px(800))
        Ui::box(gl, width - Ui::px(73), Ui::px(17), 1, Ui::px(26), 0, 0x414852);
    char percent[40];
    const double scale = svg.scale() * 100.;
    std::snprintf(percent, sizeof(percent), scale < 10 ? "%.2g%%" : "%.0f%%", scale);
    const int x = buttons[Smaller].area.right();
    Ui::label(gl, active < 0 ? "--" : percent, x, height / 2, buttons[Larger].area.x - x,
              Ui::Ink, true, true);
}

void WndMain::onDrawButton(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage) {
    AppGl gl(canvas, damage);
    auto* const cr = gl.cr();
    const auto bounds = widget->calcRect();
    const bool compact = area.w < Ui::px(800);
    const int width = static_cast<int>(std::lround(bounds.w / Ui::scale()));
    const auto action = static_cast<Action>(widget->id);
    const bool pressed = widget->getFlags(Ex_ButPressed);
    const bool hover = widget->getFlags(Ex_PtrEntered);
    const bool selected = active >= 0 && ((action == Fit && svg.fitting()) ||
                          (action == Original && !svg.fitting() && svg.scale() == 1.));
    const bool limit = (action == Copy && active < 0) || (action == FontSmaller && Ui::level() == 0) ||
                       (action == FontLarger && Ui::level() == Ui::LastLevel);
    const unsigned ink = limit ? 0x687382 : action == OpenFile ? Ui::Workspace : selected ? Ui::Accent : Ui::Ink;
    cairo_translate(cr, bounds.x, bounds.y);
    cairo_scale(cr, Ui::scale(), Ui::scale());
    if (action == OpenFile) {
        Ui::box(cr, 0, 0, width, 34, 7, pressed ? 0x56c4a4 : hover ? 0x93f2d6 : Ui::Accent);
    } else if (hover || pressed || selected) {
        Ui::box(cr, 0, 0, width, 34, 7, pressed ? 0x485360 : hover ? 0x3b424c : 0x25443f);
    }
    if (widget->getFlags(Ex_Focused)) {
        Ui::box(cr, 7, 32, width - 14, 2, 1, ink);
    }
    Ui::color(cr, ink);
    cairo_set_line_width(cr, 1.7);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    switch (action) {
    case OpenFile:
        if (compact) cairo_translate(cr, -3, 0);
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
        if (!compact) Ui::label(cr, "Open", 42, 17, 48, ink, true);
        break;
    case Copy:
        if (compact) cairo_translate(cr, -1, 0);
        if (copied) {
            Ui::color(cr, Ui::Accent);
            cairo_move_to(cr, 14, 17);
            cairo_line_to(cr, 20, 23);
            cairo_line_to(cr, 30, 11);
            cairo_stroke(cr);
        } else {
            cairo_move_to(cr, 16, 21);
            cairo_line_to(cr, 13, 21);
            cairo_line_to(cr, 13, 9);
            cairo_line_to(cr, 25, 9);
            cairo_line_to(cr, 25, 12);
            cairo_rectangle(cr, 18, 14, 12, 12);
            cairo_stroke(cr);
        }
        if (!compact) Ui::label(cr, copied ? "Copied" : "Copy", 37, 17, 47, copied ? Ui::Accent : ink, true);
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
        Ui::label(cr, "1:1", 0, 17, width, ink, true, true);
        break;
    case Fit:
        if (compact) cairo_translate(cr, -1, 0);
        for (int i = 0; i < 4; ++i) {
            const int x = (i & 1) ? 29 : 13, y = (i & 2) ? 24 : 10;
            cairo_move_to(cr, x + ((i & 1) ? -5 : 5), y);
            cairo_line_to(cr, x, y);
            cairo_line_to(cr, x, y + ((i & 2) ? -4 : 4));
        }
        cairo_stroke(cr);
        if (!compact) Ui::label(cr, "Fit", 38, 17, 30, ink, true);
        break;
    case Sidebar:
        cairo_rectangle(cr, 9, 10, 18, 14);
        line(cr, 15, 10, 15, 24);
        cairo_stroke(cr);
        if (tree.isFlagVisible()) Ui::box(cr, 11, 12, 2, 10, 0, Ui::Accent);
        break;
    case FontSmaller:
    case FontReset:
    case FontLarger: {
        const auto label = action == FontReset ? std::to_string(Ui::font()) :
                           action == FontSmaller ? "A\xe2\x88\x92" : "A+";
        Ui::label(cr, label, 0, 17, width, action == FontReset ? Ui::Accent : ink, true, true);
        break;
    }
    case Background:
        if (compact) cairo_translate(cr, -2, 0);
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
    Ui::box(gl, x - Ui::px(2), r.y + r.h / 2 - Ui::px(20), Ui::px(4), Ui::px(40), 2,
            resizeHover ? Ui::Ink : 0x758090);
}

void WndMain::onDrawStatus(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage) {
    AppGl gl(canvas, damage);
    const auto r = widget->calcRect();
    cairo_translate(gl, r.x, r.y);
    Ui::box(gl, 0, 0, r.w, r.h, 0, Ui::Panel);
    Ui::box(gl, 0, 0, r.w, 1, 0, Ui::Edge);
    cairo_scale(gl, Ui::scale(), Ui::scale());
    const int width = static_cast<int>(r.w / Ui::scale());
    const char* const hints[Count] = {
        "Open an SVG    Ctrl+O", "Copy vector    Ctrl+C", "Reload file    R", "Zoom out    -", "Zoom in    +",
        "Actual size    1", "Fit to window    F", "Cycle page background    B", "Toggle Explorer    Ctrl+B",
        "Smaller UI text    Ctrl+-", "Reset UI text    Ctrl+0", "Larger UI text    Ctrl++"
    };
    const char* hint = nullptr;
    for (const auto& button : buttons) {
        if (button.getFlags(Ex_PtrEntered)) hint = hints[button.id];
    }
    if (copied) {
        Ui::label(gl, "Copied SVG     " + filename, 20, 18, width - 40, Ui::Accent, true);
        return;
    }
    if (!error.empty()) {
        Ui::label(gl, error, 20, 18, width - 40, 0xffaaa2);
        return;
    }
    if (resizeHover) {
        Ui::label(gl, "Drag to resize Explorer     Double-click to reset", 20, 18, width - 40, Ui::Accent);
        return;
    }
    if (!svg.document().valid()) {
        Ui::label(gl, "No file open", 20, 18, 200, Ui::Muted);
    } else {
        Ui::box(gl, 19, 8, 38, 20, 4, 0x26453f);
        Ui::label(gl, "SVG", 19, 18, 38, Ui::Accent, true, true);
        const int fileWidth = std::min(370, width - (width < 620 ? 324 : 478));
        Ui::label(gl, filename, 68, 18, fileWidth, Ui::Ink, true);
        if (width >= 620 || !hint) {
            Ui::box(gl, fileWidth + 84, 11, 1, 14, 0, 0x474d57);
            Ui::label(gl, dimensions, fileWidth + 100, 18, 144, Ui::Muted);
        }
        if (!hint && width >= 620) hint = "Scroll to zoom     \xc2\xb7     Drag to pan";
    }
    if (hint) Ui::label(gl, hint, width - 232, 18, 220, Ui::Muted, false, true);
}
