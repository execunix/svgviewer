/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef __drawing_h__
#define __drawing_h__

#include "svgpath.h"
#include "svgxml.h"
#include <string_view>

namespace Drawing {

// Coordinates are in document pixels. Paths and line endpoints are absolute.
enum class Kind { Rectangle, Ellipse, Line, Path, Text };
enum class Anchor { Start, Middle, End };

struct Stop {
    double offset;
    std::string color;
    double opacity;
};

struct Matrix {
    double xx = 1, yx = 0, xy = 0, yy = 1, x0 = 0, y0 = 0;

    void append(const Matrix& m) {
        *this = {xx * m.xx + xy * m.yx, yx * m.xx + yy * m.yx,
                 xx * m.xy + xy * m.yy, yx * m.xy + yy * m.yy,
                 xx * m.x0 + xy * m.y0 + x0, yx * m.x0 + yy * m.y0 + y0};
    }
    void translate(double x, double y) { append({1, 0, 0, 1, x, y}); }
    void scale(double x, double y) { append({x, 0, 0, y, 0, 0}); }
    Point apply(Point p) const { return {xx * p.x + xy * p.y + x0, yx * p.x + yy * p.y + y0}; }
};

struct Element {
    std::string name;
    SvgXml::Source source;
    size_t parent = 0;
    Matrix matrix; // Local coordinates to document pixels, including ancestors.
};

struct Shape {
    Kind kind = Kind::Path;
    double x = 0, y = 0, w = 0, h = 0, radius = 0;
    std::vector<PathCommand> path;
    std::string fill, stroke; // RRGGBB, or empty for no paint.
    double fillOpacity = 1, strokeOpacity = 1, strokeWidth = 1;
    bool dashed = false, roundCap = false, arrow = false;
    bool evenOdd = false;
    std::vector<double> dashArray;
    std::vector<Stop> gradient;
    bool radial = false;
    // Unit box coordinates. Radial gradients store center and radii.
    Point gradientStart{0, 0}, gradientEnd{1, 0};
    double angle = 0; // Clockwise gradient direction, in degrees.
    std::string text, family;
    double fontSize = 16;
    Anchor anchor = Anchor::Start;
    bool bold = false, italic = false;
    // Text rotates clockwise about the unrotated bounding box center.
    double rotation = 0, textScale = 1, opacity = 1;
    size_t element = 0;
    bool editablePath = false;
};

struct Document {
    double width = 0, height = 0;
    std::vector<Shape> shapes;
    bool partial = false; // A preview may omit unsupported elements or effects.
    std::vector<Element> elements; // Source order, root at zero. Preview only.
    Matrix viewport; // User units to document pixels, before the root transform.
};

void applyStyle(std::unordered_map<std::string, std::string>& attributes, std::string_view style);
bool validColor(std::string_view text);
bool hitTest(const Shape& shape, Point p, double zoom);
bool parse(std::string_view svg, double width, double height, Document& drawing);
bool parse(const SvgXml::Node& root, double width, double height, Document& drawing, bool strict);
std::string officeDrawing(const Document& drawing);
std::string openDrawing(const Document& drawing);
std::string escape(std::string_view text);

} // namespace Drawing

#endif//__drawing_h__
