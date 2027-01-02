/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "svgdoc.h"
#include <exgl.h>
#include <exux2.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <string_view>

namespace {

using Drawing::Kind;
using Drawing::Point;
using Drawing::Shape;

struct Color {
    double r, g, b, a;
    Color(std::string_view hex, double opacity) {
        unsigned value = 0;
        if (!hex.empty()) std::from_chars(hex.data(), hex.data() + hex.size(), value, 16);
        r = ((value >> 16) & 255) / 255.;
        g = ((value >> 8) & 255) / 255.;
        b = (value & 255) / 255.;
        a = opacity;
    }
    void set(ExglCtx* gc) const { gc->setSourceRgba(r, g, b, a); }
};

struct View {
    double sx, sy, x, y;
    Point map(Point p) const { return {p.x * sx + x, p.y * sy + y}; }
};

struct Paint {
    uint32 solid;
    std::array<uint32, 256> ramp;
    double dx = 0, dy = 0, bias = 0;
    Point center{};
    bool radial = false;

    Paint(const Shape& s, View v) {
        Color c(s.fill, s.fillOpacity);
        // Quantize after premultiplication so RGB stays within alpha, even at gradient stops.
        solid = exglArgb(c.r, c.g, c.b, c.a);
        if (s.gradient.empty() || !s.w || !s.h) return;
        // Project in the gradient's unit box before stretching to device space.
        const auto a = s.gradientStart, b = s.gradientEnd;
        const auto origin = v.map({s.x + s.w * a.x, s.y + s.h * a.y});
        if (s.radial) {
            if (b.x <= 0 || b.y <= 0) return;
            radial = true;
            center = origin;
            dx = 255 / (b.x * s.w * v.sx);
            dy = 255 / (b.y * s.h * v.sy);
        } else {
            const double u = b.x - a.x, w = b.y - a.y;
            const double square = u * u + w * w;
            if (square == 0) return;
            dx = 255 * u / (s.w * v.sx * square);
            dy = 255 * w / (s.h * v.sy * square);
            bias = (.5 - origin.x) * dx + (.5 - origin.y) * dy + .5;
        }
        if (!std::isfinite(dx) || !std::isfinite(dy) || !std::isfinite(bias)) {
            dx = dy = 0;
            return;
        }
        size_t j = 0;
        for (size_t i = 0; i < ramp.size(); ++i) {
            const double pos = i / 255.;
            while (j + 1 < s.gradient.size() && s.gradient[j + 1].offset <= pos) ++j;
            const auto& from = s.gradient[j];
            const auto& to = s.gradient[std::min(j + 1, s.gradient.size() - 1)];
            const double t = to.offset > from.offset ?
                std::clamp((pos - from.offset) / (to.offset - from.offset), 0., 1.) : 0.;
            Color a(from.color, from.opacity), b(to.color, to.opacity);
            ramp[i] = exglArgb(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t,
                               a.b + (b.b - a.b) * t, (a.a + (b.a - a.a) * t) * s.fillOpacity);
        }
    }
    uint32 at(int x, int y) const {
        if (!dx && !dy) return solid;
        const double index = radial ? std::hypot((x + .5 - center.x) * dx, (y + .5 - center.y) * dy) + .5 :
                                      dx * x + dy * y + bias;
        return ramp[static_cast<unsigned>(std::min(255., std::max(0., index)))];
    }
};

// Flatten curves at the current zoom. EXGL's fixed path buffer fits UI icons,
// while a single SVG outline can contain thousands of segments and holes.
struct Vertex : Point {
    bool start;
};
using Outline = std::vector<Vertex>;

Point midpoint(Point a, Point b) { return {(a.x + b.x) / 2, (a.y + b.y) / 2}; }

void cubic(Outline& path, Point a, Point b, Point c, Point d, unsigned depth = 0) {
    const auto flat = [](double a, double b, double c) { return std::abs(a - 2 * b + c) < .35; };
    if (depth == 10 || path.size() > 500000 ||
        (flat(a.x, b.x, c.x) && flat(a.y, b.y, c.y) && flat(b.x, c.x, d.x) && flat(b.y, c.y, d.y))) {
        path.push_back({d, false});
        return;
    }
    const auto ab = midpoint(a, b), bc = midpoint(b, c), cd = midpoint(c, d);
    const auto p = midpoint(ab, bc), q = midpoint(bc, cd), m = midpoint(p, q);
    cubic(path, a, ab, p, m, depth + 1);
    cubic(path, m, q, cd, d, depth + 1);
}

void outline(Outline& path, const Shape& s, View v) {
    path.clear();
    if (!s.path.empty()) {
        for (const auto& cmd : s.path) {
            const auto end = v.map(cmd.end);
            if (cmd.type == 'C' && !path.empty())
                cubic(path, path.back(), v.map(cmd.control1), v.map(cmd.control2), end);
            else path.push_back({end, cmd.type == 'M'});
        }
        return;
    }
    const auto p = v.map({s.x, s.y}), q = v.map({s.x + s.w, s.y + s.h});
    const double rx = s.kind == Kind::Ellipse ? (q.x - p.x) / 2 : s.radius * v.sx;
    const double ry = s.kind == Kind::Ellipse ? (q.y - p.y) / 2 : s.radius * v.sy;
    if (rx > 0 && ry > 0) {
        constexpr double quarter = 1.5707963267948966;
        const int steps = int(std::clamp(std::ceil(1.5 * std::sqrt(std::max(rx, ry))), 4., 512.));
        for (int i = 0; i < 4; ++i) {
            const double cx = i == 0 || i == 3 ? q.x - rx : p.x + rx;
            const double cy = i < 2 ? q.y - ry : p.y + ry;
            for (int j = 0; j <= steps; ++j) {
                const double angle = quarter * (i + double(j) / steps);
                path.push_back({{cx + rx * std::cos(angle), cy + ry * std::sin(angle)}, path.empty()});
            }
        }
    } else {
        path = {{p, true}, {{q.x, p.y}, false}, {q, false}, {{p.x, q.y}, false}};
    }
    path.push_back({path.front(), false});
}

// Scan all contours together so overlapping subpaths and holes obey the fill
// rule. Intersect only active edges and accumulate four samples per pixel row.
class Raster {
    struct Edge { double x, y, bottom, slope; int winding; };
    struct Hit { double x; int winding; };
    std::vector<Edge> edges, active;
    std::vector<Hit> hits;
    std::vector<double> coverage;
    uint8* pixels;
    int stride;
    double left, top, right, bottom;

public:
    explicit Raster(ExglCtx* gc) {
        auto* target = gc->getTarget();
        pixels = target->bits;
        stride = target->bpl;
        gc->clipExtents(left, top, right, bottom);
    }

