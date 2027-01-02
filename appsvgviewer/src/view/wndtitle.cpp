/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "wndmain.h"
#include "res.h"
#include <algorithm>
#include <cstdio>
#include <initializer_list>

namespace {

void polyline(Ui::Context& gc, std::initializer_list<ExglPoint> points) {
    if (!points.size()) return;
    auto it = points.begin();
#if CONF_CAIRO
    cairo_move_to(gc, it->x, it->y);
    while (++it != points.end()) cairo_line_to(gc, it->x, it->y);
#else
    gc.moveTo(it->x, it->y);
    while (++it != points.end()) gc.lineTo(it->x, it->y);
#endif
}

} // namespace

void WndMain::onDrawTitle(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage) {
#if CONF_CAIRO
    if (!canvas->prepare<AppGl>()) return;
    AppGl& gc = canvas->gc<AppGl>();
    if (!gc.saveDraw()) return;
    cairo_identity_matrix(gc);
#else
    if (!canvas->isReady()) return;
    ExglCtx& gc = canvas->gc();
    if (!gc.saveDraw()) return;
    if (gc.depth == ExglCtx::SaveCapacity) return gc.restoreDraw();
    gc.identityMatrix();
#endif
    gc.clip(damage);
    try {
        const auto bounds = widget->calcRect();
#if CONF_CAIRO
        cairo_translate(gc, bounds.x, bounds.y);
#else
        gc.translate(bounds.x, bounds.y);
#endif
        const int width = bounds.w;
        const auto& open = buttons[OpenFile].area;
        const int height = open.bottom() + Ui::BarPadding;
        Ui::box(gc, 0, 0, width, height, 0, Ui::Panel);
        Ui::box(gc, 0, height - 1, width, 1, 0, Ui::Edge);
        if (open.x >= Ui::px(180)) {
            const int y = (height - Ui::font()) / 2;
            const double scale = Ui::iconScale();
            Ui::color(gc, Ui::Accent);
#if CONF_CAIRO
            cairo_save(gc);
            cairo_translate(gc, Ui::px(20), y);
            cairo_scale(gc, scale, scale);
            cairo_set_line_width(gc, 1.2);
            cairo_move_to(gc, 1.5, 8.5);
            cairo_curve_to(gc, 1.5, 1.5, 8.5, 8.5, 8.5, 1.5);
            cairo_stroke(gc);
#else
            gc.save();
            gc.translate(Ui::px(20), y);
            gc.scale(scale, scale);
            gc.setLineWidth(1.2);
            gc.moveTo(1.5, 8.5);
            gc.curveTo(1.5, 1.5, 8.5, 8.5, 8.5, 1.5);
            gc.stroke();
#endif
            Ui::box(gc, 0, 7, 3, 3, .6, Ui::Accent);
            Ui::box(gc, 7, 0, 3, 3, .6, Ui::Accent);
            Ui::box(gc, 3.5, 3.5, 3, 3, 1.5, Ui::Ink);
#if CONF_CAIRO
            cairo_restore(gc);
#else
            gc.restore();
#endif
            Ui::label(gc, "SVG Viewer", Ui::px(30) + Ui::font(), height / 2, Ui::px(110), Ui::Ink, true);
            Ui::box(gc, Ui::px(162), open.y, 1, open.h, 0, 0x414852);
        }
        const auto group = [&](Action first, Action last) {
            const auto& a = buttons[first].area;
            Ui::box(gc, a.x, a.y, buttons[last].area.right() - a.x, a.h, Ui::px(7), 0x191d23);
        };
        group(FontSmaller, FontLarger);
        group(Smaller, Larger);
        if (width >= Ui::px(844))
            Ui::box(gc, width - Ui::px(73), open.y, 1, open.h, 0, 0x414852);
        if (svg.editing()) {
            const auto r = editStrip;
            Ui::box(gc, r.x, r.y, r.w, r.h, 0, Ui::Panel);
            Ui::box(gc, r.x, r.bottom() - 1, r.w, 1, 0, Ui::Edge);
            for (const auto action : {DrawRect, Undo, Group, AlignLeft}) {
                const auto a = buttons[action].area;
                Ui::box(gc, a.x - Ui::px(5), a.y + 2, 1, a.h - 4, 0, 0x414852);
            }
        }
        char percent[40];
        const double scale = svg.scale() * 100.;
        std::snprintf(percent, sizeof(percent), scale < 10 ? "%.2g%%" : "%.0f%%", scale);
        const int x = buttons[Smaller].area.right();
        Ui::label(gc, active < 0 ? "--" : percent, x, height / 2, buttons[Larger].area.x - x,
                  Ui::Ink, true, true);
    } catch (...) {
        gc.restoreDraw();
        throw;
    }
    gc.restoreDraw();
}

