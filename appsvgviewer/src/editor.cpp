/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "editor.h"
#include "svgdoc.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <map>
#include <set>
#include <string_view>
#include <utility>

namespace {

using Drawing::Document;
using Drawing::Element;
using Drawing::Matrix;
using Drawing::Point;
using Drawing::Shape;
using View = std::string_view;
using Ids = std::vector<size_t>;
constexpr double Rad = 3.141592653589793 / 180.;
constexpr auto Spaces = " \t\r\n";

struct Invalid { const char* reason; };
void check(bool ok, const char* message) {
    if (!ok) throw Invalid{message};
}

std::string number(double n) {
    check(std::isfinite(n) && std::abs(n) <= 1000000., "Value is outside the SVG coordinate range.");
    if (std::abs(n) < 1e-12) return "0";
    char buf[48];
    const auto result = std::to_chars(buf, buf + sizeof(buf), n, std::chars_format::general, 14);
    check(result.ec == std::errc{}, "Invalid SVG coordinate.");
    return std::string(buf, result.ptr);
}

double numeric(View s) {
    check(!s.empty(), "Enter a finite number.");
    double n;
    const auto result = std::from_chars(s.data(), s.data() + s.size(), n);
    check(result.ec == std::errc{} && result.ptr == s.data() + s.size() && std::isfinite(n),
          "Enter a finite number.");
    return n;
}

std::string coords(Point p) { return number(p.x) + " " + number(p.y); }

Matrix inverse(const Matrix& m) {
    const double d = m.xx * m.yy - m.xy * m.yx;
    check(std::isfinite(d) && d != 0, "Cannot edit a collapsed transform.");
    return {m.yy / d, -m.yx / d, -m.xy / d, m.xx / d,
            (m.xy * m.y0 - m.yy * m.x0) / d, (m.yx * m.x0 - m.xx * m.y0) / d};
}

std::string matrix(const Matrix& m) {
    return "matrix(" + number(m.xx) + "," + number(m.yx) + "," + number(m.xy) + "," +
           number(m.yy) + "," + number(m.x0) + "," + number(m.y0) + ")";
}

EditBox boxOf(const Shape& shape) {
    const double c = std::abs(std::cos(shape.rotation * Rad)), s = std::abs(std::sin(shape.rotation * Rad));
    const double w = c * shape.w + s * shape.h, h = s * shape.w + c * shape.h;
    return {shape.x + (shape.w - w) / 2, shape.y + (shape.h - h) / 2, w, h};
}

EditBox merge(EditBox a, EditBox b) {
    const double x = std::min(a.x, b.x), y = std::min(a.y, b.y);
    return {x, y, std::max(a.x + a.w, b.x + b.w) - x, std::max(a.y + a.h, b.y + b.h) - y};
}

size_t outer(const Document& doc, size_t id) {
    for (size_t p = doc.elements[id].parent; p; p = doc.elements[p].parent)
        if (doc.elements[p].name == "g") id = p;
    return id;
}

// Each XML subtree occupies a contiguous source range. Selection roots are
// sorted and disjoint, so a single predecessor search also covers descendants.
size_t owner(const Document& doc, const Ids& roots, size_t id) {
    auto it = std::upper_bound(roots.begin(), roots.end(), id);
    if (it == roots.begin()) return 0;
    const size_t root = *--it;
    return doc.elements[id].source.begin < doc.elements[root].source.end ? root : 0;
}

std::map<size_t, EditBox> boxes(const Document& doc, const Ids& roots) {
    std::map<size_t, EditBox> result;
    for (const auto& shape : doc.shapes) {
        const auto id = owner(doc, roots, shape.element);
        if (!id) continue;
        const auto box = boxOf(shape);
        auto [it, added] = result.emplace(id, box);
        if (!added) it->second = merge(it->second, box);
    }
    return result;
}

const SvgXml::Attribute* attribute(const Element& e, View key) {
    for (const auto& a : e.source.ranges)
        if (a.name == key) return &a;
    return nullptr;
}

View value(View xml, const Element& e, View key) {
    const auto* a = attribute(e, key);
    return a ? xml.substr(a->begin, a->end - a->begin) : View{};
}

std::string prefix(View xml, const Element& e) {
    const auto pos = e.source.begin + 1;
    const auto end = xml.find_first_of(" \t\r\n/>:", pos);
    return xml[end] == ':' ? std::string(xml.substr(pos, end - pos + 1)) : "";
}

View trim(View text) {
    const size_t start = text.find_first_not_of(Spaces);
    if (start == View::npos) return {};
    return text.substr(start, text.find_last_not_of(Spaces) - start + 1);
}

// Make non-overlapping replacements in the original byte stream. This avoids
// reconstructing groups, style sheets, definitions or unsupported XML.
struct Patch {
    struct Change {
        size_t begin, end;
        std::string text;
        size_t select;
    };
    const Document& page;
    const std::string& xml;
    std::vector<Change> changes;
    Ids targets;
    bool css = false;

