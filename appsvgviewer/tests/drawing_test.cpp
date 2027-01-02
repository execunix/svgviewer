/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "drawing.h"
#include "svgdoc.h"

#include "svgxml.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <string_view>

namespace {

using namespace Drawing;

void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "drawing_test: %s\n", message);
        std::exit(EXIT_FAILURE);
    }
}

// Read the stored drawing part, skipping the ZIP headers and relationship files.
std::string officeXml(const Document& drawing) {
    const auto zip = officeDrawing(drawing);
    size_t pos = 0;
    while (pos + 30 <= zip.size() && zip.compare(pos, 4, "PK\x03\x04") == 0) {
        const auto word = [&](size_t offset) -> size_t {
            const auto* bytes = reinterpret_cast<const unsigned char*>(zip.data() + pos + offset);
            return bytes[0] + 256 * bytes[1];
        };
        check(word(8) == 0, "uncompressed clipboard entry");
        const size_t size = word(18) + (word(20) << 16);
        const size_t start = pos + 30 + word(26) + word(28);
        check(start <= zip.size() && size <= zip.size() - start, "clipboard entry bounds");
        if (zip.compare(pos + 30, word(26), "clipboard/drawings/drawing1.xml") == 0)
            return zip.substr(start, size);
        pos = start + size;
    }
    return {};
}

void checkXml(const std::string& xml, std::initializer_list<const char*> expected) {
    SvgXml::Node root;
    check(SvgXml::parse(xml, root), "well-formed clipboard XML");
    for (auto token : expected) check(xml.find(token) != std::string::npos, token);
}

void checkSample(const char* path) {
    SvgDoc svg;
    Document doc;
    std::string source, error;
    check(svg.load(path, error) && svg.svgData(source, error), "read sample SVG");
    check(parse(source, svg.width(), svg.height(), doc), "parse sample SVG");
    check(doc.shapes.size() == 102, "expand nested trees and omit the tree outside the page");
    for (const auto& s : doc.shapes)
        check(s.x >= -1e-6 && s.y >= -1e-6 && s.x + s.w <= doc.width + 1e-6 &&
              s.y + s.h <= doc.height + 1e-6, "trim polygons at the page edges");
    const auto& sky = doc.shapes.front();
    check(sky.kind == Kind::Rectangle && sky.gradient.size() == 3 &&
          sky.gradient[1].offset == .51 && sky.gradient[1].color == "FFE4AD", "three-stop sky gradient");
    checkXml(officeXml(doc), {"<a:grpSp>", "<a:sp>", "<a:custGeom", "<a:cubicBezTo", "<a:gradFill"});
    checkXml(openDrawing(doc), {"<draw:g>", "<draw:rect ", "<draw:ellipse ", "<draw:path ", "<draw:gradient "});
}

void checkDiagram() {
    const std::string svg = u8"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 120 60'>"
        "<g transform='translate(5 3)' fill='#abc'><rect width='90' height='25'/>"
        "<path stroke='#abc' d='M10 35H50'/><path d='M55 35l-8-4v8Z'/>"
        "<text x='45' y='18' font-weight='bold' text-anchor='middle'>\ud55c\uae00 &amp; &lt;PPT&gt;</text>"
        "</g></svg>";
    Document doc;
    check(parse(svg, 240, 120, doc) && doc.shapes.size() == 3, "rectangle, arrow and editable text");
    const auto& rect = doc.shapes.front();
    check(rect.x == 10 && rect.y == 6 && rect.w == 180 && rect.h == 50, "viewBox and group transform");
    check(doc.shapes[1].kind == Kind::Line && doc.shapes[1].arrow, "combine line and arrowhead");
    const auto& text = doc.shapes.back();
    check(text.kind == Kind::Text && text.text == u8"\ud55c\uae00 & <PPT>" && text.fill == "AABBCC" &&
          text.bold && text.anchor == Anchor::Middle, "Unicode text and inherited style");
    const char* escaped = u8"\ud55c\uae00 &amp; &lt;PPT&gt;";
    checkXml(officeXml(doc), {"<a:tailEnd ", "<a:txSp>", "<a:useSpRect", "<a:t>", escaped});
    checkXml(openDrawing(doc), {"draw:marker-end=", "<draw:text-box>", "<text:span ", escaped});
    const std::string marker = "<svg><defs><marker id='tip' orient='auto'>"
        "<path d='M0 0L10 5L0 10Z'/></marker></defs>"
        "<line x1='100' y1='40' x2='10' y2='40' stroke='black' marker-end='url(#tip)'/></svg>";
    check(parse(marker, 120, 60, doc) && doc.shapes.size() == 1 && doc.shapes[0].arrow, "marker arrow");
    checkXml(officeXml(doc), {"<a:cxnSp>", "flipH=\"1\"", "<a:tailEnd "});
}