    void fill(const Outline& path, const Paint& paint, bool evenOdd) {
        edges.clear();
        double x0 = right, y0 = bottom, x1 = left, y1 = top;
        size_t start = 0;
        for (size_t i = 0; i < path.size(); ++i) {
            if (path[i].start) start = i;
            Point a = path[i], b = path[i + 1 == path.size() || path[i + 1].start ? start : i + 1];
            if (a.y == b.y) continue;
            const int sign = a.y < b.y ? 1 : -1;
            if (sign < 0) std::swap(a, b);
            if (a.y >= bottom || b.y <= top) continue;
            edges.push_back({a.x, a.y, b.y, (b.x - a.x) / (b.y - a.y), sign});
            x0 = std::min({x0, a.x, b.x});
            x1 = std::max({x1, a.x, b.x});
            y0 = std::min(y0, a.y);
            y1 = std::max(y1, b.y);
        }
        const int l = int(std::max(left, std::floor(x0))), r = int(std::min(right, std::ceil(x1)));
        if (l >= r || edges.empty()) return;
        std::sort(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) { return a.y < b.y; });
        size_t next = 0;
        active.clear();
        coverage.resize(r - l);
        for (int y = int(std::max(top, std::floor(y0))); y < std::min(bottom, y1); ++y) {
            std::fill(coverage.begin(), coverage.end(), 0.);
            for (int k = 0; k < 4; ++k) {
                const double scan = y + (k + .5) / 4;
                while (next < edges.size() && edges[next].y <= scan) active.push_back(edges[next++]);
                active.erase(std::remove_if(active.begin(), active.end(),
                    [scan](const Edge& e) { return scan >= e.bottom; }), active.end());
                hits.clear();
                for (const auto& e : active)
                    hits.push_back({e.x + (scan - e.y) * e.slope, e.winding});
                std::sort(hits.begin(), hits.end(), [](Hit a, Hit b) { return a.x < b.x; });
                int winding = 0;
                double prev = l;
                for (const auto& hit : hits) {
                    const double end = std::clamp(hit.x, double(l), double(r));
                    if (winding && prev < end) {
                        for (int x = int(prev); x < end; ++x)
                            coverage[x - l] += std::min(end, x + 1.) - std::max(prev, double(x));
                    }
                    winding = evenOdd ? winding ^ 1 : winding + hit.winding;
                    prev = end;
                }
            }
            auto* row = reinterpret_cast<uint32*>(pixels + y * stride);
            for (int x = l; x < r; ++x) {
                const auto alpha = static_cast<unsigned>(coverage[x - l] * (255. / 4) + .5);
                if (alpha) row[x] = exglOverPremultiplied(exglScale(paint.at(x, y), alpha), row[x]);
            }
        }
    }
};