    Patch(const SvgDoc& doc, Ids selection) : page(doc.drawing()), xml(doc.xml()), targets(std::move(selection)) {
        css = std::any_of(page.elements.begin(), page.elements.end(),
                          [](const Element& e) { return e.name == "style"; });
    }

    void replace(size_t begin, size_t end, std::string text, size_t select = View::npos) {
        changes.push_back({begin, end, std::move(text), select});
    }

    void remove(const Element& e) { replace(e.source.begin, e.source.end, {}); }

    void set(const Element& e, View key, View text, bool presentation = false) {
        if (presentation) {
            const auto* style = attribute(e, "style");
            const auto body = value(xml, e, "style");
            size_t begin = View::npos, end = 0;
            for (size_t i = 0; i < body.size();) {
                const size_t stop = std::min(body.size(), body.find(';', i));
                const auto pair = body.substr(i, stop - i);
                const auto colon = pair.find(':');
                if (colon != View::npos && trim(pair.substr(0, colon)) == key) {
                    begin = i + colon + 1;
                    end = stop;
                }
                i = stop + 1;
            }
            if (begin != View::npos) {
                replace(style->begin + begin, style->begin + end, Drawing::escape(text));
                return;
            }
            if (css || (key.find("font-") == 0 && body.find("font:") != View::npos)) {
                std::string declaration = style ? ";" : "";
                declaration += key;
                declaration += ':';
                declaration += text;
                if (style) replace(style->end, style->end, Drawing::escape(declaration));
                else set(e, "style", declaration);
                return;
            }
        }
        if (const auto* a = attribute(e, key)) {
            replace(a->begin, a->end, Drawing::escape(text));
        } else {
            const size_t end = e.source.openEnd - (e.source.end == e.source.openEnd ? 2 : 1);
            std::string attr = " ";
            attr += key;
            attr += "=\"";
            attr += Drawing::escape(text);
            attr += '"';
            replace(end, end, std::move(attr));
        }
    }

    void transform(size_t id, const Matrix& delta) {
        const auto& e = page.elements[id];
        // Apply a document-space change in the parent's coordinate system.
        auto m = inverse(page.elements[e.parent].matrix);
        m.append(delta);
        m.append(e.matrix);
        set(e, "transform", matrix(m), true);
    }

    std::string apply(Ids& insertions, size_t begin = 0, size_t end = View::npos) {
        std::stable_sort(changes.begin(), changes.end(), [](const auto& a, const auto& b) {
            return a.begin < b.begin || (a.begin == b.begin && a.end < b.end);
        });
        std::string output;
        end = std::min(end, xml.size());
        for (const auto& change : changes) {
            check(change.begin >= begin && change.end <= end, "Conflicting SVG changes.");
            output.append(xml, begin, change.begin - begin);
            if (change.select != View::npos) insertions.push_back(output.size() + change.select);
            output += change.text;
            begin = change.end;
        }
        output.append(xml, begin, end - begin);
        return output;
    }
};

} // namespace

void SvgEditor::reset() {
    clear();
    history.clear();
    future.clear();
    serial = revision = saved = 0;
}

