/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef __drawing_h__
#define __drawing_h__

#include "svgpath.h"

namespace SvgXml { struct Node; }

namespace Drawing {

// Coordinates are in document pixels. Paths and line endpoints are absolute.
enum class Kind { Rectangle, Ellipse, Line, Path, Text };
enum class Anchor { Start, Middle, End };

struct Stop {
    double offset;
    std::string color;
    double opacity;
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
};

struct Document {
    double width = 0, height = 0;
    std::vector<Shape> shapes;
    bool partial = false; // A preview may omit unsupported elements or effects.
};

bool parse(const std::string& svg, double width, double height, Document& drawing);
bool parse(const SvgXml::Node& root, double width, double height, Document& drawing, bool strict);
std::string officeDrawing(const Document& drawing);
std::string openDrawing(const Document& drawing);
std::string escape(const std::string& text);

} // namespace Drawing

#endif//__drawing_h__
