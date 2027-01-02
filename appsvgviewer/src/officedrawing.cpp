/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "drawing.h"

#include <zlib.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <locale>
#include <sstream>
#include <string_view>

namespace Drawing {
namespace {

// Art::GVML ClipFormat is an Open Packaging Conventions package, not a
// presentation. All five parts are in memory and use ordinary stored ZIP entries.
class Package {
    std::string bytes, directory;
    unsigned count = 0;

    static void word(std::string& s, uint32_t n) {
        s += static_cast<char>(n);
        s += static_cast<char>(n >> 8);
    }
    static void dword(std::string& s, uint32_t n) {
        word(s, n);
        word(s, n >> 16);
    }

public:
    void add(std::string_view name, std::string_view data) {
        const auto offset = static_cast<uint32_t>(bytes.size());
        const auto size = static_cast<uint32_t>(data.size());
        const auto crc = crc32(0, reinterpret_cast<const Bytef*>(data.data()), size);
        dword(bytes, 0x04034b50);
        dword(directory, 0x02014b50);
        word(directory, 20);
        for (auto* s : {&bytes, &directory}) {
            word(*s, 20);
            dword(*s, 0); // No flags or compression.
            dword(*s, 0x00210000); // 1980-01-01
            dword(*s, crc);
            dword(*s, size);
            dword(*s, size);
            word(*s, static_cast<uint32_t>(name.size()));
            word(*s, 0);
        }
        directory.append(10, '\0');
        dword(directory, offset);
        directory += name;
        bytes += name;
        bytes += data;
        ++count;
    }

    std::string finish() {
        const auto offset = static_cast<uint32_t>(bytes.size());
        bytes += directory;
        dword(bytes, 0x06054b50);
        dword(bytes, 0);
        word(bytes, count);
        word(bytes, count);
        dword(bytes, static_cast<uint32_t>(directory.size()));
        dword(bytes, offset);
        word(bytes, 0);
        return std::move(bytes);
    }
};

constexpr auto Main = "http://schemas.openxmlformats.org/drawingml/2006/main";
constexpr auto Canvas = "http://schemas.openxmlformats.org/drawingml/2006/lockedCanvas";

std::string relationship(std::string_view type, std::string_view target) {
    std::string xml = "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
                      "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/";
    xml += type;
    xml += "\" Target=\"";
    xml += target;
    xml += "\"/></Relationships>";
    return xml;
}

// Supply a complete theme for Office. Shapes carry explicit colors and fonts.
std::string theme() {
    std::ostringstream out;
    out << "<a:theme xmlns:a=\"" << Main << "\" name=\"SVG\"><a:themeElements><a:clrScheme name=\"SVG\">";
    const char* colors[] = {"000000", "FFFFFF", "19324A", "F1F5F9", "4D89BA", "339481",
                            "ED7D31", "A5A5A5", "FFC000", "70AD47", "0563C1", "954F72"};
    int i = 0;
    for (auto tag : {"dk1", "lt1", "dk2", "lt2", "accent1", "accent2", "accent3", "accent4",
                     "accent5", "accent6", "hlink", "folHlink"})
        out << "<a:" << tag << "><a:srgbClr val=\"" << colors[i++] << "\"/></a:" << tag << ">";
    out << "</a:clrScheme><a:fontScheme name=\"SVG\">";
    for (auto tag : {"majorFont", "minorFont"})
        out << "<a:" << tag << "><a:latin typeface=\"Arial\"/><a:ea typeface=\"Malgun Gothic\"/>"
               "<a:cs typeface=\"Arial\"/></a:" << tag << ">";
    out << "</a:fontScheme><a:fmtScheme name=\"SVG\">";
    constexpr std::string_view paint = "<a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill>";
    for (std::string_view tag : {"fillStyleLst", "lnStyleLst", "effectStyleLst", "bgFillStyleLst"}) {
        out << "<a:" << tag << ">";
        for (int j = 0; j < 3; ++j) {
            if (tag == "lnStyleLst") out << "<a:ln>" << paint << "</a:ln>";
            else if (tag == "effectStyleLst") out << "<a:effectStyle><a:effectLst/></a:effectStyle>";
            else out << paint;
        }
        out << "</a:" << tag << ">";
    }
    out << "</a:fmtScheme></a:themeElements></a:theme>";
    return out.str();
}

class Writer {
    std::ostringstream xml;
    double scale;