const Document& SvgEditor::drawing() const { return doc.drawing(); }
const Ids& SvgEditor::selection() const { return indices; }

bool SvgEditor::selected(size_t index) const {
    return std::binary_search(indices.begin(), indices.end(), index);
}

void SvgEditor::clear() {
    indices.clear();
    roots.clear();
    message.clear();
}

void SvgEditor::selectElements(Ids targets) {
    clear();
    const auto& page = drawing();
    std::sort(targets.begin(), targets.end());
    for (const auto id : targets) {
        if (id && id < page.elements.size() && !owner(page, roots, id)) roots.push_back(id);
    }
    Ids visible;
    for (size_t i = 0; i < page.shapes.size(); ++i) {
        const auto id = owner(page, roots, page.shapes[i].element);
        if (!id) continue;
        indices.push_back(i);
        if (visible.empty() || visible.back() != id) visible.push_back(id);
    }
    roots.swap(visible);
}

void SvgEditor::select(size_t index, bool toggle, bool deep) {
    const auto& page = drawing();
    if (index >= page.shapes.size()) {
        if (!toggle) clear();
        return;
    }
    const auto leaf = page.shapes[index].element;
    const auto id = deep ? leaf : outer(page, leaf);
    Ids targets = toggle ? roots : Ids{};
    const auto current = owner(page, targets, id);
    if (current) {
        targets.erase(std::find(targets.begin(), targets.end(), current));
        if (deep && current != id) {
            for (const auto i : indices) {
                const auto child = page.shapes[i].element;
                if (child != id && owner(page, roots, child) == current) targets.push_back(child);
            }
        }
    } else targets.push_back(id);
    selectElements(std::move(targets));
}

void SvgEditor::selectIn(EditBox box, bool additive) {
    Ids targets = additive ? roots : Ids{};
    Ids all;
    for (const auto& shape : drawing().shapes) all.push_back(outer(drawing(), shape.element));
    for (const auto& [id, b] : boxes(drawing(), all))
        if (box.x <= b.x && box.y <= b.y && box.x + box.w >= b.x + b.w && box.y + box.h >= b.y + b.h)
            targets.push_back(id);
    selectElements(std::move(targets));
}

void SvgEditor::selectAll() {
    Ids all;
    for (const auto& shape : drawing().shapes) all.push_back(outer(drawing(), shape.element));
    selectElements(std::move(all));
}

EditBox SvgEditor::bounds(size_t index) const {
    const auto& shapes = drawing().shapes;
    return index < shapes.size() ? boxOf(shapes[index]) : EditBox{};
}

EditBox SvgEditor::bounds() const {
    if (indices.empty()) return {};
    auto result = bounds(indices.front());
    for (size_t i = 1; i < indices.size(); ++i) result = merge(result, bounds(indices[i]));
    return result;
}

bool SvgEditor::modified() const { return revision != saved; }
void SvgEditor::markSaved() { saved = revision; }

template<class F> bool SvgEditor::edit(F operation) {
    try {
        check(doc.valid(), "Open an SVG to edit.");
        Patch patch(doc, roots);
        operation(patch);
        message.clear(); // The operation may borrow the previous error text.
        Ids insertions;
        auto xml = patch.apply(insertions);
        if (xml == doc.xml()) return false;
        SvgDoc next;
        if (!next.setXml(std::move(xml), message)) return false;
        check(!next.partial() || doc.partial(), "This change would hide unsupported SVG content.");
        if (!insertions.empty()) {
            patch.targets.clear();
            const auto& elements = next.drawing().elements;
            for (const auto position : insertions) {
                auto found = std::lower_bound(elements.begin(), elements.end(), position,
                    [](const Element& e, size_t offset) { return e.source.begin < offset; });
                check(found != elements.end() && found->source.begin == position, "Cannot locate the new object.");
                patch.targets.push_back(static_cast<size_t>(found - elements.begin()));
            }
        }
        // Publish only the fully reparsed result. Keep the tab's file name and
        // move the original bytes into history without copying the document.
        history.push_back({std::move(doc.source), roots, revision});
        future.clear();
        doc.source = std::move(next.source);
        doc.page = std::move(next.page);
        revision = ++serial;
        selectElements(std::move(patch.targets));
        size_t bytes = 0;
        for (const auto& item : history) bytes += item.xml.size();
        while (history.size() > 1 && (history.size() > 100 || bytes > 64 * 1024 * 1024)) {
            bytes -= history.front().xml.size();
            history.pop_front();
        }
        return true;
    } catch (const Invalid& error) {
        message = error.reason;
        return false;
    }
}

