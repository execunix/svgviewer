/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "wgtsvg.h"
#include "res.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace {

using Drawing::Kind;
using Drawing::Point;
using Drawing::Shape;

constexpr unsigned Blue = 0x1678d1;
constexpr double Radians = 3.141592653589793 / 180.;
constexpr int Rotate = 8;

// The drag stays in document coordinates. Only the outline and grab targets
// use device pixels so the handles remain usable at every zoom level.
struct View {
    Point origin;
    double scale;
    Point map(Point p) const {
        return {origin.x + p.x * scale, origin.y + p.y * scale};
    }
    EditBox box(EditBox b) const {
        const auto p = map({b.x, b.y});
        return {p.x, p.y, b.w * scale, b.h * scale};
    }
};

EditBox between(Point a, Point b) {
    return {std::min(a.x, b.x), std::min(a.y, b.y), std::abs(b.x - a.x), std::abs(b.y - a.y)};
}

Point center(EditBox b) {
    return {b.x + b.w / 2, b.y + b.h / 2};
}

std::array<Point, 9> handles(EditBox b) {
    const auto c = center(b);
    const double dx = std::max(12., b.w / 2), dy = std::max(12., b.h / 2);
    const double l = c.x - dx, r = c.x + dx, t = c.y - dy, bottom = c.y + dy;
    return {{{l, t}, {c.x, t}, {r, t}, {r, c.y}, {r, bottom}, {c.x, bottom}, {l, bottom}, {l, c.y},
             {c.x, t >= 28 ? t - 22 : bottom + 22}}};
}

void segment(Ui::Context& gc, Point a, Point b) {
#if CONF_CAIRO
    cairo_move_to(gc, a.x, a.y);
    cairo_line_to(gc, b.x, b.y);
    cairo_stroke(gc);
#else
    gc.moveTo(a.x, a.y);
    gc.lineTo(b.x, b.y);
    gc.stroke();
#endif
}

void cubic(Ui::Context& gc, Point from, Point a, Point b, Point end) {
#if CONF_CAIRO
    cairo_move_to(gc, from.x, from.y);
    cairo_curve_to(gc, a.x, a.y, b.x, b.y, end.x, end.y);
    cairo_stroke(gc);
#else
    gc.moveTo(from.x, from.y);
    gc.curveTo(a.x, a.y, b.x, b.y, end.x, end.y);
    gc.stroke();
#endif
}

void handle(Ui::Context& gc, Point p, bool round = false) {
    const double x = std::round(p.x), y = std::round(p.y);
    const int r = round ? 5 : 4;
    Ui::box(gc, x - r, y - r, 2 * r, 2 * r, round ? r : 1, Blue);
    Ui::box(gc, x - r + 1, y - r + 1, 2 * r - 2, 2 * r - 2, round ? r - 1 : 0, 0xffffff);
}

void frame(Ui::Context& gc, EditBox box, bool marquee) {
    const double x = std::round(box.x) + .5, y = std::round(box.y) + .5;
    const double w = std::round(box.w), h = std::round(box.h);
#if CONF_CAIRO
    cairo_rectangle(gc, x, y, w, h);
#else
    gc.rectangle(x, y, w, h);
#endif
    if (marquee) {
        Ui::color(gc, Blue, .12);
#if CONF_CAIRO
        cairo_fill_preserve(gc);
#else
        gc.fillPreserve();
#endif
    }
    Ui::color(gc, 0xffffff, .7);
#if CONF_CAIRO
    cairo_set_line_width(gc, 3);
    cairo_stroke_preserve(gc);
#else
    gc.setLineWidth(3);
    gc.strokePreserve();
#endif
    Ui::color(gc, Blue);
#if CONF_CAIRO
    cairo_set_line_width(gc, 1);
    cairo_stroke(gc);
#else
    gc.setLineWidth(1);
    gc.stroke();
#endif
}

Point node(const Drawing::PathCommand& c, int part) {
    return part == 1 ? c.control1 : part == 2 ? c.control2 : c.end;
}

