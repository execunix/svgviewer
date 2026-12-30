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

constexpr int GoHome = -2, Refresh = -3, Collapse = -4, Vertical = -5, Horizontal = -6;
constexpr unsigned Sidebar = 0x20242b;
using Ui::px;
using Ui::treeRowHeight;

int gutter() noexcept { return px(12); }
int actionWidth() noexcept { return px(16); }
int actionsLeft(int w) noexcept { return w - px(4) - 3 * actionWidth(); }
int indent(int depth) noexcept { return px(8) + depth * Ui::font(); }
int iconOffset() noexcept { return Ui::font() / 2 + 1; }
int labelOffset() noexcept { return iconOffset() + Ui::font() + px(3); }

// Each icon occupies a font-sized square with one pixel above and below.
void beginIcon(cairo_t* cr, int x, int top) {
    cairo_save(cr);
    cairo_translate(cr, x, top + 1);
    cairo_scale(cr, Ui::iconScale(), Ui::iconScale());
    cairo_set_line_width(cr, 1.);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
}

void drawActions(cairo_t* cr, int w, int hover) {
    const int left = actionsLeft(w);
    Ui::label(cr, "EXPLORER", px(6), treeRowHeight() / 2, left - px(8), Ui::Muted, true);
    for (int i = 0; i < 3; ++i) {
        const int x = left + i * actionWidth();
        if (hover == GoHome - i) Ui::box(cr, x, 0, actionWidth(), treeRowHeight(), px(2), 0x393f49);
        beginIcon(cr, x + (actionWidth() - Ui::font()) / 2, 0);
        Ui::color(cr, Ui::Muted);
        switch (GoHome - i) {
        case GoHome:
            cairo_move_to(cr, .5, 4.5);
            cairo_line_to(cr, 5, .5);
            cairo_line_to(cr, 9.5, 4.5);
            cairo_move_to(cr, 1.5, 4);
            cairo_line_to(cr, 1.5, 9.5);
            cairo_line_to(cr, 8.5, 9.5);
            cairo_line_to(cr, 8.5, 4);
            break;
        case Refresh:
            cairo_arc(cr, 5, 5, 4.25, -.5, 4.45);
            cairo_move_to(cr, 8.5, .5);
            cairo_line_to(cr, 8.5, 3.5);
            cairo_line_to(cr, 5.5, 3.5);
            break;
        case Collapse:
            cairo_rectangle(cr, 2.5, 2.5, 7, 7);
            cairo_move_to(cr, .5, 7);
            cairo_line_to(cr, .5, .5);
            cairo_line_to(cr, 7, .5);
            cairo_move_to(cr, 4.5, 6);
            cairo_line_to(cr, 7.5, 6);
            break;
        }
        cairo_stroke(cr);
        cairo_restore(cr);
    }
}