bool SvgEditor::restore(std::deque<State>& from, std::deque<State>& to) {
    if (from.empty()) {
        message = "No more changes in this direction.";
        return false;
    }
    auto& state = from.back();
    SvgDoc next;
    if (!next.setXml(state.xml, message)) return false;
    to.push_back({std::move(doc.source), roots, revision});
    doc.source = std::move(next.source);
    doc.page = std::move(next.page);
    revision = state.revision;
    selectElements(std::move(state.targets));
    from.pop_back();
    return true;
}

bool SvgEditor::undo() { return restore(history, future); }
bool SvgEditor::redo() { return restore(future, history); }

bool SvgEditor::move(double dx, double dy) {
    return edit([&](Patch& p) {
        check(!roots.empty(), "Select an object to move.");
        if (dx || dy)
            for (auto id : roots) p.transform(id, {1, 0, 0, 1, dx, dy});
    });
}

bool SvgEditor::resize(EditBox box) {
    return edit([&](Patch& p) {
        check(!roots.empty(), "Select an object to resize.");
        auto old = bounds();
        const auto scale = [](double before, double after) {
            if (before == 0) return 1.;
            check(after > 0, "Width and height must be positive.");
            return after / before;
        };
        const auto x = scale(old.w, box.w), y = scale(old.h, box.h);
        for (auto id : roots) p.transform(id, {x, 0, 0, y, box.x - x * old.x, box.y - y * old.y});
    });
}

bool SvgEditor::rotate(double degrees) {
    return edit([&](Patch& p) {
        check(!roots.empty(), "Select an object to rotate.");
        const auto box = bounds();
        const double x = box.x + box.w / 2, y = box.y + box.h / 2;
        const double c = std::cos(degrees * Rad), s = std::sin(degrees * Rad);
        for (auto id : roots) p.transform(id, {c, s, -s, c, x - c * x + s * y, y - s * x - c * y});
    });
}

bool SvgEditor::align(EditAlign direction) {
    return edit([&](Patch& p) {
        check(roots.size() >= 2, "Select at least two objects to align.");
        const auto all = bounds();
        for (const auto& [id, box] : boxes(drawing(), roots)) {
            double x = 0, y = 0;
            switch (direction) {
            case EditAlign::Left: x = all.x - box.x; break;
            case EditAlign::HCenter: x = all.x - box.x + (all.w - box.w) / 2; break;
            case EditAlign::Right: x = all.x - box.x + all.w - box.w; break;
            case EditAlign::Top: y = all.y - box.y; break;
            case EditAlign::VCenter: y = all.y - box.y + (all.h - box.h) / 2; break;
            case EditAlign::Bottom: y = all.y - box.y + all.h - box.h; break;
            }
            if (x || y) p.transform(id, {1, 0, 0, 1, x, y});
        }
    });
}

bool SvgEditor::erase() {
    return edit([&](Patch& p) {
        check(!roots.empty(), "Select an object to delete.");
        for (auto id : roots) p.remove(p.page.elements[id]);
        p.targets.clear();
    });
}