void stroke(ExglCtx* gc, const Outline& path, const Shape& s, double scale) {
    Color(s.stroke, s.strokeOpacity).set(gc);
    const double width = s.strokeWidth * scale;
    gc->setLineWidth(std::min(4096., width));
    gc->setLineCap(s.roundCap ? ExglLineCap::Round : ExglLineCap::Butt);
    size_t dash = 0, segments = 0;
    double remaining = 0;
    Point prev{};
    for (const auto& p : path) {
        if (p.start) {
            if (gc->count >= ExglCtx::PathCapacity) gc->stroke();
            dash = 0;
            remaining = 0;
            gc->moveTo(p.x, p.y);
        } else if (s.dashArray.empty()) {
            if (gc->count >= ExglCtx::PathCapacity) {
                gc->stroke();
                gc->moveTo(prev.x, prev.y);
            }
            gc->lineTo(p.x, p.y);
        } else {
            const double dx = p.x - prev.x, dy = p.y - prev.y, len = std::hypot(dx, dy);
            for (double pos = 0; pos < len && segments < 200000; ++segments) {
                if (remaining <= 0) remaining = std::max(.01, s.dashArray[dash % s.dashArray.size()] * scale);
                const double step = std::min(remaining, len - pos);
                if (!(dash % 2)) {
                    if (gc->count > ExglCtx::PathCapacity - 2) gc->stroke();
                    gc->moveTo(prev.x + dx * (pos / len), prev.y + dy * (pos / len));
                    gc->lineTo(prev.x + dx * ((pos + step) / len), prev.y + dy * ((pos + step) / len));
                }
                pos += step;
                remaining -= step;
                if (remaining <= 0) ++dash;
            }
        }
        prev = p;
    }
    gc->stroke();
    if (s.arrow && path.size() >= 2) {
        const Point a = path[path.size() - 2], b = path.back();
        const double length = std::hypot(b.x - a.x, b.y - a.y);
        if (!length) return;
        const double u = (b.x - a.x) / length * width, v = (b.y - a.y) / length * width;
        gc->moveTo(b.x, b.y);
        gc->lineTo(b.x - u * 4 + v * 2, b.y - v * 4 - u * 2);
        gc->lineTo(b.x - u * 4 - v * 2, b.y - v * 4 + u * 2);
        gc->fill();
    }
}

// Text uses the actual font advance at this zoom, including hinting. Share
// the anchored baseline transform between painting and pointer selection.
struct TextRun {
    ExglFontFace* face;
    double size;
    ExglTextExtents ink{};
    ExglMatrix matrix, inverse;

    TextRun(const Shape& s, View v) : face(ExRes::get().font(s.bold ? "bold" : "")),
                                     size(std::min(2048., s.fontSize * v.sy)) {
        exglTextExtents(face, size, s.text.c_str(), &ink);
        const double anchor = s.anchor == Drawing::Anchor::Middle ? .5 : s.anchor == Drawing::Anchor::End ? 1 : 0;
        const auto c = v.map({s.x + s.w / 2, s.y + s.h / 2});
        matrix = ExglMatrix::translation(c.x, c.y);
        matrix.rotate(s.rotation * (3.141592653589793 / 180.));
        matrix.translate((anchor - .5) * s.w * v.sx, (s.fontSize - s.h / 2) * v.sy);
        matrix.scale(s.textScale, 1);
        matrix.translate(-anchor * ink.x_advance, 0);
        if (s.italic) {
            matrix = ExglMatrix(1., 0., -.2, 1., 0., 0.).then(matrix);
        }
        inverse = matrix;
        if (!inverse.tryInvert()) size = 0;
    }
};

