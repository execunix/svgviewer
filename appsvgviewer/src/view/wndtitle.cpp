/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "wndmain.h"
#include "res.h"
#include <algorithm>
#include <cstdio>

namespace {

void line(exgl_t* cr, double x1, double y1, double x2, double y2) {
    exgl_move_to(cr, x1, y1);
    exgl_line_to(cr, x2, y2);
}

void logo(exgl_t* cr, int height) {
    exgl_save(cr);
    exgl_translate(cr, Ui::px(20), (height - Ui::font()) / 2);
    exgl_scale(cr, Ui::iconScale(), Ui::iconScale());
    Ui::color(cr, Ui::Accent);
    exgl_set_line_width(cr, 1.2);
    exgl_move_to(cr, 1.5, 8.5);
    exgl_curve_to(cr, 1.5, 1.5, 8.5, 8.5, 8.5, 1.5);
    exgl_stroke(cr);
    Ui::box(cr, 0, 7, 3, 3, .6, Ui::Accent);
    Ui::box(cr, 7, 0, 3, 3, .6, Ui::Accent);
    Ui::box(cr, 3.5, 3.5, 3, 3, 1.5, Ui::Ink);
    exgl_restore(cr);
}

} // namespace

void WndMain::onDrawTitle(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage) {
    Exgl gl(canvas, damage);
    const int width = widget->area.w;
    const auto& open = buttons[OpenFile].area;
    const int height = open.bottom() + Ui::BarPadding;
    Ui::box(gl, 0, 0, width, height, 0, Ui::Panel);
    Ui::box(gl, 0, height - 1, width, 1, 0, Ui::Edge);
    if (open.x >= Ui::px(180)) {
        logo(gl, height);
        Ui::label(gl, "SVG Viewer", Ui::px(30) + Ui::font(), height / 2, Ui::px(110), Ui::Ink, true);
        Ui::box(gl, Ui::px(162), open.y, 1, open.h, 0, 0x414852);
    }
    const auto group = [&](Action first, Action last) {
        const auto& a = buttons[first].area;
        Ui::box(gl, a.x, a.y, buttons[last].area.right() - a.x, a.h, Ui::px(7), 0x191d23);
    };
    group(FontSmaller, FontLarger);
    group(Smaller, Larger);
    if (width >= Ui::px(800))
        Ui::box(gl, width - Ui::px(73), open.y, 1, open.h, 0, 0x414852);
    char percent[40];
    const double scale = svg.scale() * 100.;
    std::snprintf(percent, sizeof(percent), scale < 10 ? "%.2g%%" : "%.0f%%", scale);
    const int x = buttons[Smaller].area.right();
    Ui::label(gl, active < 0 ? "--" : percent, x, height / 2, buttons[Larger].area.x - x,
              Ui::Ink, true, true);
}

