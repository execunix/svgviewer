/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "wgttree.h"
#include "res.h"
#include <appgl.h>
#include <explat.h>
#include <algorithm>
#include <cmath>

namespace {

constexpr int GoHome = -2, Refresh = -3, Collapse = -4, Scrollbar = -5;
constexpr unsigned Sidebar = 0x20242b;

void drawActions(cairo_t* cr, int w, int hover) {
    Ui::label(cr, "EXPLORER", 16, 21, w - 111, 12, Ui::Muted, true);
    for (int i = 0; i < 3; ++i) {
        if (hover == GoHome - i) Ui::box(cr, w - 90 + i * 28, 9, 24, 24, 4, 0x393f49);
    }
    cairo_save(cr);
    cairo_translate(cr, w - 78, 21);
    cairo_set_line_width(cr, 1.55);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    Ui::color(cr, Ui::Muted);
    // Return to the launch directory, refresh, collapse folders.
    cairo_move_to(cr, -7, -1);
    cairo_line_to(cr, 0, -7);
    cairo_line_to(cr, 7, -1);
    cairo_move_to(cr, -5, -2);
    cairo_line_to(cr, -5, 6);
    cairo_line_to(cr, 5, 6);
    cairo_line_to(cr, 5, -2);
    cairo_stroke(cr);
    cairo_translate(cr, 28, 0);
    cairo_arc(cr, 0, 0, 6, -.6, 4.4);
    cairo_move_to(cr, 5.5, -7);
    cairo_line_to(cr, 5.5, -3);
    cairo_line_to(cr, 1.5, -3);
    cairo_stroke(cr);
    cairo_translate(cr, 28, 0);
    cairo_rectangle(cr, -4, -4, 10, 10);
    cairo_move_to(cr, -7, 2);
    cairo_line_to(cr, -7, -7);
    cairo_line_to(cr, 2, -7);
    cairo_move_to(cr, -1, 1);
    cairo_line_to(cr, 3, 1);
    cairo_stroke(cr);
    cairo_restore(cr);
}

void drawIcon(cairo_t* cr, const FileRow& row, int x, int y) {
    cairo_save(cr);
    cairo_translate(cr, x, y);
    cairo_set_line_width(cr, 1.5);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    if (row.folder) {
        Ui::color(cr, Ui::Muted);
        cairo_save(cr);
        if (row.expanded) cairo_rotate(cr, 1.5707963267948966);
        cairo_move_to(cr, -2, -4);
        cairo_line_to(cr, 2, 0);
        cairo_line_to(cr, -2, 4);
        cairo_stroke(cr);
        cairo_restore(cr);
        const unsigned folder = row.expanded ? 0xf6cb82 : 0xcbab73;
        Ui::box(cr, 12, -6, 7, 4, 1, folder);
        Ui::box(cr, 12, -4, 15, 10, 2, folder);
        Ui::box(cr, 12, -3, 15, 1, 0, 0xbb955b);
    } else {
        Ui::color(cr, Ui::Accent);
        cairo_move_to(cr, 13, 5);
        cairo_curve_to(cr, 14, -6, 24, 6, 26, -5);
        cairo_stroke(cr);
        Ui::box(cr, 11, 3, 4, 4, 1, Ui::Accent);
        Ui::box(cr, 24, -7, 4, 4, 1, Ui::Accent);
    }
    cairo_restore(cr);
}

} // namespace

bool WgtTree::init(ExWindow* window, std::function<void(const std::string&)> onOpen) {
    if (ExWidget::init(window, "Explorer", nullptr)) return false;
    setFlags(Ex_Selectable | Ex_FocusRender);
    setOpaque(true);
    open = std::move(onOpen);
    drawFunc = ExDrawFunc(this, &WgtTree::onDraw);
    addListener(this, &WgtTree::onInput, Ex_CbActivate);
    workingDirectory = exCurrentDir();
    if (tree.init("/", error)) goToWorkingDirectory();
    return true;
}

int WgtTree::count() const noexcept {
    return static_cast<int>(tree.rows().size());
}

int WgtTree::page() const noexcept {
    return std::max(1, (area.h - Header) / Row);
}

const std::string& WgtTree::selection() const noexcept {
    return current >= 0 && current < count() ? tree.rows()[current].path : workingDirectory;
}

void WgtTree::arrange(const ExRect& rect) {
    const bool initial = area.h == 0;
    const bool heightChanged = area.h != rect.h;
    setArea(rect);
    if (initial) first = current - page() / 3;
    if (heightChanged) select(current);
}

void WgtTree::scroll(int rows) {
    first = std::clamp(first + rows, 0, std::max(0, count() - page()));
    hover = -1;
    damage();
}

void WgtTree::select(int index) {
    current = std::clamp(index, 0, std::max(0, count() - 1));
    first = std::clamp(first, current - page() + 1, current);
    scroll(0);
}

void WgtTree::goToWorkingDirectory() {
    const int index = tree.reveal(workingDirectory, error);
    first = index - page() / 3;
    select(index);
}

void WgtTree::reveal(const std::string& file) {
    const int index = tree.reveal(file, error);
    if (index >= 0) select(index);
    else select(current);
}

void WgtTree::refresh() {
    const auto selected = selection();
    if (tree.refresh(error)) {
        const auto& rows = tree.rows();
        const auto it = std::find_if(rows.begin(), rows.end(), [&](const auto& r) { return r.path == selected; });
        if (it != rows.end()) current = static_cast<int>(it - rows.begin());
    }
    select(current);
}