void WndMain::onDrawButton(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage) {
#if CONF_CAIRO
    if (!canvas->prepare<AppGl>()) return;
    AppGl& gc = canvas->gc<AppGl>();
    if (!gc.saveDraw()) return;
    cairo_identity_matrix(gc);
#else
    if (!canvas->isReady()) return;
    ExglCtx& gc = canvas->gc();
    if (!gc.saveDraw()) return;
    if (gc.depth == ExglCtx::SaveCapacity) return gc.restoreDraw();
    gc.identityMatrix();
#endif
    gc.clip(damage);
    try {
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
#if CONF_CAIRO
        cairo_translate(gc, bounds.x, bounds.y);
#else
        gc.translate(bounds.x, bounds.y);
#endif
        if (action == OpenFile)
            Ui::box(gc, 0, 0, width, height, Ui::px(7), pressed ? 0x56c4a4 : hover ? 0x93f2d6 : Ui::Accent);
        else if (hover || pressed || selected)
            Ui::box(gc, 0, 0, width, height, Ui::px(7), pressed ? 0x485360 : hover ? 0x3b424c : 0x25443f);
        if (widget->getFlags(Ex_Focused)) Ui::box(gc, Ui::px(7), height - 2, width - 2 * Ui::px(7), 2, 1, ink);

        if (action == ToggleEdit || action == SaveSvg) {
            if (!hover && !pressed && !selected)
                Ui::box(gc, 0, 0, width, height, Ui::px(6), action == SaveSvg ? 0x25443f : Ui::Edge);
            const char* label = action == SaveSvg ? (width < Ui::px(60) ? "Save" : "Save as") :
                                svg.editing() ? "View" : "Edit";
            Ui::label(gc, label, 0, height / 2, width, action == SaveSvg ? Ui::Accent : ink, true, true);
            return gc.restoreDraw();
        }
        if (action == Original || action == FontSmaller || action == FontReset || action == FontLarger) {
            const auto label = action == Original ? "1:1" : action == FontReset ? std::to_string(Ui::font()) :
                               action == FontSmaller ? "A\xe2\x80\x93" : "A+";
            Ui::label(gc, label, 0, height / 2, width, action == FontReset ? Ui::Accent : ink, true, true);
            return gc.restoreDraw();
        }
        int iconX = (width - Ui::font()) / 2;
        if (area.w >= Ui::px(844) && (action == OpenFile || action == Copy || action == Fit)) {
            const char* label = action == OpenFile ? "Open" : action == Fit ? "Fit" : copied ? "Copied" : "Copy";
            iconX = Ui::px(12);
            const int x = iconX + Ui::font() + Ui::px(7);
            Ui::label(gc, label, x, height / 2, width - x - Ui::px(4), ink, true);
        }
        const int iconY = (height - Ui::font()) / 2;
        const double scale = Ui::iconScale();
        Ui::color(gc, ink);
#if CONF_CAIRO
        cairo_translate(gc, iconX, iconY);
        cairo_scale(gc, scale, scale);
        cairo_set_line_width(gc, 1.1);
        cairo_set_line_cap(gc, CAIRO_LINE_CAP_ROUND);
        cairo_set_line_join(gc, CAIRO_LINE_JOIN_ROUND);
#else
        gc.translate(iconX, iconY);
        gc.scale(scale, scale);
        gc.setLineWidth(1.1);
        gc.setLineCap(ExglLineCap::Round);
        gc.setLineJoin(ExglLineJoin::Round);
#endif

        if (action >= AlignLeft && action <= AlignBottom) {
            const int slot = (action - AlignLeft) % 3;
            const double x = slot == 0 ? .5 : slot == 1 ? 5. : 9.5;
#if CONF_CAIRO
            if (action >= AlignTop) {
                cairo_translate(gc, 10, 0);
                cairo_rotate(gc, 1.5707963268);
            }
            cairo_move_to(gc, x, .5);
            cairo_line_to(gc, x, 9.5);
            cairo_stroke(gc);
            cairo_rectangle(gc, 2, 2, 6, 2);
            cairo_rectangle(gc, 2 + slot, 6, 4, 2);
            cairo_fill(gc);
#else
            if (action >= AlignTop) {
                gc.translate(10, 0);
                gc.rotate(1.5707963268);
            }
            gc.moveTo(x, .5);
            gc.lineTo(x, 9.5);
            gc.stroke();
            gc.rectangle(2, 2, 6, 2);
            gc.rectangle(2 + slot, 6, 4, 2);
            gc.fill();
#endif
            return gc.restoreDraw();
        }

        switch (action) {
        case OpenFile:
            polyline(gc, {{.6, 8.5}, {.6, 1.5}, {4., 1.5}, {5, 3}, {8, 3}, {8., 4.5}});
            polyline(gc, {{.6, 8.5}, {2., 4.5}, {9.4, 4.5}, {8., 8.5}});
#if CONF_CAIRO
            cairo_close_path(gc);
#else
            gc.closePath();
#endif
            break;
        case Copy:
            if (copied) {
                polyline(gc, {{1, 5}, {4, 8}, {9, 2}});
            } else {
                polyline(gc, {{2., 6.5}, {.6, 6.5}, {.6, .6}, {6.5, .6}, {6.5, 2.}});
#if CONF_CAIRO
                cairo_rectangle(gc, 3.5, 3.5, 5.9, 5.9);
#else
                gc.rectangle(3.5, 3.5, 5.9, 5.9);
#endif
            }
            break;
        case Reload:
#if CONF_CAIRO
            cairo_arc(gc, 5, 5, 3.8, -.63, 4.27);
#else
            gc.arc(5, 5, 3.8, -.63, 4.27);
#endif
            polyline(gc, {{8.4, .6}, {8.4, 3.4}, {5.6, 3.4}});
            break;
        case Larger:
        case Smaller:
            polyline(gc, {{1, 5}, {9, 5}});
            if (action == Larger) polyline(gc, {{5, 1}, {5, 9}});
            break;
        case Fit:
            for (int i = 0; i < 4; ++i) {
                const int x = (i & 1) ? 9 : 1, y = (i & 2) ? 9 : 1;
                polyline(gc, {{x + ((i & 1) ? -2 : 2), y}, {x, y}, {x, y + ((i & 2) ? -2 : 2)}});
            }
            break;
        case Sidebar:
#if CONF_CAIRO
            cairo_rectangle(gc, .6, 1.5, 8.8, 7);
#else
            gc.rectangle(.6, 1.5, 8.8, 7);
#endif
            polyline(gc, {{4., 1.5}, {4., 8.5}});
            break;
        case Background:
            Ui::box(gc, 0, 0, 10, 10, 1.5, Ui::Ink);
            if (svg.paper() == WgtSvg::Paper::Dark)
                Ui::box(gc, 1, 1, 8, 8, 1, 0x303640);
            else if (svg.paper() == WgtSvg::Paper::Grid)
                for (int i = 0; i < 9; i += 2)
                    Ui::box(gc, 10. / 3 * (i % 3), 10. / 3 * (i / 3), 10. / 3, 10. / 3, .5, 0x8592a1);
            return gc.restoreDraw();
        case Pick:
            polyline(gc, {{1.5, .6}, {9.5, 5.3}, {5.6, 6.}, {3.2, 9.5}});
#if CONF_CAIRO
            cairo_close_path(gc);
#else
            gc.closePath();
#endif
            break;
        case Points:
            polyline(gc, {{1.5, 2.}, {8.5, 8.}});
#if CONF_CAIRO
            cairo_stroke(gc);
            cairo_arc(gc, 1.5, 2, 1.5, 0, 6.284);
            cairo_fill(gc);
            cairo_arc(gc, 8.5, 8, 1.5, 0, 6.284);
            cairo_fill(gc);
            cairo_rectangle(gc, 3.5, 3.5, 3, 3);
#else
            gc.stroke();
            gc.arc(1.5, 2, 1.5, 0, 6.284);
            gc.fill();
            gc.arc(8.5, 8, 1.5, 0, 6.284);
            gc.fill();
            gc.rectangle(3.5, 3.5, 3, 3);
#endif
            break;
        case DrawRect:
#if CONF_CAIRO
            cairo_rectangle(gc, .8, 1.6, 8.4, 6.8);
#else
            gc.rectangle(.8, 1.6, 8.4, 6.8);
#endif
            break;
        case DrawOval:
#if CONF_CAIRO
            cairo_arc(gc, 5, 5, 4.1, 0, 6.284);
#else
            gc.arc(5, 5, 4.1, 0, 6.284);
#endif
            break;
        case DrawLine:
            polyline(gc, {{1, 9}, {9, 1}});
            break;
        case DrawLabel:
            polyline(gc, {{1.2, 3.}, {1.2, 1.}, {8.8, 1.}, {8.8, 3.}});
            polyline(gc, {{5, 1}, {5, 9}});
            polyline(gc, {{3.4, 9.}, {6.6, 9.}});
            break;
        case DrawPath:
#if CONF_CAIRO
            cairo_move_to(gc, 1, 8.5);
            cairo_curve_to(gc, 1, -2, 9, 12, 9, 1.5);
            cairo_rectangle(gc, .4, 7.8, 1.3, 1.3);
            cairo_rectangle(gc, 8.3, .9, 1.3, 1.3);
#else
            gc.moveTo(1, 8.5);
            gc.curveTo(1, -2, 9, 12, 9, 1.5);
            gc.rectangle(.4, 7.8, 1.3, 1.3);
            gc.rectangle(8.3, .9, 1.3, 1.3);
#endif
            break;
        case Redo:
        case Undo:
            if (action == Redo) {
#if CONF_CAIRO
                cairo_translate(gc, 10, 0);
                cairo_scale(gc, -1, 1);
#else
                gc.translate(10, 0);
                gc.scale(-1, 1);
#endif
            }
            polyline(gc, {{3.5, 1.}, {.8, 3.5}, {3.5, 6.}});
            polyline(gc, {{1., 3.5}, {6.5, 3.5}});
#if CONF_CAIRO
            cairo_curve_to(gc, 10, 3.5, 10, 9, 6.5, 9);
            cairo_line_to(gc, 3, 9);
#else
            gc.curveTo(10, 3.5, 10, 9, 6.5, 9);
            gc.lineTo(3, 9);
#endif
            break;
        case Duplicate:
#if CONF_CAIRO
            cairo_rectangle(gc, .6, .6, 6.2, 6.2);
#else
            gc.rectangle(.6, .6, 6.2, 6.2);
#endif
            polyline(gc, {{3.7, 2.2}, {3.7, 5.2}});
            polyline(gc, {{2.2, 3.7}, {5.2, 3.7}});
            polyline(gc, {{3.2, 9.3}, {9.3, 9.3}, {9.3, 3.2}});
            break;
        case Remove:
            polyline(gc, {{3.6, .6}, {6.4, .6}});
            polyline(gc, {{.6, 2.4}, {9.4, 2.4}});
            polyline(gc, {{1.8, 2.4}, {2.4, 9.3}, {7.6, 9.3}, {8.2, 2.4}});
            polyline(gc, {{4., 4.3}, {4., 7.2}});
            polyline(gc, {{6., 4.3}, {6., 7.2}});
            break;
        case Group:
#if CONF_CAIRO
            cairo_rectangle(gc, .5, .5, 9, 9);
            cairo_rectangle(gc, 2.5, 2.5, 2, 2);
            cairo_rectangle(gc, 5.5, 5.5, 2, 2);
#else
            gc.rectangle(.5, .5, 9, 9);
            gc.rectangle(2.5, 2.5, 2, 2);
            gc.rectangle(5.5, 5.5, 2, 2);
#endif
            break;
        case Ungroup:
#if CONF_CAIRO
            cairo_rectangle(gc, .6, .6, 3.7, 3.7);
            cairo_rectangle(gc, 5.7, 5.7, 3.7, 3.7);
#else
            gc.rectangle(.6, .6, 3.7, 3.7);
            gc.rectangle(5.7, 5.7, 3.7, 3.7);
#endif
            polyline(gc, {{7., .6}, {9.4, .6}});
            polyline(gc, {{9.4, .6}, {9.4, 3.}});
            polyline(gc, {{.6, 7.}, {.6, 9.4}});
            polyline(gc, {{.6, 9.4}, {3., 9.4}});
            break;
        default:
            return gc.restoreDraw();
        }
#if CONF_CAIRO
        cairo_stroke(gc);
#else
        gc.stroke();
#endif
        if (action == Sidebar && tree.isFlagVisible()) Ui::box(gc, 1.6, 2.5, 1.4, 5, 0, Ui::Accent);
    } catch (...) {
        gc.restoreDraw();
        throw;
    }
    gc.restoreDraw();
}

