/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifdef WIN32

#include "clipboard.h"
#include "drawing.h"
#include <exiconv.h>

#include <algorithm>
#include <charconv>
#include <climits>
#include <cmath>
#include <cstring>
#include <memory>
#include <string_view>
#include <type_traits>

namespace {

using Block = std::unique_ptr<std::remove_pointer_t<HGLOBAL>, decltype(&GlobalFree)>;
using Picture = std::unique_ptr<std::remove_pointer_t<HENHMETAFILE>, decltype(&DeleteEnhMetaFile)>;

Block clipboardBlock(std::string_view data) {
    if (data.empty()) return Block(nullptr, &GlobalFree);
    Block memory(GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, data.size()), &GlobalFree);
    if (!memory) return memory;
    void* const bytes = GlobalLock(memory.get());
    if (!bytes) {
        memory.reset();
        return memory;
    }
    std::memcpy(bytes, data.data(), data.size());
    GlobalUnlock(memory.get());
    return memory;
}

// EMF playback maps the reference device's pixels to the physical frame.
// Match the SVG's 96 px/in even when the reference display has another DPI.
double deviceScale(HDC dc, int pixels, int millimeters) {
    const int mm = GetDeviceCaps(dc, millimeters);
    const int px = GetDeviceCaps(dc, pixels);
    return mm > 0 && px > 0 ? (25.4 * px) / (96. * mm) : 1.;
}

// Record native GDI primitives with quarter-pixel precision. Rendering the
// entire page through a printing surface can turn even the text into a bitmap.
int unit(double value) {
    return std::lround(std::clamp(4. * value, double(INT_MIN), double(INT_MAX)));
}

COLORREF color(std::string_view rgb, double opacity) {
    // Plain GDI brushes approximate transparency against white.
    unsigned value = 0;
    if (!rgb.empty()) std::from_chars(rgb.data(), rgb.data() + rgb.size(), value, 16);
    const auto channel = [&](int shift) {
        return std::lround(255. - (255. - ((value >> shift) & 255)) * opacity);
    };
    return RGB(channel(16), channel(8), channel(0));
}

struct Selection {
    HDC dc;
    HGDIOBJ object, previous;
    Selection(HDC target, HGDIOBJ obj) : dc(target), object(obj), previous(obj ? SelectObject(dc, obj) : nullptr) {}
    ~Selection() {
        if (previous) SelectObject(dc, previous);
        if (object) DeleteObject(object);
    }
};

bool drawText(HDC dc, const Drawing::Shape& s, COLORREF ink) {
    std::wstring text, family;
    if (!exUtf8ToWide(s.text, text) || !exUtf8ToWide(s.family, family) || text.size() > INT_MAX) return false;
    Selection font(dc, CreateFontW(-std::max(1, unit(s.fontSize)), 0, 0, 0, s.bold ? FW_BOLD : FW_NORMAL,
                                  s.italic, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                  CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH, family.c_str()));
    const bool middle = s.anchor == Drawing::Anchor::Middle, end = s.anchor == Drawing::Anchor::End;
    const double x = s.x + (middle ? s.w / 2 : end ? s.w : 0.);
    return font.previous && SetTextColor(dc, ink) != CLR_INVALID &&
           SetTextAlign(dc, TA_BASELINE | (middle ? TA_CENTER : end ? TA_RIGHT : TA_LEFT)) != GDI_ERROR &&
           TextOutW(dc, unit(x), unit(s.y + s.fontSize), text.c_str(), static_cast<int>(text.size()));
}

bool drawPath(HDC dc, const Drawing::Shape& s, bool fill, bool stroke) {
    const auto point = [](Drawing::Point p) { return POINT{unit(p.x), unit(p.y)}; };
    if (!BeginPath(dc)) return false;
    for (const auto& cmd : s.path) {
        const POINT p = point(cmd.end);
        switch (cmd.type) {
        case 'M': if (!MoveToEx(dc, p.x, p.y, nullptr)) return false; break;
        case 'L': if (!LineTo(dc, p.x, p.y)) return false; break;
        case 'C': {
            const POINT curve[] = {point(cmd.control1), point(cmd.control2), p};
            if (!PolyBezierTo(dc, curve, 3)) return false;
            break;
        }
        case 'Z': if (!CloseFigure(dc)) return false; break;
        default: return false;
        }
    }
    if (!EndPath(dc)) return false;
    return fill ? (stroke ? StrokeAndFillPath(dc) : FillPath(dc)) : StrokePath(dc);
}

