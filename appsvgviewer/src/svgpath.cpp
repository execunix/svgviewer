/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "svgpath.h"
#include <algorithm>
#include <charconv>
#include <cmath>

namespace Drawing {
namespace {

constexpr double MaxCoordinate = 1e9;

Point operator+(Point a, Point b) { return {a.x + b.x, a.y + b.y}; }
Point operator-(Point a, Point b) { return {a.x - b.x, a.y - b.y}; }
Point operator*(Point a, double k) { return {a.x * k, a.y * k}; }

bool valid(Point p) {
    return std::abs(p.x) <= MaxCoordinate && std::abs(p.y) <= MaxCoordinate;
}

struct Reader {
    const char* pos;
    const char* end;
    bool first = true;

    bool more() {
        while (pos != end && (*pos == ' ' || *pos == '\t' || *pos == '\n' || *pos == '\r')) ++pos;
        return pos != end;
    }

    bool argument() {
        if (!more()) return false;
        if (!first && *pos == ',') ++pos;
        first = false;
        return more();
    }

    bool number(double& value) {
        if (!argument()) return false;
        // from_chars is locale independent and accepts a leading minus only.
        if (*pos == '+') {
            ++pos;
            if (pos == end || *pos == '-') return false;
        }
        const auto parsed = std::from_chars(pos, end, value);
        if (parsed.ec != std::errc{} || !(std::abs(value) <= MaxCoordinate)) return false;
        pos = parsed.ptr;
        return true;
    }

    bool flag(bool& value) {
        if (!argument() || (*pos != '0' && *pos != '1')) return false;
        value = *pos++ == '1';
        return true;
    }
};

bool append(std::vector<PathCommand>& path, char type, Point end, Point c1 = {}, Point c2 = {}) {
    if (path.size() >= 100000 || !valid(end) || !valid(c1) || !valid(c2)) return false;
    path.push_back({type, end, c1, c2});
    return true;
}

// Map the ellipse to a unit circle, then approximate each arc of at most 90 degrees.
bool arc(std::vector<PathCommand>& path, Point from, Point to, double rx, double ry,
         double angle, bool large, bool sweep) {
    if (from.x == to.x && from.y == to.y) return true;
    if (!rx || !ry) return append(path, 'L', to);
    constexpr double pi = 3.14159265358979323846;
    angle = std::remainder(angle, 360.) * (pi / 180.);
    const double c = std::cos(angle), s = std::sin(angle);
    rx = std::abs(rx);
    ry = std::abs(ry);
    const Point delta = (from - to) * .5;
    Point v{(c * delta.x + s * delta.y) / rx, (c * delta.y - s * delta.x) / ry};
    double length = std::hypot(v.x, v.y);
    if (length <= 0 || !std::isfinite(length)) return false;
    if (length > 1) {
        // The requested radii are too small to span the chord.
        rx *= length;
        ry *= length;
        v = v * (1. / length);
        length = 1;
    }
    const auto project = [&](double x, double y) {
        return Point{c * rx * x - s * ry * y, s * rx * x + c * ry * y};
    };
    const Point midpoint = (from + to) * .5;
    const double offset = (large == sweep ? -1 : 1) * std::sqrt(1 - length * length);
    const Point center{offset * (v.y / length), -offset * (v.x / length)};
    double a = std::atan2(v.y - center.y, v.x - center.x);
    double span = 2 * std::asin(length);
    if (large) span = 2 * pi - span;
    // Avoid splitting a quarter turn twice because of rounding in hypot and asin.
    const int count = std::max(1, static_cast<int>(std::ceil(span / (pi / 2) - 1e-12)));
    const double step = (sweep ? span : -span) / count;
    const double k = 4. / 3. * std::tan(step / 4);
    for (int i = 0; i < count; ++i) {
        const Point c1 = from + project(-std::sin(a), std::cos(a)) * k;
        a += step;
        const Point end = i + 1 == count ? to :
            midpoint + project(center.x + std::cos(a), center.y + std::sin(a));
        const Point c2 = end - project(-std::sin(a), std::cos(a)) * k;
        if (!append(path, 'C', end, c1, c2)) return false;
        from = end;
    }
    return true;
}

} // namespace

bool parsePath(std::string_view data, std::vector<PathCommand>& path) {
    if (data.empty() || data.size() > 4 * 1024 * 1024) return false;
    Reader in{data.data(), data.data() + data.size()};
    if (!in.more() || (*in.pos != 'M' && *in.pos != 'm')) return false;
    std::vector<PathCommand> result;
    Point current, start, control;
    char op = 0, previous = 0;
    bool relative = false;
    while (in.more()) {
        const char ch = *in.pos;
        if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')) {
            ++in.pos;
            relative = ch >= 'a';
            op = relative ? static_cast<char>(ch - 'a' + 'A') : ch;
            in.first = true;
        }
        const auto coordinate = [&](double& x, double base) {
            if (!in.number(x)) return false;
            if (relative) x += base;
            return true;
        };
        const auto point = [&](Point& p) {
            return coordinate(p.x, current.x) && coordinate(p.y, current.y);
        };
        Point end = current, c1, c2;
        char type = op;
        switch (op) {
        case 'M':
        case 'L':
            if (!point(end)) return false;
            if (op == 'M') start = end;
            op = 'L'; // More coordinates after a move are implicit lines.
            break;
        case 'H':
            if (!coordinate(end.x, current.x)) return false;
            type = 'L';
            break;
        case 'V':
            if (!coordinate(end.y, current.y)) return false;
            type = 'L';
            break;
        case 'C':
        case 'S':
            if (op == 'S') c1 = previous == 'C' ? current * 2 - control : current;
            else if (!point(c1)) return false;
            if (!point(c2) || !point(end)) return false;
            control = c2;
            type = 'C';
            break;
        case 'Q':
        case 'T':
            if (op == 'T') control = previous == 'Q' ? current * 2 - control : current;
            else if (!point(control)) return false;
            if (!point(end)) return false;
            c1 = current + (control - current) * (2. / 3.);
            c2 = end + (control - end) * (2. / 3.);
            type = 'C';
            break;
        case 'A': {
            double rx, ry, angle;
            bool large, sweep;
            if (!in.number(rx) || !in.number(ry) || !in.number(angle) ||
                !in.flag(large) || !in.flag(sweep) || !point(end) ||
                !arc(result, current, end, rx, ry, angle, large, sweep)) return false;
            break;
        }
        case 'Z':
            end = start;
            op = 0;
            break;
        default: return false;
        }
        if (type != 'A' && !append(result, type, end, c1, c2)) return false;
        current = end;
        previous = op == 'Q' || op == 'T' ? 'Q' : type;
    }
    path.swap(result);
    return true;
}

} // namespace Drawing
