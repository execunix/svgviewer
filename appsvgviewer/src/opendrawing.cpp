/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "drawing.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>

namespace Drawing {
namespace {

bool opacityGradient(const Shape& s) {
    return std::any_of(s.gradient.begin(), s.gradient.end(), [](const Stop& stop) {
        return stop.opacity < 1;
    });
}

void gradient(std::ostream& out, const Shape& s, size_t id) {
    // ODF measures angles counterclockwise from the downward direction.
    const auto angle = std::fmod(450 - s.angle, 360.);
    const auto& first = s.gradient.front();
    const auto& last = s.gradient.back();
    out << "<draw:gradient draw:name=\"G" << id << "\" draw:style=\"linear\" draw:angle=\"" << angle
        << "deg\" draw:start-color=\"#" << first.color << "\" draw:end-color=\"#" << last.color
        << "\" draw:start-intensity=\"100%\" draw:end-intensity=\"100%\">";
    for (const auto& stop : s.gradient)
        out << "<loext:gradient-stop svg:offset=\"" << stop.offset
            << "\" loext:color-type=\"rgb\" loext:color-value=\"#" << stop.color << "\"/>";
    out << "</draw:gradient>";
    if (!opacityGradient(s)) return;
    out << "<draw:opacity draw:name=\"A" << id << "\" draw:style=\"linear\" draw:angle=\"" << angle
        << "deg\" draw:start=\"" << 100 * s.fillOpacity * first.opacity << "%\" draw:end=\""
        << 100 * s.fillOpacity * last.opacity << "%\">";
    for (const auto& stop : s.gradient)
        out << "<loext:opacity-stop svg:offset=\"" << stop.offset << "\" svg:stop-opacity=\""
            << stop.opacity * s.fillOpacity << "\"/>";
    out << "</draw:opacity>";
}

void textStyle(std::ostream& out, const Shape& s, size_t id, double mm) {
    const auto align = s.anchor == Anchor::Middle ? "center" : s.anchor == Anchor::End ? "end" : "start";
    const auto family = escape(s.family);
    const double pt = s.fontSize * mm * 72 / 25.4;
    out << "<style:style style:name=\"P" << id << "\" style:family=\"paragraph\">"
        << "<style:paragraph-properties fo:text-align=\"" << align << "\"/></style:style>"
        << "<style:style style:name=\"T" << id << "\" style:family=\"text\">"
        << "<style:text-properties fo:color=\"#" << (s.fill.empty() ? s.stroke : s.fill)
        << "\" loext:opacity=\"" << 100 * s.fillOpacity << "%\" fo:font-family=\"" << family
        << "\" style:font-family-asian=\"" << family << "\" fo:font-size=\"" << pt
        << "pt\" style:font-size-asian=\"" << pt << "pt\"";
    if (s.bold) out << " fo:font-weight=\"bold\" style:font-weight-asian=\"bold\"";
    if (s.italic) out << " fo:font-style=\"italic\" style:font-style-asian=\"italic\"";
    out << "/></style:style>";
}

// SVG closes open subpaths for filling only. Impress needs a separate open
// outline so the implicit closing segment does not gain a visible stroke.
bool separateOutline(const Shape& s) {
    if (s.kind != Kind::Path || s.fill.empty() || s.stroke.empty() || !s.fillOpacity) return false;
    bool open = false;
    for (const auto& c : s.path) {
        if (c.type == 'M' && open) return true;
        open = c.type != 'Z';
    }
    return open;
}

void style(std::ostream& out, const Shape& s, size_t id, double mm) {
    out << "<style:style style:name=\"S" << id << "\" style:family=\"graphic\"><style:graphic-properties";
    if (s.kind == Kind::Text) {
        out << " draw:stroke=\"none\" draw:fill=\"none\" draw:textarea-vertical-align=\"middle\""
               " fo:padding-left=\"0mm\" fo:padding-right=\"0mm\" fo:padding-top=\"0mm\" fo:padding-bottom=\"0mm\""
               " fo:wrap-option=\"no-wrap\" draw:auto-grow-height=\"false\"/></style:style>";
        textStyle(out, s, id, mm);
        return;
    }
    if (s.stroke.empty()) {
        out << " draw:stroke=\"none\"";
    } else {
        out << (s.dashed ? " draw:stroke=\"dash\" draw:stroke-dash=\"Dash\"" : " draw:stroke=\"solid\"")
            << " svg:stroke-color=\"#" << s.stroke << "\" svg:stroke-width=\"" << s.strokeWidth * mm
            << "mm\" svg:stroke-opacity=\"" << 100 * s.strokeOpacity << "%\"";
        if (s.roundCap) out << " svg:stroke-linecap=\"round\"";
        if (s.arrow)
            out << " draw:marker-end=\"Tip\" draw:marker-end-width=\"" << 4 * s.strokeWidth * mm << "mm\"";
    }
    if (separateOutline(s))
        out << " draw:fill=\"none\"/></style:style><style:style style:name=\"F" << id
            << "\" style:family=\"graphic\"><style:graphic-properties draw:stroke=\"none\"";
    if (!s.gradient.empty())
        out << " draw:fill=\"gradient\" draw:fill-gradient-name=\"G" << id << "\"";
    else if (!s.fill.empty())
        out << " draw:fill=\"solid\" draw:fill-color=\"#" << s.fill << "\"";
    else
        out << " draw:fill=\"none\"";
    if (opacityGradient(s)) out << " draw:opacity-name=\"A" << id << "\"";
    else if (s.fillOpacity < 1) out << " draw:opacity=\"" << 100 * s.fillOpacity << "%\"";
    out << "/></style:style>";
}

// Impress positions the actual curve bounds at svg:x/y, excluding control points.
// A cubic's extrema occur at the endpoints or roots of its quadratic derivative.
double minimum(double p, double q, double r, double s) {
    const double a = s - 3 * r + 3 * q - p, b = r - 2 * q + p, c = q - p;
    double value = std::min(p, s);
    const auto consider = [&](double t) {
        if (t > 0 && t < 1)
            value = std::min(value, ((a * t + 3 * b) * t + 3 * c) * t + p);
    };
    const double det = b * b - a * c;
    if (det >= 0) {
        const double v = -b - std::copysign(std::sqrt(det), b);
        if (a) consider(v / a);
        if (v) consider(c / v);
    }
    return value;
}

Point origin(const Shape& s) {
    if (s.path.empty()) return {s.x, s.y};
    Point prev = s.path.front().end, lo = prev;
    for (const auto& cmd : s.path) {
        const Point next = cmd.end;
        if (cmd.type == 'C') {
            lo.x = std::min(lo.x, minimum(prev.x, cmd.control1.x, cmd.control2.x, next.x));
            lo.y = std::min(lo.y, minimum(prev.y, cmd.control1.y, cmd.control2.y, next.y));
        } else {
            lo.x = std::min(lo.x, next.x);
            lo.y = std::min(lo.y, next.y);
        }
        prev = next;
    }
    return lo;
}

void path(std::ostream& out, const Shape& s, double mm, bool close) {
    // Use shape-local coordinates in hundredths of a millimeter.
    const auto units = [mm](double v) { return std::lround(v * mm * 100); };
    const auto point = [&](Point p) { out << ' ' << units(p.x - s.x) << ' ' << units(p.y - s.y); };
    out << " svg:viewBox=\"0 0 " << std::max(1L, units(s.w)) << ' ' << std::max(1L, units(s.h)) << "\" svg:d=\"";
    bool open = false;
    for (const auto& command : s.path) {
        if (close && command.type == 'M' && open) out << 'Z';
        out << command.type;
        if (command.type == 'C') {
            point(command.control1);
            point(command.control2);
        }
        open = command.type != 'Z';
        if (open) point(command.end);
    }
    if (close && open) out << 'Z';
    out << "\"";
}

void shape(std::ostream& out, const Shape& s, size_t id, double mm) {
    if (s.kind == Kind::Line) {
        const auto a = s.path.front().end, b = s.path.back().end;
        out << "<draw:line draw:style-name=\"S" << id << "\" svg:x1=\"" << a.x * mm
            << "mm\" svg:y1=\"" << a.y * mm << "mm\" svg:x2=\"" << b.x * mm
            << "mm\" svg:y2=\"" << b.y * mm << "mm\"/>";
        return;
    }
    const auto tag = s.kind == Kind::Rectangle ? "rect" : s.kind == Kind::Ellipse ? "ellipse" :
                     s.kind == Kind::Text ? "frame" : "path";
    const auto p = origin(s);
    const auto begin = [&](char prefix) {
        out << "<draw:" << tag << " draw:style-name=\"" << prefix << id << "\"";
        if (s.kind == Kind::Text && s.rotation) {
            const double a = s.rotation * std::acos(-1.) / 180.;
            const double x = p.x + ((1 - std::cos(a)) * s.w + std::sin(a) * s.h) / 2;
            const double y = p.y + ((1 - std::cos(a)) * s.h - std::sin(a) * s.w) / 2;
            out << " draw:transform=\"rotate(" << -a << ") translate(" << x * mm << "mm " << y * mm << "mm)\"";
        } else {
            out << " svg:x=\"" << p.x * mm << "mm\" svg:y=\"" << p.y * mm << "mm\"";
        }
        out << " svg:width=\"" << s.w * mm << "mm\" svg:height=\"" << s.h * mm << "mm\"";
    };
    const bool split = separateOutline(s);
    if (split) {
        out << "<draw:g>";
        begin('F');
        path(out, s, mm, true);
        out << "/>";
    }
    begin('S');
    if (s.kind == Kind::Text) {
        out << "><draw:text-box><text:p text:style-name=\"P" << id << "\"><text:span text:style-name=\"T"
            << id << "\">" << escape(s.text) << "</text:span></text:p></draw:text-box></draw:frame>";
        return;
    }
    if (s.radius > 0) out << " draw:corner-radius=\"" << s.radius * mm << "mm\"";
    if (s.kind == Kind::Path) path(out, s, mm, s.stroke.empty());
    out << "/>";
    if (split) out << "</draw:g>";
}

} // namespace

std::string openDrawing(const Document& drawing) {
    if (drawing.shapes.empty() || drawing.width <= 0 || drawing.height <= 0) return {};
    // Preserve 96 dpi unless the drawing would exceed a widescreen slide.
    const double mm = std::min({25.4 / 96, 300 / drawing.width, 170 / drawing.height});
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::fixed << std::setprecision(4) << R"(<?xml version="1.0" encoding="UTF-8"?>
<office:document xmlns:office="urn:oasis:names:tc:opendocument:xmlns:office:1.0"
 xmlns:fo="urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0"
 xmlns:style="urn:oasis:names:tc:opendocument:xmlns:style:1.0"
 xmlns:text="urn:oasis:names:tc:opendocument:xmlns:text:1.0"
 xmlns:draw="urn:oasis:names:tc:opendocument:xmlns:drawing:1.0"
 xmlns:svg="urn:oasis:names:tc:opendocument:xmlns:svg-compatible:1.0"
 xmlns:loext="urn:org:documentfoundation:names:experimental:office:xmlns:loext:1.0"
 office:version="1.3" office:mimetype="application/vnd.oasis.opendocument.presentation">
<office:styles>
<draw:marker draw:name="Tip" svg:viewBox="0 0 10 10" svg:d="M5 0 L10 10 L0 10 Z"/>
<draw:stroke-dash draw:name="Dash" draw:style="rect" draw:dots1="1" draw:dots1-length="400%" draw:distance="200%"/>
)";
    const auto& shapes = drawing.shapes;
    for (size_t i = 0; i < shapes.size(); ++i)
        if (!shapes[i].gradient.empty()) gradient(out, shapes[i], i);
    out << "</office:styles><office:automatic-styles>";
    for (size_t i = 0; i < shapes.size(); ++i) style(out, shapes[i], i, mm);
    out << "</office:automatic-styles><office:body><office:presentation>"
           "<draw:page draw:name=\"page0\"><draw:g>";
    for (size_t i = 0; i < shapes.size(); ++i) shape(out, shapes[i], i, mm);
    out << "</draw:g></draw:page></office:presentation></office:body></office:document>";
    return out.str();
}

} // namespace Drawing