void checkPaths() {
    std::vector<PathCommand> path;
    check(parsePath(std::string_view("M1 2L3 45", 8), path) && path.size() == 2 && path.back().end.y == 4,
          "stop at the path view boundary");
    check(!parsePath({}, path) && path.size() == 2 && path.back().end.y == 4, "empty path leaves output intact");
    check(parsePath("m1 2 3 0h2v1q3 6 6 0t6 0z", path) && path.size() == 7, "implicit and relative path");
    check(path[1].type == 'L' && path[3].end.x == 6 && path[3].end.y == 3 &&
          path[4].type == 'C' && path[4].control1.y == 7 && path[5].control1.y == -1 &&
          path[6].type == 'Z' && path[6].end.x == 1 && path[6].end.y == 2, "smooth curve and close");
    check(parsePath("M0 0A10 10 0 0 1 20 0", path) && path.size() == 3 &&
          path[1].type == 'C' && std::abs(path[1].end.y + 10) < 1e-6, "arc to cubics");
    check(!parsePath("M0 0L1", path) && !parsePath("M0 0Z2", path), "reject malformed paths");
}

void checkStringViews() {
    check(validColor(std::string_view("#ABc!", 4)) && !validColor({}), "bounded and empty colors");
    check(escape(std::string_view("hi<more", 3)) == "hi&lt;", "escape only the requested bytes");
    std::unordered_map<std::string, std::string> attrs{
        {"style", "style:changed; font:bold 12px Long Family Name; fill:#123456!"}};
    auto style = std::string_view(attrs.at("style"));
    style.remove_suffix(1);
    applyStyle(attrs, style);
    check(attrs.at("style") == "changed" && attrs.at("font-family") == "Long Family Name" &&
          attrs.at("font-weight") == "bold" && attrs.at("fill") == "#123456", "style can overwrite its source");

    Document doc;
    {
        std::string xml = "<svg><text x='100' y='100' font-family='&quot;Long Family Name&quot;, Sans'>"
                          "Long text with &amp; entities</text></svg>!";
        check(parse(std::string_view(xml.data(), xml.size() - 1), 960, 540, doc), "bounded SVG document");
        xml.assign(xml.size(), '?');
    }
    check(doc.shapes.size() == 1 && doc.shapes[0].family == "Long Family Name" &&
          doc.shapes[0].text == "Long text with & entities", "document owns decoded text and font family");
    {
        SvgXml::Node root;
        check(SvgXml::parse("<svg><style>.long-selector-name{fill:#abc;stroke:#123456}</style>"
                            "<defs><rect id='long-reference-name' class='long-selector-name' width='20' height='5' "
                            "style='style:changed;stroke-width:2'/></defs><use href='#long-reference-name'/></svg>",
                            root) && parse(root, 100, 100, doc, false), "CSS and inline styles on referenced shapes");
    }
    check(doc.shapes.size() == 1 && doc.shapes[0].fill == "AABBCC" && doc.shapes[0].stroke == "123456" &&
          doc.shapes[0].strokeWidth == 2, "style results survive XML tree destruction");
}

void checkUnsupported() {
    Document doc;
    for (auto item : {"<image href='photo.png'/>", "<circle r='2' filter='url(#blur)'/>",
                      "<use id='loop' href='#loop'/>"}) {
        const std::string svg = std::string("<svg><rect width='2' height='2'/>") + item + "</svg>";
        check(!parse(svg, 10, 10, doc) && doc.shapes.empty(), "avoid partial conversions");
    }
}

} // namespace

int main(int argc, char** argv) {
    checkSample(argc > 1 ? argv[1] : "res/Alpine.svg");
    checkDiagram();
    checkPaths();
    checkStringViews();
    checkUnsupported();
    SvgXml::Node root;
    check(!SvgXml::parse("<svg><text>&invalid;</text></svg>", root), "reject bad XML entities");
    check(!SvgXml::parse("<svg><g></svg>", root), "reject mismatched closing tags");
    check(!SvgXml::parse("<!DOCTYPE svg [<!ENTITY a 'value'>]><svg/>", root, true), "reject custom DTD");
    check(SvgXml::parse("<svg><!--ignore--><text>&#x41;<![CDATA[<b>]]></text></svg>", root) &&
          root.children.size() == 1 && root.children[0].text == "A<b>", "character references and CDATA");
    std::puts("drawing_test: passed");
}