void WndMain::onDrawSplitter(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage) {
#if CONF_CAIRO
    if (!canvas->prepare<AppGl>()) return;
    AppGl& gc = canvas->gc<AppGl>();
    if (!gc.saveDraw()) return;
    cairo_identity_matrix(gc);
#else
    if (!canvas->isReady()) return;
    ExglCtx& gc = canvas->gc();
    if (!gc.saveDraw()) return;
    gc.identityMatrix();
#endif
    gc.clip(damage);
    try {
        const auto r = widget->calcRect();
        const int x = r.x + r.w / 2;
        Ui::color(gc, resizeHover ? 0x28423f : 0x20242b);
#if CONF_CAIRO
        cairo_rectangle(gc, r.x, r.y, r.w, r.h);
        cairo_fill(gc);
        Ui::color(gc, resizeHover ? Ui::Accent : Ui::Edge);
        cairo_rectangle(gc, x - 1, r.y, 2, r.h);
        cairo_fill(gc);
#else
        gc.rectangle(r.x, r.y, r.w, r.h);
        gc.fill();
        Ui::color(gc, resizeHover ? Ui::Accent : Ui::Edge);
        gc.rectangle(x - 1, r.y, 2, r.h);
        gc.fill();
#endif
        Ui::box(gc, x - Ui::px(2), r.y + r.h / 2 - Ui::px(20), Ui::px(4), Ui::px(40), 2,
                resizeHover ? Ui::Ink : 0x758090);
    } catch (...) {
        gc.restoreDraw();
        throw;
    }
    gc.restoreDraw();
}

