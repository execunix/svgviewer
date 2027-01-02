/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "editor.h"
#include "svgdoc.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string_view>

namespace {

void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "editor_test: %s\n", message);
        std::exit(EXIT_FAILURE);
    }
}

bool nearValue(double a, double b) { return std::abs(a - b) < 1e-5; }

void transformedDocument() {
    SvgDoc doc;
    std::string error;
    const std::string untouched = "<!-- Keep this. -->\n<metadata><custom:item data='&amp;'/></metadata>";
    const std::string xml = "<?xml version='1.0'?>\n<svg xmlns='http://www.w3.org/2000/svg' xmlns:custom='urn:custom' "
                            "width='400' height='200' viewBox='0 0 200 100'>" + untouched +
                            "<g transform='translate(20 10) scale(2)'>"
                            "<rect x='3' y='4' width='20' height='5' style='fill:#abc;stroke:#000'/>"
                            "<circle cx='35' cy='7' r='3'/></g><image href='external.png'/></svg>";
    check(doc.setXml(xml, error) && doc.partial(), "open partially supported SVG");
    SvgEditor ed(doc);
    ed.select(0);
    check(ed.selection().size() == 2, "select group");
    ed.select(0, false, true);
    check(ed.selection().size() == 1 && nearValue(ed.bounds().x, 52), "deep selection");
    const auto other = ed.bounds(1);
    check(ed.move(10, -4) && nearValue(ed.bounds().x, 62) && nearValue(ed.bounds().y, 32),
          "move in document space under nested viewBox and transforms");
    check(nearValue(ed.bounds(1).x, other.x), "sibling unchanged");
    check(ed.modified() && ed.undo() && !ed.modified() && doc.xml() == xml, "undo restores exact input");
    check(ed.redo() && ed.modified(), "redo restores edit");
    check(ed.setProperty("fill", "#f032b4") && ed.drawing().shapes[0].fill == "F032B4", "inline style");
    check(ed.setProperty("stroke-width", "4") && nearValue(ed.drawing().shapes[0].strokeWidth, 4),
          "document line width");
    check(ed.setProperty("opacity", "0.65") && nearValue(ed.drawing().shapes[0].opacity, .65), "opacity");
    check(doc.xml().find(untouched) != std::string::npos &&
          doc.xml().find("<image href='external.png'/>") != std::string::npos, "preserve omitted XML");
    check(ed.resize({10, 15, 70, 12}) && nearValue(ed.bounds().w, 70) &&
          nearValue(ed.bounds().h, 12), "resize in document space");
    check(ed.rotate(90) && nearValue(ed.bounds().h, 70) && nearValue(ed.bounds().w, 12), "rotate rectangle");
    ed.markSaved();
    check(!ed.modified() && ed.undo() && ed.modified() && ed.redo() && !ed.modified(), "history save point");
    check(ed.undo() && ed.move(5, 0) && ed.modified() && !ed.redo(), "new edit discards redo");
    const auto before = doc.xml();
    check(!ed.resize({0, 0, -1, 2}) && doc.xml() == before && !ed.error().empty(), "atomic failed edit");
}

void objects() {
    SvgDoc doc;
    std::string error, xml;
    check(doc.setXml("<svg xmlns='http://www.w3.org/2000/svg' width='240' height='180'/>", error),
          "empty self-closing SVG");
    SvgEditor ed(doc);
    check(ed.create(EditTool::Rectangle, {12, 14}, {42, 34}) &&
          ed.create(EditTool::Ellipse, {70, 60}, {110, 100}) &&
          ed.create(EditTool::Line, {15, 120}, {140, 120}), "create geometry");
    ed.selectIn({0, 0, 114, 104});
    check(ed.selection().size() == 2 && !ed.selected(2), "marquee");
    check(ed.align(EditAlign::Left) && nearValue(ed.bounds(0).x, ed.bounds(1).x), "align left");
    check(ed.group() && ed.selection().size() == 2, "group selection");
    ed.clear();
    ed.select(0);
    check(ed.selected(1) && ed.duplicate() && ed.drawing().shapes.size() == 5, "duplicate group");
    check(ed.erase() && ed.drawing().shapes.size() == 3 && ed.selection().empty(), "delete duplicate");
    ed.select(1);
    check(ed.ungroup(), "ungroup");
    ed.select(1);
    check(ed.selection().size() == 1, "members independent");
    ed.select(2, true);
    check(ed.selection().size() == 2, "toggle second selection");
    ed.select(2, true);
    check(ed.selection().size() == 1 && ed.selected(1), "toggle off");
    check(ed.create(EditTool::Path, {20, 10}, {100, 80}), "create path");
    check(ed.setPoint(1, 1, {32, 41}) && ed.setPoint(1, 0, {121, 68}), "edit Bezier control and endpoint");
    const auto& c = ed.drawing().shapes.back().path.at(1);
    check(c.type == 'C' && nearValue(c.control1.x, 32) && nearValue(c.end.y, 68), "persist path coordinates");
    check(ed.create(EditTool::Text, {110, 105}, {174, 126}), "create text");
    const std::string label = u8"\ud55c\uae00 <A> & \"B\"";
    check(ed.setProperty("text", label) && ed.setProperty("font-size", "18") &&
          ed.setProperty("font-family", "Arial") && ed.setProperty("font-weight", "bold") &&
          ed.setProperty("font-style", "italic"), "edit text and font");
    check(ed.rotate(30) && ed.selectionSvg(xml, error), "copy rotated text");
    SvgDoc fragment;
    check(fragment.setXml(xml, error) && fragment.drawing().shapes.size() == 1, "selection only");
    Drawing::Document clipboard;
    check(Drawing::parse(xml, fragment.width(), fragment.height(), clipboard) && clipboard.shapes.size() == 1,
          "convert edited selection to shapes");
    const auto& text = clipboard.shapes.front();
    check(text.text == label && text.bold && text.italic && text.family == "Arial" && nearValue(text.rotation, 30),
          "rotation and formatting survive clipboard");
    check(Drawing::officeDrawing(clipboard).find("rot=\"1800000\"") != std::string::npos &&
          Drawing::openDrawing(clipboard).find("draw:transform=\"rotate(") != std::string::npos,
          "Office and ODF rotation");
    ed.selectAll();
    check(ed.selection().size() == 5, "select all");
}