// Flush each segment separately. Even a single editable path may exceed
// the fixed EXGL path buffer, and a cubic can emit twelve vertices.
template<class Map>
void trace(Ui::Context& gc, const Shape& s, Map map, bool controls) {
    Point previous{}, first{};
    for (size_t i = 0; i < s.path.size(); ++i) {
        const char type = s.path[i].type;
        const auto end = type == 'Z' ? first : map(i, 0);
        if (type == 'M') first = end;
        else if (type == 'C') {
            const auto a = map(i, 1), b = map(i, 2);
            if (controls) {
                Ui::color(gc, 0x637b96);
                segment(gc, previous, a);
                segment(gc, b, end);
                handle(gc, a, true);
                handle(gc, b, true);
            }
            Ui::color(gc, Blue);
            cubic(gc, previous, a, b, end);
        } else {
            Ui::color(gc, Blue);
            segment(gc, previous, end);
        }
        previous = end;
    }
    if (controls) {
        for (size_t i = 0; i < s.path.size(); ++i)
            if (s.path[i].type != 'Z') handle(gc, map(i, 0));
    }
}

void ellipse(Ui::Context& gc, EditBox b) {
    if (!b.w || !b.h) return;
    const auto c = center(b);
    // Stroke after restoring the transform so the outline stays one pixel wide.
#if CONF_CAIRO
    cairo_save(gc);
    cairo_translate(gc, c.x, c.y);
    cairo_scale(gc, b.w / 2, b.h / 2);
    cairo_arc(gc, 0, 0, 1, 0, 360 * Radians);
    cairo_close_path(gc);
    cairo_restore(gc);
    cairo_stroke(gc);
#else
    gc.save();
    gc.translate(c.x, c.y);
    gc.scale(b.w / 2, b.h / 2);
    gc.arc(0, 0, 1, 0, 360 * Radians);
    gc.closePath();
    gc.restore();
    gc.stroke();
#endif
}

} // namespace

void WgtSvg::stopDrag() {
    if (drag.action == Gesture::Idle) return;
    drag = {};
    auto* window = getWindow();
    if (window && window->getCapture() == this) window->setCapture(nullptr);
    damage();
}

void WgtSvg::notify() {
    damage();
    if (onEdited) onEdited();
}

void WgtSvg::refresh() {
    stopDrag();
    changed();
}

void WgtSvg::setEditing(bool enabled) {
    stopDrag();
    space = false;
    page->editing = enabled && page->doc.valid();
    page->tool = EditTool::Select;
    damage();
}

void WgtSvg::setTool(EditTool tool) {
    if (!editing()) return;
    stopDrag();
    page->tool = tool;
    notify();
}

bool WgtSvg::cancelEdit() {
    if (drag.action != Gesture::Idle) {
        stopDrag();
        return true;
    }
    if (!editing()) return false;
    if (tool() == EditTool::Select && page->editor.selection().empty()) return false;
    page->editor.clear();
    setTool(EditTool::Select);
    return true;
}

const Shape* WgtSvg::nodeShape() const {
    const auto& ed = page->editor;
    if (tool() != EditTool::Nodes || ed.selection().size() != 1) return nullptr;
    const auto& shape = ed.drawing().shapes[ed.selection().front()];
    return shape.editablePath && !shape.path.empty() ? &shape : nullptr;
}