bool SvgEditor::group() {
    return edit([&](Patch& p) {
        check(roots.size() >= 2, "Select two or more objects in the same group.");
        const auto& elements = p.page.elements;
        const size_t parent = elements[roots.front()].parent;
        const auto tag = prefix(p.xml, elements[parent]) + "g";
        std::string group = "<" + tag + ">";
        for (auto id : roots) {
            const auto& e = elements[id];
            check(e.parent == parent, "Grouping requires objects with the same parent.");
            group.append(p.xml, e.source.begin, e.source.end - e.source.begin);
            if (id != roots.back()) p.remove(e);
        }
        group += "</" + tag + ">";
        const auto& last = elements[roots.back()].source;
        p.replace(last.begin, last.end, std::move(group), 0);
    });
}

namespace {

// Read only the opening tag, using the XML reader to decode quoted values.
std::unordered_map<std::string, std::string> properties(const Patch& p, const Element& e) {
    auto tag = p.xml.substr(e.source.begin, e.source.openEnd - e.source.begin);
    if (e.source.openEnd != e.source.end) tag.insert(tag.size() - 1, "/");
    SvgXml::Node node;
    check(SvgXml::parse(tag, node), "Cannot read the group properties.");
    auto& attrs = node.attributes;
    if (auto it = attrs.find("style"); it != attrs.end()) {
        auto style = std::move(it->second);
        attrs.erase(it);
        Drawing::applyStyle(attrs, style);
    }
    return std::move(attrs);
}

double alpha(View value) {
    value = trim(value);
    if (!value.empty() && value.back() == '%') return numeric(value.substr(0, value.size() - 1)) / 100.;
    return numeric(value);
}

} // namespace

bool SvgEditor::ungroup() {
    return edit([&](Patch& p) {
        check(!roots.empty(), "Select a group to ungroup.");
        const auto& elements = p.page.elements;
        for (auto id : roots) {
            const auto& group = elements[id];
            check(group.name == "g", "Select a group to ungroup.");
            const auto& s = group.source;
            p.replace(s.begin, s.openEnd, {});
            p.replace(s.close, s.end, {});
            // Flatten only attributes with a known inheritance rule. Do not
            // delete filters, masks or custom group metadata accidentally.
            auto props = properties(p, group);
            const bool transformed = props.erase("transform") != 0;
            const bool named = props.count("id") || props.count("class");
            check(!named || !p.css, "Cannot remove a group targeted by CSS.");
            props.erase("id");
            props.erase("class");
            static const std::set<View> inherited{
                "fill", "stroke", "color", "fill-opacity", "stroke-opacity", "stroke-width",
                "stroke-linecap", "stroke-dasharray", "stroke-linejoin", "fill-rule", "opacity",
                "font-size", "font-family", "font-weight", "font-style", "text-anchor",
                "xml:space", "marker-end", "visibility"
            };
            for (const auto& item : props)
                check(inherited.count(item.first), "Ungrouping would discard group attributes or effects.");
            for (size_t j = id + 1; j < elements.size() && elements[j].source.begin < s.end; ++j) {
                const auto& child = elements[j];
                if (child.parent != id) continue;
                const size_t at = child.source.begin;
                p.replace(at, at, {}, 0);
                if (transformed) {
                    auto local = inverse(elements[group.parent].matrix);
                    local.append(child.matrix);
                    p.set(child, "transform", matrix(local), true);
                }
                if (props.empty()) continue;
                auto own = properties(p, child);
                for (const auto& [key, v] : props) {
                    if (!own.count(key)) p.set(child, key, v);
                    else if (key == "opacity")
                        p.set(child, key, number(alpha(v) * alpha(own[key])), true);
                }
            }
        }
    });
}