// EXGL's text API translates glyphs without rotating their masks. Transform
// one transient mask at a time, restricted to the clipped viewport.
struct GlyphTarget {
    const TextRun& run;
    uint8* pixels;
    int stride;
    uint32 color;
    double left, top, right, bottom;

    static void blit(void* data, int x, int y, int w, int h, const uint8* mask) {
        const auto& t = *static_cast<GlyphTarget*>(data);
        double l = t.right, r = t.left, top = t.bottom, bottom = t.top;
        for (int i = 0; i < 4; ++i) {
            double a = x + (i & 1 ? w : 0), b = y + (i & 2 ? h : 0);
            t.run.matrix.transformPoint(a, b);
            l = std::min(l, a);
            r = std::max(r, a);
            top = std::min(top, b);
            bottom = std::max(bottom, b);
        }
        const auto sample = [&](int a, int b) {
            return a >= 0 && a < w && b >= 0 && b < h ? mask[b * w + a] : 0;
        };
        for (int j = int(std::max(t.top, std::floor(top))); j < std::min(t.bottom, bottom); ++j) {
            auto* row = reinterpret_cast<uint32*>(t.pixels + size_t(j) * t.stride);
            for (int i = int(std::max(t.left, std::floor(l))); i < std::min(t.right, r); ++i) {
                double u = i + .5, v = j + .5;
                t.run.inverse.transformPoint(u, v);
                u -= x + .5;
                v -= y + .5;
                if (!(u > -1 && v > -1 && u < w && v < h)) continue;
                const int a = int(std::floor(u)), b = int(std::floor(v));
                u -= a;
                v -= b;
                const auto lerp = [&](int k) { return (1 - u) * sample(a, k) + u * sample(a + 1, k); };
                const auto alpha = uint32((1 - v) * lerp(b) + v * lerp(b + 1) + .5);
                row[i] = exglOverPremultiplied(exglScale(t.color, alpha), row[i]);
            }
        }
    }
};

void text(ExglCtx* gc, const Shape& s, View v) {
    if (s.fill.empty() && s.stroke.empty()) return;
    const TextRun run(s, v);
    if (!run.size) return;
    if (s.fill.empty()) Color(s.stroke, s.strokeOpacity).set(gc);
    else Color(s.fill, s.fillOpacity).set(gc);
    if (!s.rotation && !s.italic && s.textScale == 1) {
        gc->setFontFace(run.face);
        gc->setFontSize(run.size);
        gc->drawText(s.text.c_str(), run.matrix.x0(), run.matrix.y0());
        return;
    }
    auto* surface = gc->getTarget();
    GlyphTarget out{run, surface->bits, surface->bpl,
                    gc->color, 0, 0, 0, 0};
    gc->clipExtents(out.left, out.top, out.right, out.bottom);
    exglDrawText(run.face, run.size, s.text.c_str(), 0, 0, &out, GlyphTarget::blit);
}

bool dashAt(const Shape& s, double zoom, double distance) {
    if (s.dashArray.empty()) return true;
    // An odd-length dash list repeats twice before its on/off cycle repeats.
    const size_t count = s.dashArray.size() * (s.dashArray.size() % 2 ? 2 : 1);
    const auto length = [&](size_t i) { return std::max(.01, s.dashArray[i % s.dashArray.size()] * zoom); };
    double period = 0;
    for (size_t i = 0; i < count; ++i) period += length(i);
    double offset = std::fmod(distance, period);
    for (size_t i = 0; i < count; ++i) {
        const double span = length(i);
        if (offset < span) return i % 2 == 0 || std::min(offset, span - offset) <= 3;
        offset -= span;
    }
    return true;
}

} // namespace