void sourcePreservation() {
    SvgDoc doc;
    SvgEditor ed(doc);
    std::string error;
    const std::string complex = "<svg><g transform='translate(12 5)' style='fill:#125;opacity:.8'>"
                                "<path d='M1 2 C3 4 5 6 7 8'/><text y='20'>A<tspan>B</tspan>C</text>"
                                "</g></svg>";
    check(doc.setXml(complex, error), "mixed text document");
    ed.select(1, false, true);
    check(ed.selection().size() == 3 && !ed.setProperty("text", "D") && doc.xml() == complex,
          "protect nested text runs");
    ed.select(0, false, true);
    check(ed.setPoint(1, 2, {33, 44}), "edit transformed control point");
    const auto pt = ed.drawing().shapes.front().path.at(1).control2;
    check(nearValue(pt.x, 33) && nearValue(pt.y, 44), "map edited point through parent");
    check(ed.undo() && doc.xml() == complex, "restore original path");
    ed.select(0);
    check(ed.ungroup() && nearValue(ed.bounds(0).x, 13) &&
          ed.drawing().shapes.front().fill == "112255", "ungroup preserves matrix and inherited paint");
    ed.select(0);
    check(ed.setProperty("opacity", "0") && ed.selected(0) && ed.setProperty("opacity", "1"),
          "restore invisible object");
    check(doc.setXml("<svg><defs><rect id='tile-copy' width='3' height='4'/></defs><g id='g'>"
                     "<linearGradient id='tile-background-paint'><stop stop-color='red'/></linearGradient>"
                     "<rect id='tile' fill='url(#tile-background-paint)' width='20' height='20'/>"
                     "<use href='#tile' x='30'/></g></svg>", error), "reference inside group");
    ed.reset();
    ed.select(0);
    check(ed.duplicate() && doc.xml().find("href='#tile-copy2'") != std::string::npos &&
          doc.xml().find("url(#tile-background-paint-copy)") != std::string::npos &&
          ed.drawing().shapes.size() == 4 && ed.selection().size() == 2, "clone internal references");
}

void propertyViews() {
    SvgDoc doc;
    std::string error;
    check(doc.setXml("<svg><style>text{fill:black}</style><text transform='scale(2)'>A</text></svg>", error),
          "text with stylesheet");
    SvgEditor ed(doc);
    ed.select(0);
    constexpr std::string_view size = "font-size:189";
    check(ed.setProperty(size.substr(0, 9), size.substr(10, 2)) &&
          nearValue(ed.drawing().shapes.front().fontSize, 18), "bounded number in transformed text");
    std::string family = "Example & Company;ignored";
    check(ed.setProperty("font-family", std::string_view(family).substr(0, family.find(';'))),
          "append a bounded CSS property");
    family.clear();
    check(ed.undo() && ed.redo() && ed.drawing().shapes.front().family == "Example & Company" &&
          doc.xml().find("font-family:Example &amp; Company") != std::string::npos, "history owns escaped property");
    check(!ed.setProperty("font-size", {}) && !ed.error().empty(), "reject an empty view");
    const auto reason = ed.error();
    check(ed.setProperty("text", ed.error()) && ed.drawing().shapes.front().text == reason,
          "consume borrowed text before clearing the editor message");
}

void referencesAndSave() {
    SvgDoc doc;
    std::string error, xml;
    const std::string defs = "<defs><rect id='unit' width='20' height='15'/></defs>";
    check(doc.setXml("<svg width='200' height='120'>" + defs +
                     "<use href='#unit' x='10' y='8'/><use href='#unit' x='100'/></svg>", error), "open instances");
    SvgEditor ed(doc);
    ed.select(0, false, true);
    check(ed.move(4, 0) && nearValue(ed.bounds().x, 14) && nearValue(ed.bounds(1).x, 100) &&
          doc.xml().find(defs) != std::string::npos, "move a single instance");
    check(ed.selectionSvg(xml, error) && xml.find(defs) != std::string::npos, "selection retains definitions");

    namespace fs = std::filesystem;
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto folder = fs::temp_directory_path() / ("editor-" + std::to_string(stamp));
    check(fs::create_directory(folder), "test folder");
    const auto file = folder / fs::u8path(u8"\ub3c4\ud615.svg");
    check(!doc.saveAs(file.u8string() + "z", error) && !error.empty(), "reject SVGZ output");
    check(doc.saveAs(file.u8string(), error) && doc.path() == file.u8string(), "save UTF-8 path");
    ed.markSaved();
    check(ed.move(8, 2) && doc.saveAs(file.u8string(), error), "replace existing SVG");
    SvgDoc copy;
    check(copy.load(file.u8string(), error) && copy.xml() == doc.xml(), "round trip exact XML");
    check(!doc.saveAs((folder / "missing" / "view.svg").u8string(), error) &&
          doc.path() == file.u8string() && doc.xml() == copy.xml(), "failed save preserves document");
    check(fs::remove(file) && fs::remove(folder), "no leftover staging files");
}

} // namespace

int main() {
    transformedDocument();
    objects();
    sourcePreservation();
    propertyViews();
    referencesAndSave();
    std::puts("editor_test: passed");
}