bool SvgEditor::duplicate() {
    return edit([&](Patch& p) {
        check(!roots.empty(), "Select objects to duplicate.");
        const auto& elements = p.page.elements;
        std::set<std::string> used;
        std::map<View, std::string> copies; // Keys refer to the unchanged source XML.
        for (const auto& e : elements)
            if (attribute(e, "id")) used.emplace(value(p.xml, e, "id"));
        for (size_t id = 1; id < elements.size(); ++id) {
            if (!owner(p.page, roots, id)) continue;
            const auto old = value(p.xml, elements[id], "id");
            if (old.empty()) continue;
            auto next = std::string(old) + "-copy";
            for (int n = 2; used.count(next); ++n) next = std::string(old) + "-copy" + std::to_string(n);
            copies.emplace(old, next);
            used.insert(std::move(next));
        }
        Patch clone(doc, {});
        for (auto id : roots) {
            const auto& src = elements[id].source;
            clone.changes.clear();
            clone.transform(id, {1, 0, 0, 1, 10, 10});
            for (size_t j = id; j < elements.size() && elements[j].source.begin < src.end; ++j) {
                for (const auto& attr : elements[j].source.ranges) {
                    const auto raw = value(p.xml, elements[j], attr.name);
                    if (attr.name == "id" && !raw.empty()) {
                        clone.replace(attr.begin, attr.end, copies.at(raw));
                    } else if ((attr.name == "href" || attr.name == "xlink:href") && !raw.empty() && raw[0] == '#') {
                        const auto it = copies.find(raw.substr(1));
                        if (it != copies.end()) clone.replace(attr.begin + 1, attr.end, it->second);
                    } else {
                        for (size_t k = 0; (k = raw.find("url(#", k)) != View::npos;) {
                            const auto end = raw.find(')', k + 5);
                            if (end == View::npos) break;
                            const auto it = copies.find(raw.substr(k + 5, end - k - 5));
                            if (it != copies.end()) clone.replace(attr.begin + k + 5, attr.begin + end, it->second);
                            k = end + 1;
                        }
                    }
                }
            }
            Ids unused;
            p.replace(src.end, src.end, clone.apply(unused, src.begin, src.end), 0);
        }
    });
}

namespace {

void validateProperty(View name, View text) {
    check(!text.empty() && text.size() <= 4096 && text.find_first_of(";{}") == View::npos,
          "Invalid property value.");
    bool valid = false;
    if (name == "fill" || name == "stroke") {
        valid = Drawing::validColor(text);
    } else if (name == "opacity" || name == "fill-opacity" || name == "stroke-opacity") {
        const auto n = numeric(text);
        valid = n >= 0 && n <= 1;
    } else if (name == "stroke-width") {
        const auto n = numeric(text);
        valid = n >= 0 && n <= 2000;
    } else if (name == "font-size") {
        const auto n = numeric(text);
        valid = n >= .02 && n <= 4096;
    } else if (name == "font-weight") {
        valid = text == "bold" || text == "normal" ||
                (text.size() == 3 && text[0] >= '1' && text[0] <= '9' && text.substr(1) == "00");
    } else if (name == "font-style") {
        valid = text == "italic" || text == "normal";
    } else if (name == "text-anchor") {
        valid = text == "start" || text == "middle" || text == "end";
    } else if (name == "stroke-linecap") {
        valid = text == "round" || text == "butt" || text == "square";
    } else if (name == "stroke-dasharray") {
        valid = text == "none" || text.find_first_not_of("0123456789., \t") == View::npos;
    } else if (name == "fill-rule") {
        valid = text == "evenodd" || text == "nonzero";
    } else if (name == "font-family") valid = text.size() <= 255;
    check(valid, "Unsupported property or invalid value.");
}

} // namespace

bool SvgEditor::setProperty(View name, View text) {
    return edit([&](Patch& p) {
        check(!indices.empty(), "Select an object to edit.");
        if (name == "text") {
            check(indices.size() == 1 && p.page.shapes[indices.front()].kind == Drawing::Kind::Text,
                  "Select one text object.");
            const auto& e = p.page.elements[p.page.shapes[indices.front()].element];
            const auto& s = e.source;
            check(e.name == "text" && p.xml.find('<', s.openEnd) == s.close,
                  "Only plain text can be edited without changing its structure.");
            check(!trim(text).empty() && text.size() <= 32768, "Enter non-empty text.");
            p.replace(s.openEnd, s.close, Drawing::escape(text));
            return;
        }
        validateProperty(name, text);
        size_t prev = 0;
        for (auto i : indices) {
            const auto& shape = p.page.shapes[i];
            if (shape.element == prev) continue;
            prev = shape.element;
            const auto& e = p.page.elements[shape.element];
            if (name.find("font-") == 0 || name == "text-anchor")
                check(shape.kind == Drawing::Kind::Text, "Select text objects for this property.");
            if (name == "stroke-width" || name == "font-size") {
                const auto& m = e.matrix;
                const double scale = name == "stroke-width" ? std::sqrt(std::abs(m.xx * m.yy - m.xy * m.yx))
                                                            : std::hypot(m.xy, m.yy);
                p.set(e, name, number(numeric(text) / scale), true);
            } else p.set(e, name, text, true);
        }
    });
}