bool drawShape(HDC dc, const Drawing::Shape& s) {
    // Keep gradients in the Office drawing. Use a solid stop for the EMF.
    const auto* stop = s.gradient.empty() ? nullptr : &s.gradient[s.gradient.size() / 2];
    const double opacity = s.fillOpacity * (stop ? stop->opacity : 1.);
    const bool fill = (stop || !s.fill.empty()) && opacity > 0;
    const bool stroke = !s.stroke.empty() && s.strokeWidth > 0 && s.strokeOpacity > 0;
    if (!fill && !stroke) return true;
    const auto ink = color(stop ? stop->color : s.fill, opacity);
    const LOGBRUSH line{BS_SOLID, color(s.stroke, s.strokeOpacity), 0};
    if (s.kind == Drawing::Kind::Text) return drawText(dc, s, fill ? ink : line.lbColor);

    const DWORD style = PS_GEOMETRIC | (s.dashed ? PS_DASH : PS_SOLID) |
                        (s.roundCap ? PS_ENDCAP_ROUND : PS_ENDCAP_FLAT);
    Selection pen(dc, stroke ? ExtCreatePen(style, std::max(1, unit(s.strokeWidth)), &line, 0, nullptr) : nullptr);
    Selection brush(dc, fill ? CreateSolidBrush(ink) : nullptr);
    if ((stroke && !pen.previous) || (fill && !brush.previous)) return false;
    const int x = unit(s.x), y = unit(s.y), right = unit(s.x + s.w), bottom = unit(s.y + s.h);
    if (s.kind == Drawing::Kind::Rectangle) {
        const int d = unit(s.radius * 2);
        return d ? RoundRect(dc, x, y, right, bottom, d, d) : Rectangle(dc, x, y, right, bottom);
    }
    if (s.kind == Drawing::Kind::Ellipse) return Ellipse(dc, x, y, right, bottom);
    if (!drawPath(dc, s, fill, stroke)) return false;
    if (s.arrow && stroke && s.path.size() >= 2) {
        const auto tip = s.path.back().end, from = s.path[s.path.size() - 2].end;
        const double angle = std::atan2(tip.y - from.y, tip.x - from.x);
        const double dx = s.strokeWidth * std::cos(angle), dy = s.strokeWidth * std::sin(angle);
        const POINT head[] = {{unit(tip.x), unit(tip.y)},
                              {unit(tip.x - 4 * dx - 2 * dy), unit(tip.y - 4 * dy + 2 * dx)},
                              {unit(tip.x - 4 * dx + 2 * dy), unit(tip.y - 4 * dy - 2 * dx)}};
        Selection arrow(dc, CreateSolidBrush(line.lbColor));
        return arrow.previous && SelectObject(dc, GetStockObject(NULL_PEN)) && Polygon(dc, head, 3);
    }
    return true;
}

bool drawMetafile(HDC dc, const Drawing::Document& doc) {
    const XFORM scale{float(deviceScale(dc, HORZRES, HORZSIZE) / 4.), 0, 0,
                      float(deviceScale(dc, VERTRES, VERTSIZE) / 4.), 0, 0};
    if (!SetGraphicsMode(dc, GM_ADVANCED) || !SetWorldTransform(dc, &scale) ||
        IntersectClipRect(dc, 0, 0, unit(doc.width), unit(doc.height)) == ERROR ||
        !SetBkMode(dc, TRANSPARENT) || !SetPolyFillMode(dc, WINDING) ||
        !SelectObject(dc, GetStockObject(NULL_PEN)) || !SelectObject(dc, GetStockObject(NULL_BRUSH))) return false;
    for (const auto& shape : doc.shapes) {
        const bool transform = shape.kind == Drawing::Kind::Text && (shape.rotation || shape.textScale != 1);
        if (transform) {
            const double a = shape.rotation * std::acos(-1.) / 180.;
            const double c = std::cos(a), s = std::sin(a), k = shape.textScale;
            const double cx = unit(shape.x + shape.w / 2), cy = unit(shape.y + shape.h / 2);
            const double anchor = unit(shape.x + shape.w * (shape.anchor == Drawing::Anchor::Middle ? .5 :
                                                           shape.anchor == Drawing::Anchor::End ? 1. : 0.));
            const double x = (1 - k) * anchor - cx;
            const XFORM matrix{float(c * k), float(s * k), float(-s), float(c),
                               float(cx + c * x + s * cy), float(cy + s * x - c * cy)};
            if (!ModifyWorldTransform(dc, &matrix, MWT_LEFTMULTIPLY)) return false;
        }
        if (!drawShape(dc, shape)) return false;
        if (transform && !SetWorldTransform(dc, &scale)) return false;
    }
    return true;
}

