/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "wgttabs.h"
#include "res.h"
#include <explat.h>
#include <algorithm>
#include <cstdlib>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace {

constexpr int IndicatorHeight = 2;

int tabWidth() noexcept { return Ui::px(184); }
int arrowWidth() noexcept { return Ui::px(32); }
int closeInset() noexcept { return Ui::px(20); }

void drawHover(Ui::Context& gc, int x, int halfWidth, int height, unsigned color) {
    Ui::box(gc, x - halfWidth, IndicatorHeight, 2 * halfWidth, height - 2 * IndicatorHeight, Ui::px(5), color);
}

void drawArrow(Ui::Context& gc, int x, int height, int direction, bool enabled, bool hover) {
    if (enabled && hover) drawHover(gc, x, Ui::px(13), height, 0x393f49);
    Ui::color(gc, enabled ? Ui::Ink : 0x59616b);
#if CONF_CAIRO
    cairo_save(gc);
    cairo_translate(gc, x, height / 2.);
    cairo_scale(gc, Ui::iconScale(), Ui::iconScale());
    cairo_move_to(gc, -2 * direction, -4);
    cairo_line_to(gc, 3 * direction, 0);
    cairo_line_to(gc, -2 * direction, 4);
    cairo_stroke(gc);
    cairo_restore(gc);
#else
    gc.save();
    gc.translate(x, height / 2.);
    gc.scale(Ui::iconScale(), Ui::iconScale());
    gc.moveTo(-2 * direction, -4);
    gc.lineTo(3 * direction, 0);
    gc.lineTo(-2 * direction, 4);
    gc.stroke();
    gc.restore();
#endif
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
    std::unordered_map<std::string_view, int> counts;
    for (const auto& path : paths) {
        const auto name = ExPath::baseName(path);
        labels.emplace_back(name);
        ++counts[name];
    }
    for (size_t i = 0; i < paths.size(); ++i) {
        if (counts.at(labels[i]) > 1) {
            const auto parent = ExPath::baseName(ExPath::dirName(paths[i]));
            labels[i] = std::string(parent) + "/" + labels[i];
        }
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
        const auto rect = widget->calcRect();
        const int center = rect.h / 2, width = page();
#if CONF_CAIRO
        cairo_translate(gc, rect.x, rect.y);
        cairo_set_line_width(gc, 1.3);
        cairo_set_line_cap(gc, CAIRO_LINE_CAP_ROUND);
        cairo_set_line_join(gc, CAIRO_LINE_JOIN_ROUND);
#else
        gc.translate(rect.x, rect.y);
        gc.setLineWidth(1.3);
        gc.setLineCap(ExglLineCap::Round);
        gc.setLineJoin(ExglLineJoin::Round);
#endif
        Ui::box(gc, 0, 0, rect.w, rect.h, 0, 0x20242b);
        Ui::box(gc, 0, rect.h - 1, rect.w, 1, 0, Ui::Edge);

        if (width < rect.w) {
            Ui::box(gc, width, 0, 1, rect.h, 0, Ui::Edge);
            const int x = width + arrowWidth() / 2;
            drawArrow(gc, x, rect.h, -1, firstPixel > 0, hover.part == Part::Previous);
            drawArrow(gc, x + arrowWidth(), rect.h, 1, firstPixel < limit(), hover.part == Part::Next);
        }

#if CONF_CAIRO
        cairo_rectangle(gc, 0, 0, width, rect.h);
        cairo_clip(gc);
#else
        gc.rectangle(0, 0, width, rect.h);
        gc.clip();
#endif
        for (int i = firstPixel / tabWidth(); i < static_cast<int>(labels.size()); ++i) {
            const int x = i * tabWidth() - firstPixel;
            if (x >= width) break;
            const bool selected = i == active;
            const bool over = hover.index == i;
            const int cross = x + tabWidth() - closeInset();
            if (selected || over) Ui::box(gc, x, 0, tabWidth(), rect.h - 1, 0, selected ? 0x2c323b : Ui::Panel);
            Ui::box(gc, x + tabWidth() - 1, 0, 1, rect.h, 0, Ui::Edge);
            if (selected) Ui::box(gc, x, rect.h - IndicatorHeight, tabWidth() - 1, IndicatorHeight, 0, Ui::Accent);
            const unsigned ink = selected || over ? Ui::Ink : Ui::Muted;
            Ui::label(gc, labels[i], x + Ui::px(15), center, tabWidth() - Ui::px(51), ink, selected);
            if (over && hover.part == Part::Close)
                drawHover(gc, cross, Ui::px(11), rect.h, 0x464e59);
            Ui::color(gc, ink);
#if CONF_CAIRO
            cairo_save(gc);
            cairo_translate(gc, cross, rect.h / 2.);
            cairo_scale(gc, Ui::iconScale(), Ui::iconScale());
            cairo_move_to(gc, -4, -4);
            cairo_line_to(gc, 4, 4);
            cairo_move_to(gc, 4, -4);
            cairo_line_to(gc, -4, 4);
            cairo_stroke(gc);
            cairo_restore(gc);
#else
            gc.save();
            gc.translate(cross, rect.h / 2.);
            gc.scale(Ui::iconScale(), Ui::iconScale());
            gc.moveTo(-4, -4);
            gc.lineTo(4, 4);
            gc.moveTo(4, -4);
            gc.lineTo(-4, 4);
            gc.stroke();
            gc.restore();
#endif
        }
    } catch (...) {
        gc.restoreDraw();
        throw;
    }
    gc.restoreDraw();
}