bool SvgEditor::setPoint(size_t command, int part, Point point) {
    return edit([&](Patch& p) {
        check(indices.size() == 1, "Select one path.");
        const auto& shape = p.page.shapes[indices.front()];
        check(shape.editablePath && command < shape.path.size() && part >= 0 && part <= 2,
              "This object has no editable path node.");
        const auto& e = p.page.elements[shape.element];
        auto path = shape.path;
        const auto inv = inverse(e.matrix);
        if (path[command].type == 'Z')
            while (command && path[command].type != 'M') --command;
        auto& c = path[command];
        check(!part || c.type == 'C', "Only cubic curves have control handles.");
        (part == 1 ? c.control1 : part == 2 ? c.control2 : c.end) = point;
        if (e.name == "line") {
            const auto local = inv.apply(point);
            p.set(e, command ? "x2" : "x1", number(local.x));
            p.set(e, command ? "y2" : "y1", number(local.y));
            return;
        }
        const bool commands = e.name == "path";
        std::string data;
        for (const auto& item : path) {
            if (!data.empty()) data += ' ';
            if (commands) data += item.type;
            if (item.type == 'Z') continue;
            if (item.type == 'C') data += coords(inv.apply(item.control1)) + " " + coords(inv.apply(item.control2)) + " ";
            data += coords(inv.apply(item.end));
        }
        p.set(e, commands ? "d" : "points", data);
    });
}

bool SvgEditor::create(EditTool tool, Point a, Point b) {
    return edit([&](Patch& p) {
        const auto& root = p.page.elements.front();
        const auto ns = prefix(p.xml, root);
        const auto m = inverse(root.matrix);
        const double w = std::abs(b.x - a.x), h = std::abs(b.y - a.y);
        const auto pair = [](const char* key, double n) { return " " + std::string(key) + "=\"" + number(n) + "\""; };
        const bool line = tool == EditTool::Line || tool == EditTool::Path;
        check(tool == EditTool::Text || (line ? w || h : w && h), "Drag to draw a non-empty object.");
        std::string node = "<" + ns;
        if (tool == EditTool::Rectangle) {
            node += "rect" + pair("x", std::min(a.x, b.x)) + pair("y", std::min(a.y, b.y)) +
                    pair("width", w) + pair("height", h);
        } else if (tool == EditTool::Ellipse) {
            node += "ellipse" + pair("cx", (a.x + b.x) / 2) + pair("cy", (a.y + b.y) / 2) +
                    pair("rx", w / 2) + pair("ry", h / 2);
        } else if (tool == EditTool::Line) {
            node += "line" + pair("x1", a.x) + pair("y1", a.y) + pair("x2", b.x) + pair("y2", b.y);
        } else if (tool == EditTool::Path) {
            const auto step = (b.x - a.x) / 3;
            node += "path d=\"M" + coords(a) + " C" + coords({a.x + step, a.y}) + " " +
                    coords({b.x - step, b.y}) + " " + coords(b) + "\"";
        } else {
            check(tool == EditTool::Text, "Select a drawing tool.");
            node += "text" + pair("x", a.x) + pair("y", a.y);
        }
        if (m.xx != 1 || m.yy != 1 || m.xy || m.yx || m.x0 || m.y0) node += " transform=\"" + matrix(m) + "\"";
        if (tool == EditTool::Text) node += " font-size=\"20\" fill=\"#19324A\">Text</" + ns + "text>";
        else node += std::string(" fill=\"") + (line ? "none" : "#CEE4FA") +
                     "\" stroke=\"#2563AA\" stroke-width=\"2\"/>";
        const auto& src = root.source;
        if (src.end == src.openEnd) p.replace(src.end - 2, src.end, ">" + node + "</" + ns + "svg>", 1);
        else p.replace(src.close, src.close, std::move(node), 0);
    });
}