Picture makeMetafile(const Drawing::Document& doc) {
    Picture picture(nullptr, &DeleteEnhMetaFile);
    // The frame uses hundredths of a millimeter.
    const double w = std::round(doc.width * 2540. / 96.);
    const double h = std::round(doc.height * 2540. / 96.);
    if (w > LONG_MAX || h > LONG_MAX) return picture;
    const RECT frame{0, 0, static_cast<LONG>(std::max(1., w)), static_cast<LONG>(std::max(1., h))};
    const auto discard = [](HDC dc) {
        if (const auto file = CloseEnhMetaFile(dc)) DeleteEnhMetaFile(file);
    };
    std::unique_ptr<std::remove_pointer_t<HDC>, decltype(discard)> dc(
        CreateEnhMetaFileW(nullptr, nullptr, &frame, nullptr), discard);
    if (dc && drawMetafile(dc.get(), doc)) picture.reset(CloseEnhMetaFile(dc.release()));
    return picture;
}

} // namespace

bool copyVector(HWND owner, const SvgDoc& doc, std::string& error, bool* objects, bool shapesOnly) {
    if (objects) *objects = false;
    error.clear();
    if (!owner || !doc.valid()) {
        error = "Open an SVG to copy.";
        return false;
    }
    std::string data;
    if (!doc.svgData(data, error)) return false;

    // Prepare data before opening the clipboard. Each format needs its own
    // handle, and Windows takes ownership only after SetClipboardData succeeds.
    Drawing::Document drawing;
    const bool supported = Drawing::parse(data, doc.width(), doc.height(), drawing);
    const UINT gvml = RegisterClipboardFormatW(L"Art::GVML ClipFormat");
    auto native = clipboardBlock(supported ? Drawing::officeDrawing(drawing) : std::string{});
    if (shapesOnly && !(gvml && native)) {
        error = "Cannot convert this SVG to shapes. Use Ctrl+C to copy SVG.";
        return false;
    }
    UINT mime = 0, svg = 0;
    Block original(nullptr, &GlobalFree), alternate(nullptr, &GlobalFree);
    Picture picture(nullptr, &DeleteEnhMetaFile);
    if (!shapesOnly) {
        mime = RegisterClipboardFormatW(L"image/svg+xml");
        svg = RegisterClipboardFormatW(L"SVG");
        original = clipboardBlock(data);
        alternate = clipboardBlock(data);
        if (supported) picture = makeMetafile(drawing);
    }
    if (!(gvml && native) && !(mime && original) && !(svg && alternate) && !picture) {
        error = "Cannot prepare the SVG for copying.";
        return false;
    }
    if (!OpenClipboard(owner)) {
        error = "Clipboard is busy. Try again.";
        return false;
    }
    bool copied = false;
    const auto put = [&](UINT format, auto& handle) {
        if (format && handle && SetClipboardData(format, handle.get())) {
            handle.release();
            copied = true;
        }
    };
    if (EmptyClipboard()) {
        put(gvml, native);
        if (objects) *objects = copied;
        put(mime, original);
        put(svg, alternate);
        put(CF_ENHMETAFILE, picture);
    }
    CloseClipboard();
    if (!copied) error = "Cannot copy to the Windows clipboard.";
    return copied;
}

#endif // WIN32