void WndMain::onDrawButton(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage) {
    Exgl gl(canvas, damage);
    auto* const cr = gl.cr();
    const auto bounds = widget->calcRect();
    const int width = bounds.w, height = bounds.h;
    const auto action = static_cast<Action>(widget->id);
    const bool pressed = widget->getFlags(Ex_ButPressed);
    const bool hover = widget->getFlags(Ex_PtrEntered);
    const bool selected = active >= 0 && ((action == Fit && svg.fitting()) ||
                          (action == Original && !svg.fitting() && svg.scale() == 1.));
    const bool limit = (action == Copy && active < 0) || (action == FontSmaller && Ui::level() == 0) ||
                       (action == FontLarger && Ui::level() == Ui::LastLevel);
    const unsigned ink = limit ? 0x687382 : action == OpenFile ? Ui::Workspace :
                         selected || (action == Copy && copied) ? Ui::Accent : Ui::Ink;
    exgl_translate(cr, bounds.x, bounds.y);
    if (action == OpenFile)
        Ui::box(cr, 0, 0, width, height, Ui::px(7), pressed ? 0x56c4a4 : hover ? 0x93f2d6 : Ui::Accent);
    else if (hover || pressed || selected)
        Ui::box(cr, 0, 0, width, height, Ui::px(7), pressed ? 0x485360 : hover ? 0x3b424c : 0x25443f);
    if (widget->getFlags(Ex_Focused)) Ui::box(cr, Ui::px(7), height - 2, width - 2 * Ui::px(7), 2, 1, ink);

    if (action == Original || action == FontSmaller || action == FontReset || action == FontLarger) {
        const auto label = action == Original ? "1:1" : action == FontReset ? std::to_string(Ui::font()) :
                           action == FontSmaller ? "A\xe2\x80\x93" : "A+";
        Ui::label(cr, label, 0, height / 2, width, action == FontReset ? Ui::Accent : ink, true, true);
        return;
    }
    int iconX = (width - Ui::font()) / 2;
    if (area.w >= Ui::px(800) && (action == OpenFile || action == Copy || action == Fit)) {
        const char* label = action == OpenFile ? "Open" : action == Fit ? "Fit" : copied ? "Copied" : "Copy";
        iconX = Ui::px(12);
        const int x = iconX + Ui::font() + Ui::px(7);
        Ui::label(cr, label, x, height / 2, width - x - Ui::px(4), ink, true);
    }
    exgl_translate(cr, iconX, (height - Ui::font()) / 2);
    exgl_scale(cr, Ui::iconScale(), Ui::iconScale());
    Ui::color(cr, ink);
    exgl_set_line_width(cr, 1.1);
    exgl_set_line_cap(cr, EXGL_LINE_CAP_ROUND);
    exgl_set_line_join(cr, EXGL_LINE_JOIN_ROUND);
    switch (action) {
    case OpenFile:
        exgl_move_to(cr, .6, 8.5);
        exgl_line_to(cr, .6, 1.5);
        exgl_line_to(cr, 4, 1.5);
        exgl_line_to(cr, 5, 3);
        exgl_line_to(cr, 8, 3);
        exgl_line_to(cr, 8, 4.5);
        exgl_move_to(cr, .6, 8.5);
        exgl_line_to(cr, 2, 4.5);
        exgl_line_to(cr, 9.4, 4.5);
        exgl_line_to(cr, 8, 8.5);
        exgl_close_path(cr);
        exgl_stroke(cr);
        break;
    case Copy:
        if (copied) {
            exgl_move_to(cr, 1, 5);
            exgl_line_to(cr, 4, 8);
            exgl_line_to(cr, 9, 2);
        } else {
            exgl_move_to(cr, 2, 6.5);
            exgl_line_to(cr, .6, 6.5);
            exgl_line_to(cr, .6, .6);
            exgl_line_to(cr, 6.5, .6);
            exgl_line_to(cr, 6.5, 2);
            exgl_rectangle(cr, 3.5, 3.5, 5.9, 5.9);
        }
        exgl_stroke(cr);
        break;
    case Reload:
        exgl_arc(cr, 5, 5, 3.8, -.63, 4.27);
        exgl_move_to(cr, 8.4, .6);
        exgl_line_to(cr, 8.4, 3.4);
        exgl_line_to(cr, 5.6, 3.4);
        exgl_stroke(cr);
        break;
    case Larger:
    case Smaller:
        line(cr, 1, 5, 9, 5);
        if (action == Larger) line(cr, 5, 1, 5, 9);
        exgl_stroke(cr);
        break;
    case Fit:
        for (int i = 0; i < 4; ++i) {
            const int x = (i & 1) ? 9 : 1, y = (i & 2) ? 9 : 1;
            exgl_move_to(cr, x + ((i & 1) ? -2 : 2), y);
            exgl_line_to(cr, x, y);
            exgl_line_to(cr, x, y + ((i & 2) ? -2 : 2));
        }
        exgl_stroke(cr);
        break;
    case Sidebar:
        exgl_rectangle(cr, .6, 1.5, 8.8, 7);
        line(cr, 4, 1.5, 4, 8.5);
        exgl_stroke(cr);
        if (tree.isFlagVisible()) Ui::box(cr, 1.6, 2.5, 1.4, 5, 0, Ui::Accent);
        break;
    case Background:
        Ui::box(cr, 0, 0, 10, 10, 1.5, Ui::Ink);
        if (svg.paper() == WgtSvg::Paper::Dark)
            Ui::box(cr, 1, 1, 8, 8, 1, 0x303640);
        else if (svg.paper() == WgtSvg::Paper::Grid)
            for (int i = 0; i < 9; i += 2)
                Ui::box(cr, 10. / 3 * (i % 3), 10. / 3 * (i / 3), 10. / 3, 10. / 3, .5, 0x8592a1);
        break;
    default: break;
    }
}