bool SvgEditor::selectionSvg(std::string& xml, std::string& error) const {
    error.clear();
    try {
        check(!indices.empty(), "Select an object to copy.");
        Patch p(doc, roots);
        const auto& elements = drawing().elements;
        std::vector<bool> keep(elements.size()), whole(elements.size());
        const auto retain = [&](size_t id) {
            whole[id] = true;
            for (; !keep[id]; id = elements[id].parent) keep[id] = true;
        };
        keep[0] = true;
        for (size_t id : roots) retain(id);
        std::set<View> references;
        for (size_t i = 1; i < elements.size(); ++i) {
            const auto& e = elements[i];
            const auto& tag = e.name;
            if (tag == "defs" || tag == "style" || tag == "linearGradient" || tag == "radialGradient" ||
                tag == "marker" || tag == "symbol" || tag == "clipPath" || tag == "mask" ||
                tag == "filter" || tag == "pattern") retain(i);
            if (tag == "use") {
                auto href = value(p.xml, e, "href");
                if (href.empty()) href = value(p.xml, e, "xlink:href");
                if (!href.empty() && href[0] == '#') references.insert(href.substr(1));
            }
        }
        const auto& svg = elements.front();
        if (prefix(p.xml, svg).empty() && !attribute(svg, "xmlns"))
            p.set(svg, "xmlns", "http://www.w3.org/2000/svg");
        bool relative = false;
        for (size_t i = 1; i < elements.size(); ++i) {
            const auto& e = elements[i];
            if (whole[e.parent]) whole[i] = keep[i] = true;
            if (!keep[i]) {
                if (!keep[e.parent]) continue;
                const auto& range = e.source;
                // A use reference can point to a visible sibling outside defs.
                bool referenced = false;
                for (size_t j = i; !references.empty() && j < elements.size() &&
                     elements[j].source.begin < range.end; ++j) {
                    if (references.count(value(p.xml, elements[j], "id"))) {
                        referenced = true;
                        break;
                    }
                }
                if (referenced) {
                    const auto tag = prefix(p.xml, elements.front()) + "defs";
                    p.replace(range.begin, range.begin, "<" + tag + ">");
                    p.replace(range.end, range.end, "</" + tag + ">");
                } else p.remove(e);
            } else {
                for (const auto* key : {"x","y","cx","cy","r","rx","ry","width","height","x1","y1","x2","y2"})
                    if (value(p.xml, e, key).find('%') != View::npos && e.name != "linearGradient" &&
                        e.name != "radialGradient") relative = true;
            }
        }
        // Percentage geometry depends on the original viewport. Otherwise crop
        // the viewBox to the selection and keep its physical size at 96 dpi.
        if (!relative) {
            auto box = bounds();
            double margin = 0;
            for (auto i : indices) {
                const auto& s = p.page.shapes[i];
                if (!s.stroke.empty()) margin = std::max(margin, s.strokeWidth * (s.arrow ? 2 : .5));
            }
            const auto m = inverse(p.page.viewport);
            const auto origin = m.apply({box.x - margin, box.y - margin});
            const double w = std::max(1., box.w + 2 * margin), h = std::max(1., box.h + 2 * margin);
            const auto& root = elements.front();
            p.set(root, "width", number(w));
            p.set(root, "height", number(h));
            p.set(root, "viewBox", coords(origin) + " " + coords({w * m.xx, h * m.yy}));
            p.set(root, "preserveAspectRatio", "none");
        }
        Ids unused;
        xml = p.apply(unused);
        return true;
    } catch (const Invalid& e) {
        error = e.reason;
        return false;
    }
}