void WndMain::onDrawStatus(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage) {
#if CONF_CAIRO
    if (!canvas->prepare<AppGl>()) return;
    AppGl& gc = canvas->gc<AppGl>();
    if (!gc.saveDraw()) return;
    cairo_identity_matrix(gc);
#else
    if (!canvas->isReady()) return;
    ExglCtx& gc = canvas->gc();
    if (!gc.saveDraw()) return;
    if (gc.depth == ExglCtx::SaveCapacity) return gc.restoreDraw();
    gc.identityMatrix();
#endif
    gc.clip(damage);
    try {
        const auto r = widget->calcRect();
#if CONF_CAIRO
        cairo_translate(gc, r.x, r.y);
#else
        gc.translate(r.x, r.y);
#endif
        Ui::box(gc, 0, 0, r.w, r.h, 0, Ui::Panel);
        Ui::box(gc, 0, 0, r.w, 1, 0, Ui::Edge);
        using Ui::px;
        const int mid = r.h / 2, pad = px(19);
        static constexpr const char* hints[Count] = {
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
            Ui::label(gc, result + filename, pad, mid, r.w - 2 * pad, Ui::Accent, true);
            return gc.restoreDraw();
        }
        if (!error.empty()) {
            Ui::label(gc, error, pad, mid, r.w - 2 * pad, 0xffaaa2);
            return gc.restoreDraw();
        }
        if (resizeHover) {
            Ui::label(gc, "Drag to resize Explorer     Double-click to reset", pad, mid, r.w - 2 * pad, Ui::Accent);
            return gc.restoreDraw();
        }
        if (!svg.document().valid()) {
            Ui::label(gc, "No file open", pad, mid, px(200), Ui::Muted);
        } else {
            Ui::box(gc, pad, Ui::BarPadding, px(38), Ui::font(), px(4), 0x26453f);
            Ui::label(gc, "SVG", pad, mid, px(38), Ui::Accent, true, true);
            const int fileWidth = std::max(px(66), std::min(px(370), r.w - px(478)));
            Ui::label(gc, filename, px(68), mid, fileWidth, Ui::Ink, true);
            Ui::box(gc, fileWidth + px(84), Ui::BarPadding, 1, Ui::font(), 0, 0x474d57);
            const int available = r.w - fileWidth - px(338);
            if (svg.editing() && active >= 0) {
                const auto count = pages[active]->editor.selection().size();
                Ui::label(gc, count ? std::to_string(count) + " selected" : "Edit mode",
                          fileWidth + px(100), mid, available, Ui::Accent);
            } else Ui::label(gc, dimensions, fileWidth + px(100), mid, available, Ui::Muted);
            if (!hint && svg.document().partial()) {
                Ui::label(gc, "Some SVG features omitted", r.w - px(232), mid, px(220), 0xffc684, false, true);
                return gc.restoreDraw();
            }
            if (!hint && svg.editing()) hint = "Space + drag to pan";
            if (!hint) hint = "Scroll to zoom     \xc2\xb7     Drag to pan";
        }
        if (hint) Ui::label(gc, hint, r.w - px(232), mid, px(220), Ui::Muted, false, true);
    } catch (...) {
        gc.restoreDraw();
        throw;
    }
    gc.restoreDraw();
}
