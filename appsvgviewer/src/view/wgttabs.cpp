/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "wgttabs.h"
#include "res.h"
#include <explat.h>
#include <algorithm>
#include <cstdlib>
#include <unordered_map>
#include <utility>

namespace {

constexpr int IndicatorHeight = 2;

int tabWidth() noexcept { return Ui::px(184); }
int arrowWidth() noexcept { return Ui::px(32); }
int closeInset() noexcept { return Ui::px(20); }

void drawHover(exgl_t* cr, int x, int halfWidth, int height, unsigned color) {
    Ui::box(cr, x - halfWidth, IndicatorHeight, 2 * halfWidth, height - 2 * IndicatorHeight, Ui::px(5), color);
}

void drawArrow(exgl_t* cr, int x, int height, int direction, bool enabled, bool hover) {
    exgl_save(cr);
    if (enabled && hover) drawHover(cr, x, Ui::px(13), height, 0x393f49);
    exgl_translate(cr, x, height / 2.);
    exgl_scale(cr, Ui::iconScale(), Ui::iconScale());
    Ui::color(cr, enabled ? Ui::Ink : 0x59616b);
    exgl_move_to(cr, -2 * direction, -4);
    exgl_line_to(cr, 3 * direction, 0);
    exgl_line_to(cr, -2 * direction, 4);
    exgl_stroke(cr);
    exgl_restore(cr);
}

} // namespace

bool WgtTabs::init(ExWindow* parent, std::function<void(int)> select, std::function<void(int)> close) {
    if (ExWidget::init(parent, "Tabs", nullptr)) return false;
    setFlags(Ex_Selectable);
    setOpaque(true);
    selectTab = std::move(select);
    closeTab = std::move(close);
    drawFunc = ExDrawFunc(this, &WgtTabs::onDraw);
    addListener(this, &WgtTabs::onInput, Ex_CbActivate);
    return true;
}

void WgtTabs::arrange(const ExRect& rect) {
    setArea(rect);
    reveal();
}

void WgtTabs::setTabs(const std::vector<std::string>& paths, int activeIndex) {
    labels.clear();
    std::unordered_map<std::string, int> counts;
    for (const auto& path : paths) {
        labels.push_back(exBaseName(path));
        ++counts[labels.back()];
    }
    for (size_t i = 0; i < paths.size(); ++i) {
        if (counts[labels[i]] > 1) labels[i] = exBaseName(exDirName(paths[i])) + "/" + labels[i];
    }
    active = activeIndex >= 0 && activeIndex < static_cast<int>(labels.size()) ? activeIndex : -1;
    reveal();
}

int WgtTabs::contentWidth() const noexcept {
    return static_cast<int>(labels.size()) * tabWidth();
}

int WgtTabs::page() const noexcept {
    return contentWidth() <= area.w ? area.w : std::max(0, area.w - 2 * arrowWidth());
}

int WgtTabs::limit() const noexcept {
    return std::max(0, contentWidth() - page());
}

void WgtTabs::reveal() {
    if (active >= 0) {
        const int left = active * tabWidth();
        firstPixel = std::clamp(firstPixel, left - std::max(0, page() - tabWidth()), left);
    }
    firstPixel = std::clamp(firstPixel, 0, limit());
    hover = pressed = {};
    damage();
}

void WgtTabs::scroll(int direction) {
    if (!direction) return;
    const int step = std::min(tabWidth(), page());
    firstPixel = std::clamp(firstPixel + (direction > 0 ? step : -step), 0, limit());
    if (hover.index >= 0) hover = {};
    pressed = {};
    damage();
}

WgtTabs::Target WgtTabs::hit(const ExPoint& point) const noexcept {
    if (!area.contain(point)) return {};
    const int x = point.x - area.x, y = point.y - area.y;
    if (x >= page()) return {x < page() + arrowWidth() ? Part::Previous : Part::Next};
    const int pixel = x + firstPixel;
    if (pixel >= contentWidth()) return {};
    const int dx = pixel % tabWidth() - (tabWidth() - closeInset());
    const bool close = std::abs(dx) <= Ui::px(12) && std::abs(y - area.h / 2) <= Ui::px(12);
    return {close ? Part::Close : Part::Tab, pixel / tabWidth()};
}

