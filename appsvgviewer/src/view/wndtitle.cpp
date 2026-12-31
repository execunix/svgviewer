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
    if (width >= Ui::px(844))
        Ui::box(gl, width - Ui::px(73), open.y, 1, open.h, 0, 0x414852);
    if (svg.editing()) {
        const auto r = editStrip;
        Ui::box(gl, r.x, r.y, r.w, r.h, 0, Ui::Panel);
        Ui::box(gl, r.x, r.bottom() - 1, r.w, 1, 0, Ui::Edge);
        for (const auto action : {DrawRect, Undo, Group, AlignLeft}) {
            const auto a = buttons[action].area;
            Ui::box(gl, a.x - Ui::px(5), a.y + 2, 1, a.h - 4, 0, 0x414852);
        }
    }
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
    const bool selected = active >= 0 && ((action == ToggleEdit && svg.editing()) ||
                          (action >= Pick && action <= DrawPath && svg.tool() == static_cast<EditTool>(action - Pick)) ||
                          (action == Fit && svg.fitting()) ||
                          (action == Original && !svg.fitting() && svg.scale() == 1.));
    const bool limit = ((action == Copy || action == ToggleEdit) && active < 0) ||
                       (action >= Duplicate && action <= AlignBottom &&
                        (active < 0 || pages[active]->editor.selection().empty())) || (action == FontSmaller && Ui::level() == 0) ||
                       (action == FontLarger && Ui::level() == Ui::LastLevel);
    const unsigned ink = limit ? 0x687382 : action == OpenFile ? Ui::Workspace :
                         selected || (action == Copy && copied) ? Ui::Accent : Ui::Ink;
    exgl_translate(cr, bounds.x, bounds.y);
    if (action == OpenFile)
        Ui::box(cr, 0, 0, width, height, Ui::px(7), pressed ? 0x56c4a4 : hover ? 0x93f2d6 : Ui::Accent);
    else if (hover || pressed || selected)
        Ui::box(cr, 0, 0, width, height, Ui::px(7), pressed ? 0x485360 : hover ? 0x3b424c : 0x25443f);
    if (widget->getFlags(Ex_Focused)) Ui::box(cr, Ui::px(7), height - 2, width - 2 * Ui::px(7), 2, 1, ink);

    if (action == ToggleEdit || action == SaveSvg) {
        if (!hover && !pressed && !selected)
            Ui::box(cr, 0, 0, width, height, Ui::px(6), action == SaveSvg ? 0x25443f : Ui::Edge);
        const char* label = action == SaveSvg ? (width < Ui::px(60) ? "Save" : "Save as") :
                            svg.editing() ? "View" : "Edit";
        Ui::label(cr, label, 0, height / 2, width, action == SaveSvg ? Ui::Accent : ink, true, true);
        return;
    }
    if (action == Original || action == FontSmaller || action == FontReset || action == FontLarger) {
        const auto label = action == Original ? "1:1" : action == FontReset ? std::to_string(Ui::font()) :
                           action == FontSmaller ? "A\xe2\x80\x93" : "A+";
        Ui::label(cr, label, 0, height / 2, width, action == FontReset ? Ui::Accent : ink, true, true);
        return;
    }
    int iconX = (width - Ui::font()) / 2;
    if (area.w >= Ui::px(844) && (action == OpenFile || action == Copy || action == Fit)) {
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
    default: drawEditIcon(cr, action); break;
    }
}