    long long emu(double n) const { return std::llround(n * scale); }

    void color(std::string_view rgb, double opacity) {
        xml << "<a:srgbClr val=\"" << rgb << "\">";
        if (opacity < 1) xml << "<a:alpha val=\"" << std::lround(opacity * 100000) << "\"/>";
        xml << "</a:srgbClr>";
    }

    void solid(std::string_view rgb, double opacity) {
        if (rgb.empty()) {
            xml << "<a:noFill/>";
            return;
        }
        xml << "<a:solidFill>";
        color(rgb, opacity);
        xml << "</a:solidFill>";
    }

    void fill(const Shape& s) {
        if (s.gradient.empty()) return solid(s.fill, s.fillOpacity);
        xml << "<a:gradFill><a:gsLst>";
        for (const auto& stop : s.gradient) {
            xml << "<a:gs pos=\"" << std::lround(stop.offset * 100000) << "\">";
            color(stop.color, stop.opacity * s.fillOpacity);
            xml << "</a:gs>";
        }
        xml << "</a:gsLst><a:lin ang=\"" << std::lround(s.angle * 60000) % 21600000
            << "\" scaled=\"1\"/></a:gradFill>";
    }

    void geometry(const Shape& s) {
        if (s.kind != Kind::Path) {
            const char* preset = s.kind == Kind::Ellipse ? "ellipse" : s.kind == Kind::Line ? "line" :
                                 s.radius > 0 ? "roundRect" : "rect";
            xml << "<a:prstGeom prst=\"" << preset << "\"><a:avLst>";
            if (s.radius > 0)
                xml << "<a:gd name=\"adj\" fmla=\"val " << std::lround(100000 * s.radius / std::min(s.w, s.h))
                    << "\"/>";
            xml << "</a:avLst></a:prstGeom>";
            return;
        }
        xml << "<a:custGeom><a:avLst/><a:gdLst/><a:ahLst/><a:cxnLst/><a:rect l=\"l\" t=\"t\" r=\"r\" b=\"b\"/>"
               "<a:pathLst><a:path w=\"" << std::max(1LL, emu(s.w)) << "\" h=\"" << std::max(1LL, emu(s.h)) << "\">";
        const auto point = [&](Point p) {
            xml << "<a:pt x=\"" << emu(p.x - s.x) << "\" y=\"" << emu(p.y - s.y) << "\"/>";
        };
        for (const auto& c : s.path) {
            if (c.type == 'Z') {
                xml << "<a:close/>";
                continue;
            }
            const char* tag = c.type == 'M' ? "moveTo" : c.type == 'L' ? "lnTo" : "cubicBezTo";
            xml << "<a:" << tag << ">";
            if (c.type == 'C') {
                point(c.control1);
                point(c.control2);
            }
            point(c.end);
            xml << "</a:" << tag << ">";
        }
        xml << "</a:path></a:pathLst></a:custGeom>";
    }

    void text(const Shape& s) {
        const auto size = std::clamp(std::llround(100 * s.fontSize * scale / 12700), 100LL, 400000LL);
        const char* align = s.anchor == Anchor::Middle ? "ctr" : s.anchor == Anchor::End ? "r" : "l";
        xml << "<a:txSp><a:txBody><a:bodyPr wrap=\"none\" lIns=\"0\" tIns=\"0\" rIns=\"0\" bIns=\"0\""
               " anchor=\"ctr\"><a:noAutofit/></a:bodyPr><a:lstStyle/><a:p><a:pPr algn=\"" << align
            << "\"><a:buNone/></a:pPr><a:r><a:rPr sz=\"" << size << "\" b=\"" << s.bold << "\" i=\"" << s.italic << "\">";
        fill(s);
        xml << "<a:latin typeface=\"" << escape(s.family) << "\"/><a:ea typeface=\"Malgun Gothic\"/>"
               "</a:rPr><a:t>" << escape(s.text) << "</a:t></a:r></a:p></a:txBody><a:useSpRect/></a:txSp>";
    }