uint32 WgtTabs::onInput(ExWidget*, ExCbInfo* info) {
    if (!info->exmsg) return Ex_Continue;
    const auto target = info->type == Ex_CbPtrLeave ? Target{} : hit(info->exmsg->pt);
    if (info->type == Ex_CbButPress) {
        pressed = target;
    } else if (info->type == Ex_CbActivate) {
        // A drag from a tab onto its close icon must not close the document.
        if (!(std::exchange(pressed, Target{}) == target)) return Ex_Continue;
        switch (target.part) {
        case Part::Previous: scroll(-1); break;
        case Part::Next: scroll(1); break;
        case Part::Tab:
            if (selectTab) selectTab(target.index);
            break;
        case Part::Close:
            if (closeTab) closeTab(target.index);
            break;
        default: break;
        }
    } else if (info->type == Ex_CbPtrMove || info->type == Ex_CbPtrEnter || info->type == Ex_CbPtrLeave) {
        if (!(hover == target)) {
            hover = target;
            damage();
        }
    }
    return Ex_Continue;
}

void WgtTabs::onDraw(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage) {
    Exgl gl(canvas, damage);
    const auto rect = widget->calcRect();
    const int center = rect.h / 2, width = page();
    exgl_translate(gl, rect.x, rect.y);
    Ui::box(gl, 0, 0, rect.w, rect.h, 0, 0x20242b);
    Ui::box(gl, 0, rect.h - 1, rect.w, 1, 0, Ui::Edge);
    exgl_set_line_width(gl, 1.3);
    exgl_set_line_cap(gl, EXGL_LINE_CAP_ROUND);
    exgl_set_line_join(gl, EXGL_LINE_JOIN_ROUND);

    exgl_save(gl);
    exgl_rectangle(gl, 0, 0, width, rect.h);
    exgl_clip(gl);
    for (int i = firstPixel / tabWidth(); i < static_cast<int>(labels.size()); ++i) {
        const int x = i * tabWidth() - firstPixel;
        if (x >= width) break;
        const bool selected = i == active;
        const bool over = hover.index == i;
        const int cross = x + tabWidth() - closeInset();
        if (selected || over) Ui::box(gl, x, 0, tabWidth(), rect.h - 1, 0, selected ? 0x2c323b : Ui::Panel);
        Ui::box(gl, x + tabWidth() - 1, 0, 1, rect.h, 0, Ui::Edge);
        if (selected) Ui::box(gl, x, rect.h - IndicatorHeight, tabWidth() - 1, IndicatorHeight, 0, Ui::Accent);
        const unsigned ink = selected || over ? Ui::Ink : Ui::Muted;
        Ui::label(gl, labels[i], x + Ui::px(15), center, tabWidth() - Ui::px(51), ink, selected);
        exgl_save(gl);
        if (over && hover.part == Part::Close)
            drawHover(gl, cross, Ui::px(11), rect.h, 0x464e59);
        exgl_translate(gl, cross, rect.h / 2.);
        exgl_scale(gl, Ui::iconScale(), Ui::iconScale());
        Ui::color(gl, ink);
        exgl_move_to(gl, -4, -4);
        exgl_line_to(gl, 4, 4);
        exgl_move_to(gl, 4, -4);
        exgl_line_to(gl, -4, 4);
        exgl_stroke(gl);
        exgl_restore(gl);
    }
    exgl_restore(gl);

    if (width < rect.w) {
        Ui::box(gl, width, 0, 1, rect.h, 0, Ui::Edge);
        const int x = width + arrowWidth() / 2;
        drawArrow(gl, x, rect.h, -1, firstPixel > 0, hover.part == Part::Previous);
        drawArrow(gl, x + arrowWidth(), rect.h, 1, firstPixel < limit(), hover.part == Part::Next);
    }
}
