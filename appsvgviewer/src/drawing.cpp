/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "drawing.h"
#include "svgxml.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <string_view>
#include <utility>

namespace Drawing {
namespace {

using SvgXml::Node;
using View = std::string_view;
// Reader borrows decoded attributes and style text from the immutable XML tree.
// Only owning strings and source offsets escape into the document.
using Attrs = std::unordered_map<View, View>;

struct Unsupported {};
void require(bool ok) {
    if (!ok) throw Unsupported{};
}

// Never recover by skipping a node once a document-wide budget is exhausted.
struct Limit {};
void limit(bool ok) {
    if (!ok) throw Limit{};
}

constexpr double Rad = 3.141592653589793 / 180.;
constexpr double MaxCoordinate = 1000000.;
constexpr auto Spaces = " \t\r\n";

View trim(View s) {
    const auto begin = s.find_first_not_of(Spaces);
    if (begin == View::npos) return {};
    return s.substr(begin, s.find_last_not_of(Spaces) - begin + 1);
}

View get(const Attrs& a, View key, View fallback = {}) {
    const auto it = a.find(key);
    return it == a.end() ? fallback : it->second;
}

void font(Attrs& a, View value) {
    for (size_t pos = 0; (pos = value.find_first_not_of(Spaces, pos)) != View::npos;) {
        const auto end = value.find_first_of(Spaces, pos);
        const auto token = value.substr(pos, end - pos);
        if (token == "italic" || token == "oblique") a["font-style"] = "italic";
        else if (token == "bold" || (token.size() == 3 && token.substr(1) == "00")) a["font-weight"] = token;
        else if (token.front() >= '0' && token.front() <= '9' && end != View::npos) {
            a["font-size"] = token.substr(0, token.find('/'));
            a["font-family"] = trim(value.substr(end));
            break;
        }
        pos = end;
    }
}

void declarations(Attrs& a, View style) {
    while (!style.empty()) {
        const auto end = style.find(';');
        const auto pair = style.substr(0, end);
        const auto colon = pair.find(':');
        if (colon != View::npos) {
            const auto key = trim(pair.substr(0, colon));
            const auto value = trim(pair.substr(colon + 1));
            if (key == "font") font(a, value);
            else a[key] = value;
        }
        if (end == View::npos) break;
        style.remove_prefix(end + 1);
    }
}

double number(View& text) {
    require(!text.empty());
    if (text.front() == '+') {
        text.remove_prefix(1);
        require(!text.empty() && text.front() != '-');
    }
    double value;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    require(parsed.ec == std::errc{} && std::abs(value) <= MaxCoordinate);
    text.remove_prefix(parsed.ptr - text.data());
    return value;
}

double length(View unit, double base = 1, double em = 16) {
    const double value = number(unit);
    if (unit.empty() || unit == "px") return value;
    if (unit == "%") return value * base / 100.;
    if (unit == "pt") return value * 96. / 72.;
    if (unit == "pc") return value * 16.;
    if (unit == "in") return value * 96.;
    if (unit == "mm") return value * 96. / 25.4;
    if (unit == "cm") return value * 96. / 2.54;
    if (unit == "em") return value * em;
    if (unit == "ex") return value * em * .5;
    throw Unsupported{};
}

std::vector<double> numbers(View s, size_t maxCount) {
    std::vector<double> list;
    while (!s.empty()) {
        const auto first = s.find_first_not_of(" \t\r\n,");
        if (first == View::npos) break;
        s.remove_prefix(first);
        require(list.size() < maxCount);
        list.push_back(number(s));
    }
    return list;
}

double opacity(const Attrs& a, View key) {
    return std::clamp(length(get(a, key, "1")), 0., 1.);
}

std::string color(View value, double& alpha) {
    require(!value.empty());
    std::string s(value);
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    if (s == "none") return {};
    if (s == "transparent") {
        alpha = 0;
        return "000000";
    }
    unsigned rgb = 0;
    if (!s.empty() && s[0] == '#') {
        const auto n = s.size() - 1;
        require(n == 3 || n == 4 || n == 6 || n == 8);
        for (size_t i = 1; i <= n; ++i) {
            const char c = s[i];
            require((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'));
            const unsigned value = c <= '9' ? c - '0' : c - 'a' + 10;
            rgb = n <= 4 ? (rgb << 8) | (value * 17) : (rgb << 4) | value;
        }
        if (n == 4 || n == 8) {
            alpha *= (rgb & 255) / 255.;
            rgb >>= 8;
        }
    } else if ((s.compare(0, 4, "rgb(") == 0 || s.compare(0, 5, "rgba(") == 0) && s.back() == ')') {
        View rest(s.data() + s.find('(') + 1, s.size() - s.find('(') - 2);
        unsigned count = 0;
        for (size_t first; (first = rest.find_first_not_of(" ,/\t\r\n")) != View::npos; ++count) {
            require(count < 4);
            rest.remove_prefix(first);
            const auto end = rest.find_first_of(" ,/\t\r\n");
            const double value = length(rest.substr(0, end), count < 3 ? 255. : 1.);
            if (count < 3) rgb = (rgb << 8) | static_cast<unsigned>(std::lround(std::clamp(value, 0., 255.)));
            else alpha *= std::clamp(value, 0., 1.);
            rest.remove_prefix(std::min(end, rest.size()));
        }
        require(count >= 3);
    } else {
        // SVG named colors use the CSS sRGB values, including the gray/grey aliases.
        static const std::unordered_map<View, View> colors{
            {"aliceblue","F0F8FF"}, {"antiquewhite","FAEBD7"}, {"aqua","00FFFF"}, {"aquamarine","7FFFD4"},
            {"azure","F0FFFF"}, {"beige","F5F5DC"}, {"bisque","FFE4C4"}, {"black","000000"},
            {"blanchedalmond","FFEBCD"}, {"blue","0000FF"}, {"blueviolet","8A2BE2"}, {"brown","A52A2A"},
            {"burlywood","DEB887"}, {"cadetblue","5F9EA0"}, {"chartreuse","7FFF00"}, {"chocolate","D2691E"},
            {"coral","FF7F50"}, {"cornflowerblue","6495ED"}, {"cornsilk","FFF8DC"}, {"crimson","DC143C"},
            {"cyan","00FFFF"}, {"darkblue","00008B"}, {"darkcyan","008B8B"}, {"darkgoldenrod","B8860B"},
            {"darkgray","A9A9A9"}, {"darkgreen","006400"}, {"darkkhaki","BDB76B"}, {"darkmagenta","8B008B"},
            {"darkolivegreen","556B2F"}, {"darkorange","FF8C00"}, {"darkorchid","9932CC"}, {"darkred","8B0000"},
            {"darksalmon","E9967A"}, {"darkseagreen","8FBC8F"}, {"darkslateblue","483D8B"}, {"darkslategray","2F4F4F"},
            {"darkturquoise","00CED1"}, {"darkviolet","9400D3"}, {"deeppink","FF1493"}, {"deepskyblue","00BFFF"},
            {"dimgray","696969"}, {"dodgerblue","1E90FF"}, {"firebrick","B22222"}, {"floralwhite","FFFAF0"},
            {"forestgreen","228B22"}, {"fuchsia","FF00FF"}, {"gainsboro","DCDCDC"}, {"ghostwhite","F8F8FF"},
            {"gold","FFD700"}, {"goldenrod","DAA520"}, {"gray","808080"}, {"green","008000"},
            {"greenyellow","ADFF2F"}, {"honeydew","F0FFF0"}, {"hotpink","FF69B4"}, {"indianred","CD5C5C"},
            {"indigo","4B0082"}, {"ivory","FFFFF0"}, {"khaki","F0E68C"}, {"lavender","E6E6FA"},
            {"lavenderblush","FFF0F5"}, {"lawngreen","7CFC00"}, {"lemonchiffon","FFFACD"}, {"lightblue","ADD8E6"},
            {"lightcoral","F08080"}, {"lightcyan","E0FFFF"}, {"lightgoldenrodyellow","FAFAD2"}, {"lightgray","D3D3D3"},
            {"lightgreen","90EE90"}, {"lightpink","FFB6C1"}, {"lightsalmon","FFA07A"}, {"lightseagreen","20B2AA"},
            {"lightskyblue","87CEFA"}, {"lightslategray","778899"}, {"lightsteelblue","B0C4DE"}, {"lightyellow","FFFFE0"},
            {"lime","00FF00"}, {"limegreen","32CD32"}, {"linen","FAF0E6"}, {"magenta","FF00FF"},
            {"maroon","800000"}, {"mediumaquamarine","66CDAA"}, {"mediumblue","0000CD"}, {"mediumorchid","BA55D3"},
            {"mediumpurple","9370DB"}, {"mediumseagreen","3CB371"}, {"mediumslateblue","7B68EE"}, {"mediumspringgreen","00FA9A"},
            {"mediumturquoise","48D1CC"}, {"mediumvioletred","C71585"}, {"midnightblue","191970"}, {"mintcream","F5FFFA"},
            {"mistyrose","FFE4E1"}, {"moccasin","FFE4B5"}, {"navajowhite","FFDEAD"}, {"navy","000080"},
            {"oldlace","FDF5E6"}, {"olive","808000"}, {"olivedrab","6B8E23"}, {"orange","FFA500"},
            {"orangered","FF4500"}, {"orchid","DA70D6"}, {"palegoldenrod","EEE8AA"}, {"palegreen","98FB98"},
            {"paleturquoise","AFEEEE"}, {"palevioletred","DB7093"}, {"papayawhip","FFEFD5"}, {"peachpuff","FFDAB9"},
            {"peru","CD853F"}, {"pink","FFC0CB"}, {"plum","DDA0DD"}, {"powderblue","B0E0E6"},
            {"purple","800080"}, {"rebeccapurple","663399"}, {"red","FF0000"}, {"rosybrown","BC8F8F"},
            {"royalblue","4169E1"}, {"saddlebrown","8B4513"}, {"salmon","FA8072"}, {"sandybrown","F4A460"},
            {"seagreen","2E8B57"}, {"seashell","FFF5EE"}, {"sienna","A0522D"}, {"silver","C0C0C0"},
            {"skyblue","87CEEB"}, {"slateblue","6A5ACD"}, {"slategray","708090"}, {"snow","FFFAFA"},
            {"springgreen","00FF7F"}, {"steelblue","4682B4"}, {"tan","D2B48C"}, {"teal","008080"},
            {"thistle","D8BFD8"}, {"tomato","FF6347"}, {"turquoise","40E0D0"}, {"violet","EE82EE"},
            {"wheat","F5DEB3"}, {"white","FFFFFF"}, {"whitesmoke","F5F5F5"}, {"yellow","FFFF00"},
            {"yellowgreen","9ACD32"}
        };
        const auto grey = s.find("grey");
        if (grey != std::string::npos) s[grey + 2] = 'a';
        const auto it = colors.find(s);
        require(it != colors.end());
        return std::string(it->second);
    }
    char hex[7];
    std::snprintf(hex, sizeof(hex), "%06X", rgb);
    return hex;
}

void transform(Matrix& m, View s) {
    for (size_t pos = 0; pos < s.size();) {
        const auto start = s.find('(', pos);
        const auto end = s.find(')', start);
        require(end != View::npos);
        const auto op = trim(s.substr(pos, start - pos));
        const auto v = numbers(s.substr(start + 1, end - start - 1), 6);
        if (op == "translate" && (v.size() == 1 || v.size() == 2)) {
            m.translate(v[0], v.size() == 1 ? 0 : v[1]);
        } else if (op == "scale" && (v.size() == 1 || v.size() == 2)) {
            m.scale(v[0], v.back());
        } else if (op == "rotate" && (v.size() == 1 || v.size() == 3)) {
            if (v.size() == 3) m.translate(v[1], v[2]);
            const double c = std::cos(v[0] * Rad), t = std::sin(v[0] * Rad);
            m.append({c, t, -t, c, 0, 0});
            if (v.size() == 3) m.translate(-v[1], -v[2]);
        } else if (op == "skewX" && v.size() == 1) {
            m.append({1, 0, std::tan(v[0] * Rad), 1, 0, 0});
        } else if (op == "skewY" && v.size() == 1) {
            m.append({1, std::tan(v[0] * Rad), 0, 1, 0, 0});
        } else if (op == "matrix" && v.size() == 6) {
            m.append({v[0], v[1], v[2], v[3], v[4], v[5]});
        } else throw Unsupported{};
        pos = s.find_first_not_of(" ,\t\r\n", end + 1);
    }
}

Point mapped(const Matrix& m, Point p) {
    p = m.apply(p);
    require(std::abs(p.x) <= MaxCoordinate && std::abs(p.y) <= MaxCoordinate);
    return p;
}

void mapPath(Shape& shape, const Matrix& m) {
    Point lo{MaxCoordinate, MaxCoordinate}, hi{-MaxCoordinate, -MaxCoordinate};
    const auto update = [&](Point& p) {
        p = mapped(m, p);
        lo.x = std::min(lo.x, p.x);
        lo.y = std::min(lo.y, p.y);
        hi.x = std::max(hi.x, p.x);
        hi.y = std::max(hi.y, p.y);
    };
    for (auto& command : shape.path) {
        update(command.end);
        if (command.type == 'C') {
            update(command.control1);
            update(command.control2);
        }
    }
    shape.x = lo.x;
    shape.y = lo.y;
    shape.w = hi.x - lo.x;
    shape.h = hi.y - lo.y;
    if (shape.path.size() == 2 && shape.path[1].type == 'L') shape.kind = Kind::Line;
}

// Office groups do not clip their children to the SVG viewport. Intersect
// solid polygons with its four edges without adding a visible closing stroke.
bool clipPolygon(Shape& s, double width, double height) {
    if (s.kind != Kind::Path || !s.stroke.empty() || !s.gradient.empty() ||
        (s.x >= 0 && s.y >= 0 && s.x + s.w <= width && s.y + s.h <= height)) return true;
    std::vector<Point> polygon, result;
    const auto count = s.path.size() - (s.path.back().type == 'Z');
    for (size_t i = 0; i < count; ++i) {
        if (i && s.path[i].type != 'L') return true;
        polygon.push_back(s.path[i].end);
    }
    const auto clip = [&](auto distance) {
        if (polygon.empty()) return;
        result.clear();
        Point a = polygon.back();
        double da = distance(a);
        for (Point b : polygon) {
            const double db = distance(b);
            if ((da < 0 && db > 0) || (da > 0 && db < 0)) {
                const double t = da / (da - db);
                result.push_back({a.x + t * (b.x - a.x), a.y + t * (b.y - a.y)});
            }
            if (db >= 0) result.push_back(b);
            a = b;
            da = db;
        }
        polygon.swap(result);
    };
    clip([](Point p) { return p.x; });
    clip([width](Point p) { return width - p.x; });
    clip([](Point p) { return p.y; });
    clip([height](Point p) { return height - p.y; });
    if (polygon.size() < 3) return false;
    s.path.clear();
    for (Point p : polygon) s.path.push_back({s.path.empty() ? 'M' : 'L', p, {}, {}});
    s.path.push_back({'Z', polygon.front(), {}, {}});
    mapPath(s, {1, 0, 0, 1, 0, 0});
    return s.w > 0 && s.h > 0;
}

// Diagram exporters often draw an arrow as a line and a separate triangle.
// Only join them when the triangle is centered on the end of that line.
bool joinArrow(Shape& line, const Shape& head) {
    const auto& p = head.path;
    if (line.kind != Kind::Line || line.arrow || head.kind != Kind::Path ||
        !head.stroke.empty() || head.fill != line.stroke || !head.gradient.empty() ||
        head.fillOpacity != line.strokeOpacity || p.size() != 4 ||
        p[1].type != 'L' || p[2].type != 'L' || p[3].type != 'Z') return false;
    const Point a = line.path.front().end, b = line.path.back().end, tip = p.front().end;
    const double len = std::hypot(b.x - a.x, b.y - a.y);
    if (!len) return false;
    const double dx = (b.x - a.x) / len, dy = (b.y - a.y) / len;
    const auto along = [&](Point q) { return dx * (q.x - b.x) + dy * (q.y - b.y); };
    const auto across = [&](Point q) { return dy * (q.x - b.x) - dx * (q.y - b.y); };
    const Point u = p[1].end, v = p[2].end;
    const double depth = along(tip) - along(u);
    if (along(tip) < -0.01 || along(u) > 0.01 || depth <= 0 || depth > 12 * line.strokeWidth ||
        std::abs(across(tip)) > 0.01 || std::abs(along(u) - along(v)) > 0.01 ||
        std::abs(across(u) + across(v)) > 0.01 || std::abs(across(u)) > depth) return false;
    line.arrow = true;
    line.path.back().end = tip;
    mapPath(line, {1, 0, 0, 1, 0, 0});
    return true;
}

struct Style {
    Matrix matrix;
    Attrs props;
    double alpha = 1, fontSize = 16, localOpacity = 1;
    size_t element = 0;
    bool instance = false;

    void apply(const Attrs& a) {
        transform(matrix, get(a, "transform"));
        alpha *= opacity(a, "opacity");
        const auto size = get(a, "font-size");
        if (!size.empty() && size != "inherit") fontSize = length(size, fontSize, fontSize);
        for (auto key : {"fill", "stroke", "color", "fill-opacity", "stroke-opacity", "stroke-width",
                         "stroke-linecap", "stroke-dasharray", "fill-rule", "font-weight", "font-style",
                         "font-family", "text-anchor", "visibility", "marker-end", "xml:space"}) {
            auto it = a.find(key);
            if (it != a.end() && it->second != "inherit") {
                require(it->second.size() <= 4096);
                props[key] = it->second;
            }
        }
    }
};

// Keep the SVG's anchor exact. The editable textbox only needs an estimate of
// the advance, as the receiving application lays out the actual font.
double textWidth(View text, bool bold) {
    double width = 0;
    for (unsigned char c : text) {
        if (c >= 0xe0) width += 1;
        else if (c >= 0xc0) width += .6;
        else if (c < 0x80) {
            if (View(" ijlI.:,;'!|").find(c) != View::npos) width += .28;
            else if (View("frt()[]{}-").find(c) != View::npos) width += .35;
            else if (View("WMmw@%").find(c) != View::npos) width += .85;
            else if (c >= 'A' && c <= 'Z') width += .68;
            else width += .55;
            if (bold) width += .025;
        }
    }
    return width;
}

void textBox(Shape& s, const Style& style, Point cursor) {
    const auto& m = style.matrix;
    const auto& a = style.props;
    const double sx = std::hypot(m.xx, m.yx), sy = std::hypot(m.xy, m.yy);
    require(sx > 0 && sy > 0 && m.xx * m.yy > m.xy * m.yx);
    s.rotation = std::atan2(m.yx, m.xx) / Rad;
    s.textScale = sx / sy;
    s.kind = Kind::Text;
    require(s.text.size() <= 32768);
    s.fontSize = style.fontSize * sy;
    require(s.fontSize >= .02 && s.fontSize <= 4096);
    auto family = get(a, "font-family");
    family = trim(family.substr(0, family.find(',')));
    require(family.size() <= 255);
    if (family.size() >= 2 && (family.front() == '\'' || family.front() == '"'))
        family = family.substr(1, family.size() - 2);
    s.family = family.empty() || family == "sans-serif" ? "Arial" : family;
    const auto weight = get(a, "font-weight");
    s.bold = weight == "bold" || weight == "600" || weight == "700" || weight == "800" || weight == "900";
    s.italic = get(a, "font-style") == "italic";
    const auto align = get(a, "text-anchor");
    s.anchor = align == "middle" ? Anchor::Middle : align == "end" ? Anchor::End : Anchor::Start;
    const auto origin = mapped(m, cursor);
    s.w = (textWidth(s.text, s.bold) * 1.06 + .25) * s.fontSize * s.textScale;
    s.h = 1.3 * s.fontSize;
    const double dx = s.w * (s.anchor == Anchor::End ? -.5 : s.anchor == Anchor::Middle ? 0 : .5);
    const double dy = s.h / 2 - s.fontSize;
    s.x = origin.x + (m.xx * dx - m.yx * dy) / sx - s.w / 2;
    s.y = origin.y + (m.yx * dx + m.xx * dy) / sx - s.h / 2;
}

// Preserve the outline of a rotated or skewed rectangle or ellipse as a path.
void outline(Shape& s, Point lo, Point hi, double rx, double ry) {
    const double left = lo.x, right = hi.x, top = lo.y, bottom = hi.y;
    const double k = 0.5522847498307936;
    const double u = rx * (1 - k), v = ry * (1 - k);
    const Point start{left + rx, top};
    s.path.push_back({'M', start, {}, {}});
    const auto line = [&](Point end) {
        const Point prev = s.path.back().end;
        if (prev.x != end.x || prev.y != end.y) s.path.push_back({'L', end, {}, {}});
    };
    line({right - rx, top});
    if (rx && ry) s.path.push_back({'C', {right, top + ry}, {right - u, top}, {right, top + v}});
    line({right, bottom - ry});
    if (rx && ry) s.path.push_back({'C', {right - rx, bottom}, {right, bottom - v}, {right - u, bottom}});
    line({left + rx, bottom});
    if (rx && ry) s.path.push_back({'C', {left, bottom - ry}, {left + u, bottom}, {left, bottom - v}});
    line({left, top + ry});
    if (rx && ry) s.path.push_back({'C', start, {left, top + v}, {left + u, top}});
    s.path.push_back({'Z', start, {}, {}});
    s.kind = Kind::Path;
}

// Display supports simple SVG selectors (tag, ID, classes and descendants).
// For editable export, refuse stylesheets just as other unrepresentable effects.
struct Rule {
    std::vector<View> selectors;
    Attrs values;
    unsigned specificity = 0;
};

bool matches(const Node& node, View selector) {
    const auto tag = selector.substr(0, selector.find_first_of(".#"));
    if (!tag.empty() && tag != "*" && tag != node.name) return false;
    selector.remove_prefix(tag.size());
    while (!selector.empty()) {
        const auto type = selector.front();
        selector.remove_prefix(1);
        const auto key = selector.substr(0, selector.find_first_of(".#"));
        const auto it = node.attributes.find(type == '#' ? "id" : "class");
        if (key.empty() || it == node.attributes.end()) return false;
        if (type == '#') {
            if (it->second != key) return false;
        } else {
            const View classes = it->second;
            size_t pos = 0;
            for (;;) {
                pos = classes.find_first_not_of(Spaces, pos);
                if (pos == View::npos) return false;
                const auto end = classes.find_first_of(Spaces, pos);
                if (classes.substr(pos, end - pos) == key) break;
                pos = end;
            }
        }
        selector.remove_prefix(key.size());
    }
    return true;
}

class Reader {
    Document& doc;
    const bool strict;
    std::unordered_map<View, const Node*> ids;
    std::unordered_map<const Node*, const Node*> parents;
    std::vector<Rule> rules;
    double width, height;
    size_t nodes = 0, points = 0, chars = 0, checks = 0;

    void stylesheet(View css) {
        while (!css.empty()) {
            const auto open = css.find('{'), close = css.find('}', open);
            if (close == View::npos) break;
            auto selectors = css.substr(0, open);
            const auto comment = selectors.rfind("*/");
            if (comment != View::npos) selectors.remove_prefix(comment + 2);
            const auto body = css.substr(open + 1, close - open - 1);
            while (!selectors.empty()) {
                const auto comma = selectors.find(',');
                const auto key = selectors.substr(0, comma);
                limit(key.size() <= 1024 && rules.size() < 4096);
                limit((chars += body.size()) <= 1000000);
                Rule rule;
                for (size_t pos = 0; (pos = key.find_first_not_of(Spaces, pos)) != View::npos;) {
                    const auto end = key.find_first_of(Spaces, pos);
                    const auto token = key.substr(pos, end - pos);
                    rule.selectors.emplace_back(token);
                    if (token.find_first_of("#.*") != 0) ++rule.specificity;
                    for (char c : token) {
                        if (c == '#') rule.specificity += 1000000;
                        if (c == '.') rule.specificity += 1000;
                    }
                    pos = end;
                }
                if (!rule.selectors.empty()) {
                    declarations(rule.values, body);
                    rules.push_back(std::move(rule));
                }
                if (comma == View::npos) break;
                selectors.remove_prefix(comma + 1);
            }
            css.remove_prefix(close + 1);
        }
    }

    bool applies(const Rule& rule, const Node* node) {
        limit(++checks <= 10000000);
        if (!matches(*node, rule.selectors.back())) return false;
        for (size_t i = rule.selectors.size() - 1; i > 0; --i) {
            do {
                limit(++checks <= 10000000);
                node = parents.at(node);
                if (!node) return false;
            } while (!matches(*node, rule.selectors[i - 1]));
        }
        return true;
    }

    Attrs attributes(const Node& node) {
        Attrs a;
        for (const auto& entry : node.attributes)
            a[entry.first] = trim(entry.second);
        if (!a.count("href") && a.count("xlink:href")) a["href"] = a["xlink:href"];
        for (const auto& rule : rules)
            if (applies(rule, &node))
                for (const auto& item : rule.values) a[item.first] = item.second;
        const auto style = get(a, "style");
        declarations(a, style);
        return a;
    }

    void index(const Node& node, const Node* parent = nullptr) {
        limit(++nodes <= 50000);
        if (!strict) {
            parents.emplace(&node, parent);
            require(node.index == doc.elements.size());
            doc.elements.push_back({node.name, node, parent ? parent->index : 0, {}});
        }
        if (node.name == "style") {
            require(!strict);
            stylesheet(node.text);
        }
        const auto id = node.attributes.find("id");
        if (id != node.attributes.end()) ids.emplace(id->second, &node);
        for (const auto& child : node.children) index(child, &node);
    }

    const Node& reference(View href) const {
        require(!href.empty() && href.front() == '#');
        auto it = ids.find(href.substr(1));
        require(it != ids.end());
        return *it->second;
    }

    const Node& paintServer(View url) const {
        require(url.compare(0, 4, "url(") == 0 && url.back() == ')');
        auto target = trim(url.substr(4, url.size() - 5));
        if (target.size() >= 2 && (target[0] == '\'' || target[0] == '"') && target.back() == target[0])
            target = target.substr(1, target.size() - 2);
        return reference(target);
    }

    // Office arrows inherit the line color and follow its direction.
    void arrow(Shape& s, View url) {
        if (url == "none") return;
        const auto& marker = paintServer(url);
        require(marker.name == "marker" && marker.children.size() == 1);
        require(s.kind == Kind::Line || (!strict && s.kind == Kind::Path && s.path.size() >= 2));
        const auto& child = marker.children.front();
        const auto a = attributes(child);
        if (child.name == "polygon") {
            require(numbers(get(a, "points"), 6).size() == 6);
        } else {
            std::vector<PathCommand> p;
            require(child.name == "path" && parsePath(get(a, "d"), p) &&
                    (p.size() == 3 || (p.size() == 4 && p[3].type == 'Z')) &&
                    p[1].type == 'L' && p[2].type == 'L');
        }
        s.arrow = true;
    }

    void gradient(Shape& s, View url, const Matrix& m) {
        const auto& node = paintServer(url);
        s.radial = !strict && node.name == "radialGradient";
        require(s.radial || node.name == "linearGradient");
        auto a = attributes(node);
        const auto* source = &node;
        if (a.count("href")) {
            const auto& base = reference(a["href"]);
            require(base.name == node.name || (!strict &&
                    (base.name == "linearGradient" || base.name == "radialGradient")));
            for (const auto& entry : attributes(base)) a.insert(entry);
            if (source->children.empty()) source = &base;
        }
        const bool user = get(a, "gradientUnits") == "userSpaceOnUse";
        require(!strict || (!user && !a.count("gradientTransform")));
        Matrix local;
        if (a.count("gradientTransform")) transform(local, a["gradientTransform"]);
        const auto endpoint = [&](View x, View y, View defaultX, View defaultY) {
            Point p = mapped(local, {length(get(a, x, defaultX), user ? width : 1),
                                     length(get(a, y, defaultY), user ? height : 1)});
            if (user) {
                p = mapped(m, p);
                p.x = s.w ? (p.x - s.x) / s.w : 0;
                p.y = s.h ? (p.y - s.y) / s.h : 0;
            } else {
                if (m.xx < 0) p.x = 1 - p.x;
                if (m.yy < 0) p.y = 1 - p.y;
            }
            return p;
        };
        if (s.radial) {
            s.gradientStart = endpoint("cx", "cy", "50%", "50%");
            const double radius = length(get(a, "r", "50%"), user ? std::hypot(width, height) / std::sqrt(2.) : 1);
            Matrix axes;
            if (user) axes = m;
            axes.append(local);
            s.gradientEnd = {radius * std::hypot(axes.xx, axes.xy) / (user && s.w ? s.w : 1),
                             radius * std::hypot(axes.yx, axes.yy) / (user && s.h ? s.h : 1)};
            require(s.gradientEnd.x > 0 && s.gradientEnd.y > 0);
        } else {
            s.gradientStart = endpoint("x1", "y1", "0", "0");
            s.gradientEnd = endpoint("x2", "y2", "100%", "0");
            s.angle = std::atan2(s.gradientEnd.y - s.gradientStart.y, s.gradientEnd.x - s.gradientStart.x) / Rad;
            if (s.angle < 0) s.angle += 360;
        }
        for (const auto p : {s.gradientStart, s.gradientEnd})
            require(std::abs(p.x) <= MaxCoordinate && std::abs(p.y) <= MaxCoordinate);
        for (const auto& child : source->children) {
            if (!strict && child.name != "stop") continue;
            require(child.name == "stop" && s.gradient.size() < 128);
            limit(++points <= 200000);
            const auto stop = attributes(child);
            const double previous = s.gradient.empty() ? 0 : s.gradient.back().offset;
            const double offset = std::clamp(length(get(stop, "offset", "0")), previous, 1.);
            double alpha = opacity(stop, "stop-opacity");
            auto rgb = color(get(stop, "stop-color", "black"), alpha);
            require(!rgb.empty());
            s.gradient.push_back({offset, std::move(rgb), alpha});
        }
        require(!s.gradient.empty());
        if (s.gradient.size() == 1) s.gradient.push_back(s.gradient.front());
        s.fill = s.gradient.front().color;
    }

    void add(Shape s, const Style& style) {
        limit(doc.shapes.size() < 10000);
        s.element = style.element;
        s.opacity = style.localOpacity;
        if (!strict) {
            const auto& tag = doc.elements[s.element].name;
            s.editablePath = tag == "path" || tag == "line" || tag == "polyline" || tag == "polygon";
        }
        const auto& p = style.props;
        const auto& m = style.matrix;
        if (!s.path.empty()) {
            points += s.path.size();
            limit(points <= 200000);
            mapPath(s, m);
        }
        require(s.w <= MaxCoordinate && s.h <= MaxCoordinate);
        const auto paint = [&](View key, View fallback) {
            auto value = get(p, key, fallback);
            return value == "currentColor" ? get(p, "color", "black") : value;
        };
        s.fillOpacity = style.alpha * opacity(p, "fill-opacity");
        s.strokeOpacity = style.alpha * opacity(p, "stroke-opacity");
        if (s.kind != Kind::Line) {
            auto fill = paint("fill", "black");
            try {
                if (fill.compare(0, 4, "url(") == 0) gradient(s, fill, m);
                else s.fill = color(fill, s.fillOpacity);
            } catch (const Unsupported&) {
                if (strict) throw;
                doc.partial = true;
                s.fill.clear();
                s.gradient.clear();
                s.radial = false;
            }
        }
        try {
            s.stroke = color(paint("stroke", "none"), s.strokeOpacity);
        } catch (const Unsupported&) {
            if (strict) throw;
            doc.partial = true;
        }
        const double scale = std::sqrt(std::abs(m.xx * m.yy - m.xy * m.yx));
        const double diagonal = std::hypot(width, height) / std::sqrt(2.);
        s.strokeWidth = length(get(p, "stroke-width", "1"), diagonal, style.fontSize) * scale;
        require(s.strokeWidth >= 0 && s.strokeWidth <= 2000);
        if (!s.strokeWidth) s.stroke.clear();
        // Keep transparent objects in the editable view so the user can
        // restore their paint without losing the current selection.
        if (strict && s.fill.empty() && s.stroke.empty()) return;
        if (strict && !clipPolygon(s, doc.width, doc.height)) return;
        const auto marker = get(p, "marker-end", "none");
        if (marker != "none") {
            try {
                arrow(s, marker);
            } catch (const Unsupported&) {
                if (strict) throw;
                doc.partial = true;
            }
        }
        s.evenOdd = get(p, "fill-rule") == "evenodd";
        const auto dash = get(p, "stroke-dasharray", "none");
        if (dash != "none") {
            const auto separators = " ,\t\n\r";
            for (size_t pos = 0; (pos = dash.find_first_not_of(separators, pos)) != View::npos;) {
                const auto end = dash.find_first_of(separators, pos);
                const double n = length(dash.substr(pos, end - pos), diagonal, style.fontSize) * scale;
                require(n >= 0 && n <= MaxCoordinate && s.dashArray.size() < 256);
                s.dashArray.push_back(n);
                if (n > 0) s.dashed = true;
                if (end == View::npos) break;
                pos = end;
            }
            if (!s.dashed) s.dashArray.clear();
        }
        s.roundCap = get(p, "stroke-linecap") == "round";
        if (!strict || doc.shapes.empty() || !joinArrow(doc.shapes.back(), s))
            doc.shapes.push_back(std::move(s));
    }

    void text(const Node& node, const Style& style, const Attrs& a, Point& cursor, int depth) {
        require(!strict || node.children.empty());
        require(depth < 64);
        if (a.count("x")) cursor.x = length(get(a, "x"), width, style.fontSize);
        if (a.count("y")) cursor.y = length(get(a, "y"), height, style.fontSize);
        cursor.x += length(get(a, "dx", "0"), width, style.fontSize);
        cursor.y += length(get(a, "dy", "0"), height, style.fontSize);
        const auto run = [&](View content) {
            Shape s;
            s.text = get(style.props, "xml:space") == "preserve" ? content : trim(content);
            if (s.text.empty()) return;
            chars += s.text.size();
            limit(chars <= 1000000);
            textBox(s, style, cursor);
            cursor.x += textWidth(s.text, s.bold) * style.fontSize;
            add(std::move(s), style);
        };
        size_t pos = 0;
        for (const auto& child : node.children) {
            require(child.textOffset >= pos && child.textOffset <= node.text.size());
            run(View(node.text).substr(pos, child.textOffset - pos));
            pos = child.textOffset;
            if (child.name != "tspan" && child.name != "a") continue;
            auto inherited = style;
            auto props = attributes(child);
            if (get(props, "display") == "none") continue;
            inherited.apply(props);
            text(child, inherited, props, cursor, depth + 1);
        }
        run(View(node.text).substr(pos));
    }

    void visit(const Node& node, Style style, int depth) {
        limit(++nodes <= 100000);
        require(depth < 64);
        const auto& kind = node.name;
        if (kind == "defs" || kind == "title" || kind == "desc" || kind == "metadata" ||
            kind == "linearGradient" || kind == "marker" || kind == "style" ||
            (!strict && kind == "radialGradient")) return;
        const auto a = attributes(node);
        if (get(a, "display") == "none") return;
        for (auto key : {"clip-path", "mask", "filter", "marker", "marker-start", "marker-mid"}) {
            if (get(a, key, "none") == "none") continue;
            require(!strict);
            doc.partial = true;
        }
        style.apply(a);
        // A use instance owns all geometry expanded from its reference. Never
        // redirect a change to the shared definition or another instance.
        if (!strict && !style.instance) {
            style.element = node.index;
            style.localOpacity = opacity(a, "opacity");
            doc.elements[node.index].matrix = style.matrix;
        }
        if (kind == "g" || (kind == "svg" && depth == 0) ||
            (!strict && (kind == "a" || kind == "svg" || kind == "switch"))) {
            for (const auto& child : node.children) {
                try {
                    visit(child, style, depth + 1);
                } catch (const Unsupported&) {
                    if (strict) throw;
                    doc.partial = true;
                }
            }
            return;
        }
        auto& m = style.matrix;
        const auto X = [&](View key) { return length(get(a, key, "0"), width, style.fontSize); };
        const auto Y = [&](View key) { return length(get(a, key, "0"), height, style.fontSize); };
        if (kind == "use") {
            style.instance = true;
            m.translate(X("x"), Y("y"));
            visit(reference(get(a, "href")), style, depth + 1);
            return;
        }
        if ((strict && style.alpha == 0) || get(style.props, "visibility") == "hidden") return;
        Shape s;
        if (kind == "path") {
            require(parsePath(get(a, "d"), s.path));
        } else if (kind == "line") {
            s.path = {{'M', {X("x1"), Y("y1")}, {}, {}}, {'L', {X("x2"), Y("y2")}, {}, {}}};
        } else if (kind == "polyline" || kind == "polygon") {
            const auto values = numbers(get(a, "points"), 400000);
            require(values.size() >= 4 && values.size() % 2 == 0);
            for (size_t i = 0; i < values.size(); i += 2)
                s.path.push_back({i ? 'L' : 'M', {values[i], values[i + 1]}, {}, {}});
            if (kind == "polygon") s.path.push_back({'Z', s.path.front().end, {}, {}});
        } else if (kind == "text") {
            Point cursor;
            text(node, style, a, cursor, depth);
            return;
        } else {
            Point lo, hi;
            double rx, ry;
            if (kind == "rect") {
                s.kind = Kind::Rectangle;
                lo = {X("x"), Y("y")};
                hi = {lo.x + X("width"), lo.y + Y("height")};
                rx = std::min(a.count("rx") ? X("rx") : Y("ry"), (hi.x - lo.x) / 2);
                ry = std::min(a.count("ry") ? Y("ry") : X("rx"), (hi.y - lo.y) / 2);
                if (rx <= 0 || ry <= 0) rx = ry = 0;
            } else if (kind == "ellipse" || kind == "circle") {
                s.kind = Kind::Ellipse;
                if (kind == "circle") rx = ry = length(get(a, "r", "0"), std::hypot(width, height) / std::sqrt(2.));
                else { rx = X("rx"); ry = Y("ry"); }
                lo = {X("cx") - rx, Y("cy") - ry};
                hi = {X("cx") + rx, Y("cy") + ry};
            } else throw Unsupported{};
            if (hi.x <= lo.x || hi.y <= lo.y) return;
            if (std::abs(m.xy) >= 1e-8 || std::abs(m.yx) >= 1e-8 ||
                (s.kind == Kind::Rectangle && std::abs(std::abs(rx * m.xx) - std::abs(ry * m.yy)) > 1e-8)) {
                outline(s, lo, hi, rx, ry);
            } else {
                lo = mapped(m, lo);
                hi = mapped(m, hi);
                s.x = std::min(lo.x, hi.x);
                s.y = std::min(lo.y, hi.y);
                s.w = std::abs(hi.x - lo.x);
                s.h = std::abs(hi.y - lo.y);
                if (!s.w || !s.h) return;
                if (s.kind == Kind::Rectangle) s.radius = std::abs(rx * m.xx);
            }
        }
        add(std::move(s), style);
    }

public:
    Reader(Document& out, bool strict) : doc(out), strict(strict), width(out.width), height(out.height) {}

    void run(const Node& root) {
        require(root.name == "svg" && !(strict && root.hasDoctype));
        index(root);
        std::stable_sort(rules.begin(), rules.end(), [](const Rule& a, const Rule& b) {
            return a.specificity < b.specificity;
        });
        Style style;
        const auto a = attributes(root);
        if (a.count("viewBox")) {
            const auto v = numbers(get(a, "viewBox"), 4);
            require(v.size() == 4 && v[2] > 0 && v[3] > 0);
            const auto aspect = get(a, "preserveAspectRatio", "xMidYMid meet");
            const double sx = width / v[2], sy = height / v[3];
            auto& m = style.matrix;
            if (aspect == "none") m.scale(sx, sy);
            else {
                const double scale = aspect.find("slice") != View::npos ? std::max(sx, sy) : std::min(sx, sy);
                const auto align = [&](View min, View max) {
                    return aspect.find(min) != View::npos ? 0. : aspect.find(max) != View::npos ? 1. : .5;
                };
                m.translate((width - scale * v[2]) * align("xMin", "xMax"),
                            (height - scale * v[3]) * align("YMin", "YMax"));
                m.scale(scale, scale);
            }
            m.translate(-v[0], -v[1]);
            width = v[2];
            height = v[3];
        }
        doc.viewport = style.matrix;
        visit(root, std::move(style), 0);
        require(!strict || !doc.shapes.empty());
    }
};

} // namespace

bool parse(const SvgXml::Node& root, double width, double height, Document& drawing, bool strict) {
    if (!(width > 0 && width <= MaxCoordinate && height > 0 && height <= MaxCoordinate)) return false;
    Document out{width, height, {}, false, {}, {}};
    try {
        Reader(out, strict).run(root);
    } catch (const Unsupported&) {
        return false;
    } catch (const Limit&) {
        return false;
    }
    drawing = std::move(out);
    return true;
}

bool parse(std::string_view svg, double width, double height, Document& drawing) {
    Node root;
    return svg.size() <= 16 * 1024 * 1024 && SvgXml::parse(svg, root) && parse(root, width, height, drawing, true);
}

void applyStyle(std::unordered_map<std::string, std::string>& attributes, std::string_view style) {
    Attrs parsed;
    declarations(parsed, style);
    // The style can be a slice of a value that the declarations overwrite.
    std::vector<std::pair<std::string, std::string>> owned(parsed.begin(), parsed.end());
    for (auto& [key, value] : owned) attributes.insert_or_assign(std::move(key), std::move(value));
}

bool validColor(std::string_view text) {
    double alpha = 1;
    try {
        color(text, alpha);
        return true;
    } catch (const Unsupported&) {
        return false;
    }
}

std::string escape(std::string_view text) {
    std::string result;
    for (char c : text) {
        switch (c) {
        case '&': result += "&amp;"; break;
        case '<': result += "&lt;"; break;
        case '>': result += "&gt;"; break;
        case '"': result += "&quot;"; break;
        case '\'': result += "&apos;"; break;
        default: result += c; break;
        }
    }
    return result;
}

} // namespace Drawing