void WndMain::onDrawSplitter(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage) {
    Exgl gl(canvas, damage);
    const auto r = widget->calcRect();
    const int x = r.x + r.w / 2;
    Ui::box(gl, r.x, r.y, r.w, r.h, 0, resizeHover ? 0x28423f : 0x20242b);
    Ui::box(gl, x - 1, r.y, 2, r.h, 0, resizeHover ? Ui::Accent : Ui::Edge);
    Ui::box(gl, x - Ui::px(2), r.y + r.h / 2 - Ui::px(20), Ui::px(4), Ui::px(40), 2,
            resizeHover ? Ui::Ink : 0x758090);
}

void WndMain::onDrawStatus(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage) {
    Exgl gl(canvas, damage);
    const auto r = widget->calcRect();
    exgl_translate(gl, r.x, r.y);
    Ui::box(gl, 0, 0, r.w, r.h, 0, Ui::Panel);
    Ui::box(gl, 0, 0, r.w, 1, 0, Ui::Edge);
    using Ui::px;
    const int mid = r.h / 2, pad = px(19);
    const char* const hints[Count] = {
        "Open an SVG    Ctrl+O", "Ctrl+C    Shapes only  Ctrl+Shift+C", "Reload file    R", "Zoom out    -", "Zoom in    +",
        "Actual size    1", "Fit to window    F", "Cycle page background    B", "Toggle Explorer    Ctrl+B",
        "Smaller UI text    Ctrl+-", "Reset UI text    Ctrl+0", "Larger UI text    Ctrl++"
    };
    const char* hint = nullptr;
    for (const auto& button : buttons) {
        if (button.getFlags(Ex_PtrEntered)) hint = hints[button.id];
    }
    if (copied) {
        const char* result = copiedObjects ? "Copied shapes     " : "Copied SVG only     ";
        Ui::label(gl, result + filename, pad, mid, r.w - 2 * pad, Ui::Accent, true);
        return;
    }
    if (!error.empty()) {
        Ui::label(gl, error, pad, mid, r.w - 2 * pad, 0xffaaa2);
        return;
    }
    if (resizeHover) {
        Ui::label(gl, "Drag to resize Explorer     Double-click to reset", pad, mid, r.w - 2 * pad, Ui::Accent);
        return;
    }
    if (!svg.document().valid()) {
        Ui::label(gl, "No file open", pad, mid, px(200), Ui::Muted);
    } else {
        Ui::box(gl, pad, Ui::BarPadding, px(38), Ui::font(), px(4), 0x26453f);
        Ui::label(gl, "SVG", pad, mid, px(38), Ui::Accent, true, true);
        const int fileWidth = std::min(px(370), r.w - px(478));
        Ui::label(gl, filename, px(68), mid, fileWidth, Ui::Ink, true);
        Ui::box(gl, fileWidth + px(84), Ui::BarPadding, 1, Ui::font(), 0, 0x474d57);
        Ui::label(gl, dimensions, fileWidth + px(100), mid, px(144), Ui::Muted);
        if (!hint && svg.document().partial()) {
            Ui::label(gl, "Some SVG features omitted", r.w - px(232), mid, px(220), 0xffc684, false, true);
            return;
        }
        if (!hint) hint = "Scroll to zoom     \xc2\xb7     Drag to pan";
    }
    if (hint) Ui::label(gl, hint, r.w - px(232), mid, px(220), Ui::Muted, false, true);
}