void WgtSvg::beginEdit(const ExMsg& msg) {
    auto& ed = page->editor;
    const auto& shapes = ed.drawing().shapes;
    const auto p = toDocument(msg.pt);
    const bool twice = msg.message == WM_LBUTTONDBLCLK;
    drag.from = drag.to = p;
    drag.additive = (msg.wParam & (Ex_PtrModShift | Ex_PtrModCtrl)) != 0;
    if (tool() != EditTool::Select && tool() != EditTool::Nodes) {
        drag.action = Gesture::Create;
        return;
    }
    if (const auto* s = nodeShape()) {
        double nearest = 6.;
        for (size_t i = 0; i < s->path.size(); ++i) {
            const auto& c = s->path[i];
            if (c.type == 'Z') continue;
            for (int part = 0; part <= (c.type == 'C' ? 2 : 0); ++part) {
                const Point v = node(c, part);
                const double dist = std::hypot(p.x - v.x, p.y - v.y) * scale();
                if (dist < nearest) {
                    drag.action = Gesture::Node;
                    drag.command = i;
                    drag.part = part;
                    nearest = dist;
                }
            }
        }
        if (drag.action == Gesture::Node) return;
    } else if (!twice && !drag.additive && !ed.selection().empty()) {
        drag.bounds = ed.bounds();
        const View view{origin(), scale()};
        const auto points = handles(view.box(drag.bounds));
        for (int i = 0; i <= Rotate; ++i) {
            if (std::abs(msg.pt.x - area.x - points[i].x) <= 5 &&
                std::abs(msg.pt.y - area.y - points[i].y) <= 5) {
                drag.action = i == Rotate ? Gesture::Rotate : Gesture::Resize;
                drag.handle = i;
                return;
            }
        }
    }

    // Test the topmost painted object first, including holes in compound paths.
    if (p.x >= 0 && p.y >= 0 && p.x <= page->doc.width() && p.y <= page->doc.height()) {
        for (size_t i = shapes.size(); i-- > 0;) {
            if (!Drawing::hitTest(shapes[i], p, scale())) continue;
            // Shift toggles whole groups. Ctrl toggles individual children
            // so they can be aligned without first dismantling the group.
            const bool deep = (msg.wParam & Ex_PtrModCtrl) || (!drag.additive && twice) ||
                              tool() == EditTool::Nodes;
            const bool label = twice && !drag.additive && shapes[i].kind == Kind::Text;
            if (drag.additive || deep || !ed.selected(i)) {
                ed.select(i, drag.additive, deep);
                notify();
            }
            if (!label && ed.selected(i)) {
                drag.action = Gesture::Move;
                drag.bounds = ed.bounds();
            }
            if (label && onEditText) onEditText();
            return;
        }
    }
    drag.action = Gesture::Marquee;
}

EditBox WgtSvg::previewBox() const {
    const double dx = drag.to.x - drag.from.x, dy = drag.to.y - drag.from.y;
    const auto b = drag.bounds;
    if (drag.action == Gesture::Move) return {b.x + dx, b.y + dy, b.w, b.h};
    if (drag.action != Gesture::Resize) return b;

    // Anchor the opposite edge and prevent the dragged edge from crossing it.
    const int i = drag.handle;
    const double minimum = 1 / scale();
    double l = b.x, t = b.y, r = l + b.w, bottom = t + b.h;
    if (i == 0 || i >= 6) l = std::min(r - minimum, l + dx);
    if (i >= 2 && i <= 4) r = std::max(l + minimum, r + dx);
    if (i <= 2) t = std::min(bottom - minimum, t + dy);
    if (i >= 4 && i <= 6) bottom = std::max(t + minimum, bottom + dy);
    return {l, t, r - l, bottom - t};
}

double WgtSvg::rotation() const {
    const auto c = center(drag.bounds);
    const auto angle = [&](Point p) { return std::atan2(p.y - c.y, p.x - c.x); };
    return std::remainder((angle(drag.to) - angle(drag.from)) / Radians, 360.);
}

void WgtSvg::endEdit() {
    // Previews never touch the source. A completed drag creates one undo step.
    auto& ed = page->editor;
    const double dx = drag.to.x - drag.from.x, dy = drag.to.y - drag.from.y;
    bool text = false;
    if (drag.action == Gesture::Marquee) {
        if (drag.moved) ed.selectIn(between(drag.from, drag.to), drag.additive);
        else if (!drag.additive) ed.clear();
    } else if (drag.action == Gesture::Create && (drag.moved || tool() == EditTool::Text)) {
        if (ed.create(tool(), drag.from, drag.to)) {
            text = tool() == EditTool::Text;
            page->tool = tool() == EditTool::Path ? EditTool::Nodes : EditTool::Select;
        }
        changed();
    } else if (drag.moved) {
        switch (drag.action) {
        case Gesture::Move: ed.move(dx, dy); break;
        case Gesture::Resize: ed.resize(previewBox()); break;
        case Gesture::Rotate: ed.rotate(rotation()); break;
        case Gesture::Node:
            if (const auto* s = nodeShape()) {
                const auto p = node(s->path[drag.command], drag.part);
                ed.setPoint(drag.command, drag.part, {p.x + dx, p.y + dy});
            }
            break;
        default: break;
        }
        changed();
    } else {
        stopDrag();
        return;
    }
    stopDrag();
    notify();
    if (text && onEditText) onEditText();
}