void WgtTree::activate(int index) {
    error.clear();
    if (index == Refresh) {
        refresh();
    } else if (index == GoHome) {
        goToWorkingDirectory();
    } else if (index == Collapse) {
        tree.collapse();
        select(0);
    } else if (index >= 0 && index < count()) {
        select(index);
        if (tree.rows()[index].folder) {
            tree.toggle(index, error);
            scroll(0);
        } else {
            const auto file = selection();
            open(file);
        }
    }
    damage();
}

bool WgtTree::key(const ExMsg& msg) {
    if (msg.wParam == VK_F5) {
        refresh();
        return true;
    }
    if (current >= count()) return false;
    const auto& row = tree.rows()[current];
    switch (msg.wParam) {
    case VK_HOME: select(0); break;
    case VK_END: select(count() - 1); break;
    case VK_UP: select(current - 1); break;
    case VK_DOWN: select(current + 1); break;
    case VK_PRIOR: select(current - page()); break;
    case VK_NEXT: select(current + page()); break;
    case VK_SPACE: case VK_RETURN: activate(current); break;
    case VK_RIGHT:
        if (row.folder && !row.expanded) activate(current);
        else if (current + 1 < count() && tree.rows()[current + 1].depth > row.depth) select(current + 1);
        break;
    case VK_LEFT:
        if (row.expanded) {
            activate(current);
        } else {
            int parent = current;
            while (parent && tree.rows()[parent].depth >= row.depth) --parent;
            select(parent);
        }
        break;
    default: return false;
    }
    return true;
}

ExRect WgtTree::thumb() const noexcept {
    const int track = area.h - Header;
    if (track < 24 || count() <= page()) return ExRect(0);
    const int h = std::max(24, track * page() / count());
    const int y = Header + static_cast<int>(double(first) * (track - h) / (count() - page()));
    return ExRect(area.w - 9, y, 6, h);
}

int WgtTree::hit(const ExPoint& point) const noexcept {
    if (!area.contain(point)) return -1;
    const int x = point.x - area.x, y = point.y - area.y;
    if (y < Header) {
        const int n = (x - area.w + 92);
        return n >= 0 && n < 84 ? GoHome - n / 28 : -1;
    }
    if (!error.empty() && y >= area.h - 30) return -1;
    if (x >= area.w - 12 && thumb().h) return Scrollbar;
    const int index = first + (y - Header) / Row;
    return index < count() ? index : -1;
}

uint32 WgtTree::onInput(ExWidget*, ExCbInfo* info) {
    if (!info->exmsg) return Ex_Continue;
    const auto point = info->exmsg->pt;
    const int index = hit(point);
    if (info->type == Ex_CbButPress) {
        getWindow()->giveFocus(this);
        pressed = index;
        if (index == Scrollbar) {
            const auto bar = thumb();
            const int y = point.y - area.y;
            if (y < bar.y || y >= bar.bottom()) scroll(y < bar.y ? -page() : page());
            else {
                dragOffset = y - bar.y;
                getWindow()->setCapture(this);
            }
        }
    } else if (info->type == Ex_CbButRelease) {
        if (dragOffset >= 0) getWindow()->setCapture(nullptr);
        dragOffset = -1;
    } else if (info->type == Ex_CbActivate) {
        if (index == pressed && index != Scrollbar) activate(index);
        pressed = -1;
    } else if (info->type == Ex_CbPtrMove && dragOffset >= 0) {
        const int travel = area.h - Header - thumb().h;
        if (travel > 0) {
            const double ratio = std::clamp(double(point.y - area.y - Header - dragOffset) / travel, 0., 1.);
            scroll(static_cast<int>(std::round(ratio * (count() - page()))) - first);
        }
    } else if (info->type == Ex_CbPtrMove || info->type == Ex_CbPtrLeave) {
        const int target = info->type == Ex_CbPtrLeave ? -1 : index;
        if (hover != target) {
            hover = target;
            damage();
        }
    }
    return Ex_Continue;
}

void WgtTree::onDraw(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage) {
    AppGl gl(canvas, damage);
    const auto r = widget->calcRect();
    cairo_translate(gl, r.x, r.y);
    Ui::box(gl, 0, 0, r.w, r.h, 0, Sidebar);
    drawActions(gl, r.w, hover);
    for (int i = first; i < count() && i <= first + page(); ++i) {
        const auto& row = tree.rows()[i];
        const int top = Header + (i - first) * Row;
        const int middle = top + Row / 2;
        const bool selected = i == current;
        if (selected || i == hover) {
            Ui::box(gl, 0, top, r.w - 1, Row, 0, selected ? 0x28423f : 0x2d333c);
            if (selected) Ui::box(gl, 0, top, 3, Row, 0, Ui::Accent);
        }
        // Always leave space for a filename, even in deeply nested folders.
        const int x = std::min(17 + 13 * row.depth, r.w - 126);
        for (int guide = 17; guide < x; guide += 13) {
            Ui::box(gl, guide, top, 1, Row, 0, 0x373d46);
        }
        drawIcon(gl, row, x, middle);
        Ui::label(gl, row.name, x + 35, middle, r.w - x - 49, 14,
                  selected ? Ui::Accent : Ui::Ink, selected);
    }
    const auto bar = thumb();
    if (bar.h) Ui::box(gl, bar.x, bar.y, bar.w, bar.h, 3, hover == Scrollbar ? Ui::Muted : 0x535d69);
    if (!error.empty()) {
        Ui::box(gl, 0, r.h - 30, r.w - 1, 30, 0, Sidebar);
        Ui::label(gl, error, 12, r.h - 15, r.w - 24, 13, 0xffaaa2);
    }
}