bool Drawing::hitTest(const Shape& s, Point p, double zoom) {
    const bool fill = !s.fill.empty() && s.fillOpacity > 0;
    const bool stroke = !s.stroke.empty() && s.strokeOpacity > 0;
    if ((!fill && !stroke) || zoom <= 0) return false;
    const View view{zoom, zoom, 0, 0};
    if (s.kind == Kind::Text) {
        if (!s.rotation && std::abs(p.y - s.y) > 2 * s.fontSize + 3 / zoom) return false;
        const TextRun run(s, view);
        auto q = view.map(p);
        run.inverse.transformPoint(q.x, q.y);
        const auto& ink = run.ink;
        return run.size && q.x >= ink.x_bearing - 2 && q.x <= ink.x_bearing + ink.width + 2 &&
               q.y >= ink.y_bearing - 2 && q.y <= ink.y_bearing + ink.height + 2;
    }

    const double width = stroke ? s.strokeWidth * zoom : 0;
    const double pad = (3 + width * (s.arrow ? 5 : .5)) / zoom;
    if (p.x < s.x - pad || p.x > s.x + s.w + pad || p.y < s.y - pad || p.y > s.y + s.h + pad)
        return false;

    // Use the same flattened contours and winding rule as the rasterizer.
    // Only fills close an open subpath implicitly.
    Outline path;
    outline(path, s, view);
    p = view.map(p);
    int winding = 0;
    size_t start = 0;
    double distance = 0;
    for (size_t i = 0; i < path.size(); ++i) {
        if (path[i].start) {
            start = i;
            distance = 0;
        }
        const bool close = i + 1 == path.size() || path[i + 1].start;
        const Point a = path[i], b = path[close ? start : i + 1];
        const double dx = b.x - a.x, dy = b.y - a.y;
        if (stroke && !close) {
            const double length = std::hypot(dx, dy);
            if (length > 0) {
                const double along = ((p.x - a.x) * dx + (p.y - a.y) * dy) / length;
                const double normal = std::abs((p.x - a.x) * dy - (p.y - a.y) * dx) / length;
                const double gap = std::max({-along, along - length, 0.});
                if (std::hypot(gap, normal) <= 3 + .5 * width &&
                    dashAt(s, zoom, distance + std::clamp(along, 0., length))) return true;
                distance += length;
                if (s.arrow && i + 2 == path.size() && along <= length &&
                    length - along <= 4 * width && normal <= (length - along) / 2) return true;
            }
        }
        if ((a.y > p.y) != (b.y > p.y) && p.x < a.x + (p.y - a.y) * dx / dy)
            winding += dy > 0 ? 1 : -1;
    }
    return fill && (s.evenOdd ? winding % 2 != 0 : winding != 0);
}

bool SvgDoc::render(ExglCtx* gc, std::string& error) const {
    const auto status = ExglCtx::statusOf(gc);
    if (!valid() || status != ExglStatus::Ok) {
        error = !valid() ? "No SVG loaded." : exglStatusToString(status);
        return false;
    }
    const auto m = gc->getMatrix();
    if (m.xx() <= 0 || m.yy() <= 0 || m.xy() || m.yx() || gc->damage || gc->ox || gc->oy) {
        error = "SVG rendering requires an unrotated viewport surface.";
        return false;
    }
    const View view{m.xx(), m.yy(), m.x0(), m.y0()};
    if (!gc->saveDraw()) {
        error = "Cannot save the SVG drawing state.";
        return false;
    }
    try {
        gc->rectangle(0, 0, width(), height());
        gc->clip();
        gc->identityMatrix();
        if (gc->status() == ExglStatus::Ok) {
            Raster raster(gc);
            Outline path;
            for (const auto& s : page.shapes) {
                if (s.kind == Kind::Text) {
                    text(gc, s, view);
                    continue;
                }
                const bool box = s.kind == Kind::Rectangle && !s.radius && s.gradient.empty();
                if (box) {
                    if (!s.fill.empty() && s.fillOpacity > 0) {
                        const auto corner = view.map({s.x, s.y});
                        Color(s.fill, s.fillOpacity).set(gc);
                        gc->rectangle(corner.x, corner.y, s.w * view.sx, s.h * view.sy);
                        gc->fill();
                    }
                    if (s.stroke.empty()) continue;
                }
                outline(path, s, view);
                if (!box && !s.fill.empty() && s.fillOpacity > 0)
                    raster.fill(path, Paint(s, view), s.evenOdd);
                if (!s.stroke.empty() && s.strokeOpacity > 0)
                    stroke(gc, path, s, std::sqrt(view.sx * view.sy));
            }
            ExglSurface::markDirty(gc->getTarget());
        }
    } catch (...) {
        ExglSurface::markDirty(gc->getTarget());
        gc->restoreDraw();
        throw;
    }
    const auto result = gc->status();
    gc->restoreDraw();
    if (result != ExglStatus::Ok) {
        error = exglStatusToString(result);
        return false;
    }
    error.clear();
    return true;
}