void WgtSvg::drawEdit(Ui::Context& gc) const {
    const View view{origin(), scale()};
#if CONF_CAIRO
    cairo_set_line_width(gc, 1);
#else
    gc.setLineWidth(1);
#endif
    Ui::color(gc, Blue);
    if (drag.moved && (drag.action == Gesture::Create || drag.action == Gesture::Marquee)) {
        const auto a = view.map(drag.from), b = view.map(drag.to);
        const auto box = between(a, b);
        if (drag.action == Gesture::Marquee) frame(gc, box, true);
        else if (tool() == EditTool::Line) segment(gc, a, b);
        else if (tool() == EditTool::Ellipse) ellipse(gc, box);
        else if (tool() == EditTool::Path) {
            const double step = (b.x - a.x) / 3;
            cubic(gc, a, {a.x + step, a.y}, {b.x - step, b.y}, b);
        } else frame(gc, box, false);
        return;
    }
    const auto& ed = page->editor;
    if (ed.selection().empty()) return;
    if (const auto* s = nodeShape()) {
        const auto map = [&](size_t i, int part) {
            auto p = node(s->path[i], part);
            if (drag.moved && (drag.action == Gesture::Move ||
                (drag.action == Gesture::Node && i == drag.command && part == drag.part))) {
                p.x += drag.to.x - drag.from.x;
                p.y += drag.to.y - drag.from.y;
            }
            return view.map(p);
        };
        trace(gc, *s, map, true);
        return;
    }

    const EditBox b = view.box(drag.moved ? previewBox() : ed.bounds());
    if (drag.moved && drag.action == Gesture::Rotate) {
        const auto c = center(b);
        const double angle = rotation() * Radians;
#if CONF_CAIRO
        cairo_translate(gc, c.x, c.y);
        cairo_rotate(gc, angle);
        cairo_translate(gc, -c.x, -c.y);
#else
        gc.translate(c.x, c.y);
        gc.rotate(angle);
        gc.translate(-c.x, -c.y);
#endif
    }
    if (drag.moved) {
        // Keep the cached page intact while dragging. Wireframes follow the
        // transformation even for sparse groups and nonrectangular objects.
        const auto& from = drag.bounds;
        const double sx = from.w ? b.w / from.w : view.scale;
        const double sy = from.h ? b.h / from.h : view.scale;
        const auto map = [&](Point p) -> Point {
            return {b.x + (p.x - from.x) * sx, b.y + (p.y - from.y) * sy};
        };
        for (const auto index : ed.selection()) {
            const auto& s = ed.drawing().shapes[index];
            if (!s.path.empty()) {
                trace(gc, s, [&](size_t i, int part) { return map(node(s.path[i], part)); }, false);
            } else {
                const auto r = ed.bounds(index);
                const auto p = map({r.x, r.y});
                if (s.kind == Kind::Ellipse) ellipse(gc, {p.x, p.y, r.w * sx, r.h * sy});
                else if (ed.selection().size() > 1) {
#if CONF_CAIRO
                    cairo_rectangle(gc, p.x, p.y, r.w * sx, r.h * sy);
                    cairo_stroke(gc);
#else
                    gc.rectangle(p.x, p.y, r.w * sx, r.h * sy);
                    gc.stroke();
#endif
                }
            }
        }
    }
    frame(gc, b, false);
    const auto points = handles(b);
    segment(gc, points[Rotate].y < b.y ? points[1] : points[5], points[Rotate]);
    for (int i = 0; i <= Rotate; ++i) handle(gc, points[i], i == Rotate);
}