    void shape(const Shape& s, unsigned id) {
        const bool line = s.kind == Kind::Line, label = s.kind == Kind::Text;
        const char* type = label ? "Text" : line ? (s.arrow ? "Arrow" : "Line") :
                           s.kind == Kind::Path ? "Path" : s.kind == Kind::Ellipse ? "Ellipse" : "Rectangle";
        xml << (line ? "<a:cxnSp><a:nvCxnSpPr>" : "<a:sp><a:nvSpPr>")
            << "<a:cNvPr id=\"" << id << "\" name=\"" << type << " " << id << "\"/>";
        if (line) xml << "<a:cNvCxnSpPr/></a:nvCxnSpPr>";
        else xml << "<a:cNvSpPr txBox=\"" << label << "\"/></a:nvSpPr>";
        xml << "<a:spPr><a:xfrm";
        if (label && s.rotation)
            xml << " rot=\"" << std::lround(s.rotation * 60000) << "\"";
        if (line && s.path.front().end.x > s.path.back().end.x) xml << " flipH=\"1\"";
        if (line && s.path.front().end.y > s.path.back().end.y) xml << " flipV=\"1\"";
        xml << "><a:off x=\"" << emu(s.x) << "\" y=\"" << emu(s.y) << "\"/><a:ext cx=\"" << emu(s.w)
            << "\" cy=\"" << emu(s.h) << "\"/></a:xfrm>";
        geometry(s);
        if (label) xml << "<a:noFill/>";
        else fill(s);
        xml << "<a:ln w=\"" << emu(s.strokeWidth) << "\" cap=\"" << (s.roundCap ? "rnd" : "flat") << "\">";
        if (label) xml << "<a:noFill/>";
        else solid(s.stroke, s.strokeOpacity);
        if (s.dashed) xml << "<a:prstDash val=\"dash\"/>";
        if (s.arrow) xml << "<a:tailEnd type=\"triangle\"/>";
        xml << "</a:ln></a:spPr>";
        if (label) text(s);
        xml << (line ? "</a:cxnSp>" : "</a:sp>");
    }

public:
    std::string write(const Document& doc) {
        // 96 dpi, scaled down as a unit to fit a widescreen slide.
        scale = std::min({9525., 10800000. / doc.width, 6120000. / doc.height});
        xml.imbue(std::locale::classic());
        xml << "<a:graphic xmlns:a=\"" << Main << "\"><a:graphicData uri=\"" << Canvas
            << "\"><lc:lockedCanvas xmlns:lc=\"" << Canvas << "\">";
        for (int id : {0, 1}) {
            if (id) xml << "<a:grpSp>";
            xml << "<a:nvGrpSpPr><a:cNvPr id=\"" << id << "\" name=\"SVG\"/><a:cNvGrpSpPr/></a:nvGrpSpPr>"
                   "<a:grpSpPr><a:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"" << emu(doc.width)
                << "\" cy=\"" << emu(doc.height) << "\"/><a:chOff x=\"0\" y=\"0\"/><a:chExt cx=\""
                << emu(doc.width) << "\" cy=\"" << emu(doc.height) << "\"/></a:xfrm></a:grpSpPr>";
        }
        unsigned id = 2;
        for (const auto& s : doc.shapes) shape(s, id++);
        xml << "</a:grpSp></lc:lockedCanvas></a:graphicData></a:graphic>";
        return xml.str();
    }
};

} // namespace

std::string officeDrawing(const Document& doc) {
    if (doc.shapes.empty()) return {};
    Package zip;
    zip.add("[Content_Types].xml",
            "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
            "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
            "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
            "<Override PartName=\"/clipboard/drawings/drawing1.xml\""
            " ContentType=\"application/vnd.openxmlformats-officedocument.drawing+xml\"/>"
            "<Override PartName=\"/clipboard/theme/theme1.xml\""
            " ContentType=\"application/vnd.openxmlformats-officedocument.theme+xml\"/></Types>");
    zip.add("_rels/.rels", relationship("drawing", "clipboard/drawings/drawing1.xml"));
    zip.add("clipboard/drawings/drawing1.xml", Writer().write(doc));
    zip.add("clipboard/drawings/_rels/drawing1.xml.rels", relationship("theme", "../theme/theme1.xml"));
    zip.add("clipboard/theme/theme1.xml", theme());
    return zip.finish();
}

} // namespace Drawing