void drawIcon(cairo_t* cr, const FileRow& row, int x, int top) {
    if (row.folder) {
        beginIcon(cr, x - Ui::font() / 2, top);
        Ui::color(cr, Ui::Muted);
        cairo_translate(cr, 5, 5);
        if (row.expanded) cairo_rotate(cr, 1.5707963267948966);
        cairo_move_to(cr, -1.5, -3);
        cairo_line_to(cr, 1.5, 0);
        cairo_line_to(cr, -1.5, 3);
        cairo_stroke(cr);
        cairo_restore(cr);
    }
    beginIcon(cr, x + iconOffset(), top);
    if (row.folder) {
        const unsigned folder = row.expanded ? 0xf6cb82 : 0xcbab73;
        Ui::box(cr, 0, 0, 5, 4, 1, folder);
        Ui::box(cr, 0, 2, 10, 8, 1, folder);
        Ui::box(cr, 0, 3, 10, 1, 0, 0xbb955b);
    } else {
        Ui::color(cr, Ui::Accent);
        cairo_move_to(cr, 1.5, 8.5);
        cairo_curve_to(cr, 2, 1, 8, 9, 8.5, 1.5);
        cairo_stroke(cr);
        Ui::box(cr, 0, 7, 3, 3, .75, Ui::Accent);
        Ui::box(cr, 7, 0, 3, 3, .75, Ui::Accent);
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

int WgtTree::viewWidth() const noexcept {
    return std::max(0, area.w - gutter());
}

int WgtTree::horizontalLimit() const noexcept {
    return std::max(0, contentWidth - viewWidth());
}

int WgtTree::viewHeight() const noexcept {
    const int reserved = (horizontalLimit() ? gutter() : 0) + (error.empty() ? 0 : treeRowHeight());
    return std::max(0, area.h - treeRowHeight() - reserved);
}

int WgtTree::page() const noexcept {
    return std::max(1, viewHeight() / treeRowHeight());
}

void WgtTree::measure() {
    // Size for the bold selection as well. Scrolling and splitter drags reuse this extent.
    measuredFont = Ui::font();
    contentWidth = 0;
    for (const auto& row : tree.rows()) {
        const int width = Ui::textWidth(row.name, true);
        contentWidth = std::max(contentWidth, indent(row.depth) + labelOffset() + width + px(4));
    }
    left = std::min(left, horizontalLimit());
}

const std::string& WgtTree::selection() const noexcept {
    return current >= 0 && current < count() ? tree.rows()[current].path : workingDirectory;
}

void WgtTree::arrange(const ExRect& rect) {
    const bool initial = area.h == 0;
    const bool heightChanged = area.h != rect.h;
    const bool fontChanged = measuredFont != Ui::font();
    setArea(rect);
    if (fontChanged) measure();
    left = std::min(left, horizontalLimit());
    if (initial) first = current - page() / 3;
    if (heightChanged || fontChanged) select(current);
    else first = std::min(first, std::max(0, count() - page()));
}

void WgtTree::scroll(int rows) {
    scrollTo(Vertical, first + rows);
}

void WgtTree::scrollHorizontal(int direction) {
    scrollTo(Horizontal, left + direction * px(48));
}

void WgtTree::scrollTo(int axis, int position) {
    if (axis == Horizontal) left = std::clamp(position, 0, horizontalLimit());
    else first = std::clamp(position, 0, std::max(0, count() - page()));
    hover = -1;
    damage();
}

void WgtTree::select(int index) {
    current = std::clamp(index, 0, std::max(0, count() - 1));
    first = std::clamp(first, current - page() + 1, current);
    if (viewWidth() && count()) {
        // Keep the disclosure arrow and the start of a deeply nested name in view.
        const int x = indent(tree.rows()[current].depth) - indent(0);
        const int margin = std::min(viewWidth(), px(76));
        left = std::clamp(left, x + margin - viewWidth(), x);
        left = std::clamp(left, 0, horizontalLimit());
    }
    scroll(0);
}

void WgtTree::goToWorkingDirectory() {
    const int index = tree.reveal(workingDirectory, error);
    measure();
    first = index - page() / 3;
    select(index);
}

void WgtTree::reveal(const std::string& file) {
    const int previous = count();
    const int index = tree.reveal(file, error);
    if (count() != previous) measure();
    if (index >= 0) select(index);
    else select(current);
}

void WgtTree::refresh() {
    const auto selected = selection();
    if (tree.refresh(error)) {
        measure();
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
        measure();
        left = 0;
        select(0);
    } else if (index >= 0 && index < count()) {
        if (tree.rows()[index].folder) {
            tree.toggle(index, error);
            measure();
            select(index);
        } else {
            select(index);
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

ExRect WgtTree::thumb(int axis) const noexcept {
    const bool horizontal = axis == Horizontal;
    const int track = horizontal ? viewWidth() : viewHeight();
    const int visible = horizontal ? viewWidth() : page();
    const int total = horizontal ? contentWidth : count();
    if (track <= px(24) || total <= visible) return ExRect(0);
    const int length = std::max(px(24), static_cast<int>(double(track) * visible / total));
    const int position = horizontal ? left : first;
    const int start = static_cast<int>(std::round(double(position) * (track - length) / (total - visible)));
    const int thickness = px(6);
    const int inset = (gutter() - thickness) / 2;
    if (horizontal) return ExRect(start, area.h - gutter() + inset, length, thickness);
    return ExRect(viewWidth() + inset, treeRowHeight() + start, thickness, length);
}

int WgtTree::hit(const ExPoint& point) const noexcept {
    if (!area.contain(point)) return -1;
    const int x = point.x - area.x, y = point.y - area.y;
    if (y < treeRowHeight()) {
        const int offset = x - actionsLeft(area.w);
        return offset >= 0 && offset < 3 * actionWidth() ? GoHome - offset / actionWidth() : -1;
    }
    if (horizontalLimit() && y >= area.h - gutter()) return x < viewWidth() ? Horizontal : -1;
    if (y >= treeRowHeight() + viewHeight()) return -1;
    if (x >= viewWidth() && thumb(Vertical).h) return Vertical;
    const int index = first + (y - treeRowHeight()) / treeRowHeight();
    return index < count() ? index : -1;
}

uint32 WgtTree::onInput(ExWidget*, ExCbInfo* info) {
    if (!info->exmsg) return Ex_Continue;
    const auto point = info->exmsg->pt;
    const int index = hit(point);
    const int x = point.x - area.x, y = point.y - area.y;
    if (info->type == Ex_CbButPress) {
        getWindow()->giveFocus(this);
        dragOffset = -1;
        pressed = index;
        if (index == Horizontal || index == Vertical) {
            const auto bar = thumb(index);
            const bool horizontal = index == Horizontal;
            const int delta = horizontal ? x - bar.x : y - bar.y;
            if (delta < 0 || delta >= (horizontal ? bar.w : bar.h)) {
                const int step = delta < 0 ? -1 : 1;
                if (horizontal) scrollTo(Horizontal, left + step * viewWidth());
                else scroll(step * page());
            } else {
                dragOffset = delta;
                getWindow()->setCapture(this);
                damage();
            }
        }
    } else if (info->type == Ex_CbButRelease) {
        if (dragOffset >= 0) {
            getWindow()->setCapture(nullptr);
            hover = index;
            dragOffset = -1;
            damage();
        }
    } else if (info->type == Ex_CbActivate) {
        if (index == pressed && index != Horizontal && index != Vertical) activate(index);
        pressed = -1;
    } else if (info->type == Ex_CbPtrMove && dragOffset >= 0 && getWindow()->getCapture() == this) {
        const bool horizontal = pressed == Horizontal;
        const auto bar = thumb(pressed);
        const int travel = horizontal ? viewWidth() - bar.w : viewHeight() - bar.h;
        if (travel > 0) {
            const int pos = (horizontal ? x : y - treeRowHeight()) - dragOffset;
            const double ratio = std::clamp(double(pos) / travel, 0., 1.);
            const int limit = horizontal ? horizontalLimit() : count() - page();
            scrollTo(pressed, static_cast<int>(std::round(ratio * limit)));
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

    // Clip rows as a single viewport. The header, selection and scrollbars stay fixed.
    cairo_save(gl);
    cairo_rectangle(gl, 0, treeRowHeight(), viewWidth(), viewHeight());
    cairo_clip(gl);
    const int height = treeRowHeight();
    for (int i = first; i < count() && i <= first + page(); ++i) {
        const auto& row = tree.rows()[i];
        const int top = treeRowHeight() + (i - first) * height;
        const int middle = top + height / 2;
        const bool selected = i == current;
        if (selected || i == hover) {
            Ui::box(gl, 0, top, viewWidth(), height, 0, selected ? 0x28423f : 0x2d333c);
            if (selected) Ui::box(gl, 0, top, px(3), height, 0, Ui::Accent);
        }
        const int x = indent(row.depth) - left;
        for (int guide = indent(0) - left; guide < x && guide < viewWidth(); guide += Ui::font()) {
            if (guide >= 0) Ui::box(gl, guide, top, 1, height, 0, 0x373d46);
        }
        drawIcon(gl, row, x, top);
        const int label = x + labelOffset();
        Ui::label(gl, row.name, label, middle, contentWidth - left - label,
                  selected ? Ui::Accent : Ui::Ink, selected);
    }
    cairo_restore(gl);

    if (!error.empty()) {
        Ui::label(gl, error, px(6), treeRowHeight() + viewHeight() + height / 2, r.w - px(12), 0xffaaa2);
    }
    if (horizontalLimit()) Ui::box(gl, 0, r.h - gutter(), r.w, gutter(), 0, Ui::Workspace);
    for (const int axis : {Vertical, Horizontal}) {
        const auto bar = thumb(axis);
        if (!bar.w) continue;
        const bool dragging = dragOffset >= 0 && pressed == axis && getWindow()->getCapture() == this;
        const unsigned color = dragging ? Ui::Accent : hover == axis ? Ui::Muted : 0x535d69;
        Ui::box(gl, bar.x, bar.y, bar.w, bar.h, px(3), color);
    }
}