void WndMain::drawEditIcon(exgl_t* cr, Action action) {
    if (action >= AlignLeft && action <= AlignBottom) {
        if (action >= AlignTop) {
            exgl_translate(cr, 10, 0);
            exgl_rotate(cr, 1.5707963268);
        }
        const int slot = (action - AlignLeft) % 3;
        const double x = slot == 0 ? .5 : slot == 1 ? 5. : 9.5;
        line(cr, x, .5, x, 9.5);
        exgl_stroke(cr);
        exgl_rectangle(cr, 2, 2, 6, 2);
        exgl_rectangle(cr, 2 + slot, 6, 4, 2);
        exgl_fill(cr);
        return;
    }
    switch (action) {
    case Pick:
        exgl_move_to(cr, 1.5, .6);
        exgl_line_to(cr, 9.5, 5.3);
        exgl_line_to(cr, 5.6, 6);
        exgl_line_to(cr, 3.2, 9.5);
        exgl_close_path(cr);
        break;
    case Points:
        line(cr, 1.5, 2, 8.5, 8);
        exgl_stroke(cr);
        exgl_arc(cr, 1.5, 2, 1.5, 0, 6.284);
        exgl_fill(cr);
        exgl_arc(cr, 8.5, 8, 1.5, 0, 6.284);
        exgl_fill(cr);
        exgl_rectangle(cr, 3.5, 3.5, 3, 3);
        break;
    case DrawRect: exgl_rectangle(cr, .8, 1.6, 8.4, 6.8); break;
    case DrawOval: exgl_arc(cr, 5, 5, 4.1, 0, 6.284); break;
    case DrawLine: line(cr, 1, 9, 9, 1); break;
    case DrawLabel:
        exgl_move_to(cr, 1.2, 3);
        exgl_line_to(cr, 1.2, 1);
        exgl_line_to(cr, 8.8, 1);
        exgl_line_to(cr, 8.8, 3);
        line(cr, 5, 1, 5, 9);
        line(cr, 3.4, 9, 6.6, 9);
        break;
    case DrawPath:
        exgl_move_to(cr, 1, 8.5);
        exgl_curve_to(cr, 1, -2, 9, 12, 9, 1.5);
        exgl_rectangle(cr, .4, 7.8, 1.3, 1.3);
        exgl_rectangle(cr, 8.3, .9, 1.3, 1.3);
        break;
    case Redo: case Undo:
        if (action == Redo) { exgl_translate(cr, 10, 0); exgl_scale(cr, -1, 1); }
        exgl_move_to(cr, 3.5, 1);
        exgl_line_to(cr, .8, 3.5);
        exgl_line_to(cr, 3.5, 6);
        exgl_move_to(cr, 1, 3.5);
        exgl_line_to(cr, 6.5, 3.5);
        exgl_curve_to(cr, 10, 3.5, 10, 9, 6.5, 9);
        exgl_line_to(cr, 3, 9);
        break;
    case Duplicate:
        exgl_rectangle(cr, .6, .6, 6.2, 6.2);
        line(cr, 3.7, 2.2, 3.7, 5.2);
        line(cr, 2.2, 3.7, 5.2, 3.7);
        exgl_move_to(cr, 3.2, 9.3);
        exgl_line_to(cr, 9.3, 9.3);
        exgl_line_to(cr, 9.3, 3.2);
        break;
    case Remove:
        line(cr, 3.6, .6, 6.4, .6);
        line(cr, .6, 2.4, 9.4, 2.4);
        exgl_move_to(cr, 1.8, 2.4);
        exgl_line_to(cr, 2.4, 9.3);
        exgl_line_to(cr, 7.6, 9.3);
        exgl_line_to(cr, 8.2, 2.4);
        line(cr, 4, 4.3, 4, 7.2);
        line(cr, 6, 4.3, 6, 7.2);
        break;
    case Group:
        exgl_rectangle(cr, .5, .5, 9, 9);
        exgl_rectangle(cr, 2.5, 2.5, 2, 2);
        exgl_rectangle(cr, 5.5, 5.5, 2, 2);
        break;
    case Ungroup:
        exgl_rectangle(cr, .6, .6, 3.7, 3.7);
        exgl_rectangle(cr, 5.7, 5.7, 3.7, 3.7);
        line(cr, 7, .6, 9.4, .6);
        line(cr, 9.4, .6, 9.4, 3);
        line(cr, .6, 7, .6, 9.4);
        line(cr, .6, 9.4, 3, 9.4);
        break;
    default: return;
    }
    exgl_stroke(cr);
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
        "Smaller UI text    Ctrl+-", "Reset UI text    Ctrl+0", "Larger UI text    Ctrl++", "Switch View / Edit    E",
        "Select and move    V", "Edit path nodes    N", "Rectangle    M", "Ellipse    O", "Line    L",
        "Text    T", "Bezier curve    P", "Undo    Ctrl+Z", "Redo    Ctrl+Y", "Duplicate    Ctrl+D",
        "Delete    Del", "Group    Ctrl+G", "Ungroup    Ctrl+Shift+G", "Align left", "Center horizontally",
        "Align right", "Align top", "Center vertically", "Align bottom", "Save as SVG    Ctrl+S"
    };
    const char* hint = nullptr;
    for (const auto& button : buttons) {
        if (button.isFlagVisible() && button.getFlags(Ex_PtrEntered)) hint = hints[button.id];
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
        const int fileWidth = std::max(px(66), std::min(px(370), r.w - px(478)));
        Ui::label(gl, filename, px(68), mid, fileWidth, Ui::Ink, true);
        Ui::box(gl, fileWidth + px(84), Ui::BarPadding, 1, Ui::font(), 0, 0x474d57);
        const int available = r.w - fileWidth - px(338);
        if (svg.editing() && active >= 0) {
            const auto count = pages[active]->editor.selection().size();
            Ui::label(gl, count ? std::to_string(count) + " selected" : "Edit mode",
                      fileWidth + px(100), mid, available, Ui::Accent);
        } else Ui::label(gl, dimensions, fileWidth + px(100), mid, available, Ui::Muted);
        if (!hint && svg.document().partial()) {
            Ui::label(gl, "Some SVG features omitted", r.w - px(232), mid, px(220), 0xffc684, false, true);
            return;
        }
        if (!hint && svg.editing()) hint = "Space + drag to pan";
        if (!hint) hint = "Scroll to zoom     \xc2\xb7     Drag to pan";
    }
    if (hint) Ui::label(gl, hint, r.w - px(232), mid, px(220), Ui::Muted, false, true);
}
