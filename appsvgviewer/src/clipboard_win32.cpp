/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifdef WIN32

#include "clipboard.h"
#include <cairo-win32.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>
#include <memory>
#include <type_traits>

namespace {

using Block = std::unique_ptr<std::remove_pointer_t<HGLOBAL>, decltype(&GlobalFree)>;
using Picture = std::unique_ptr<std::remove_pointer_t<HENHMETAFILE>, decltype(&DeleteEnhMetaFile)>;

Block svgBlock(const std::string& data) {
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

bool drawMetafile(HDC dc, const SvgDoc& doc) {
    // GDI path coordinates are integral. Retain subpixel detail on small icons.
    const XFORM quarter{.25f, 0, 0, .25f, 0, 0};
    const double precision = SetGraphicsMode(dc, GM_ADVANCED) && SetWorldTransform(dc, &quarter) ? 4. : 1.;
    const double sx = precision * deviceScale(dc, HORZRES, HORZSIZE);
    const double sy = precision * deviceScale(dc, VERTRES, VERTSIZE);
    const double w = std::ceil(doc.width() * sx), h = std::ceil(doc.height() * sy);
    if (w > INT_MAX || h > INT_MAX) return false;
    if (IntersectClipRect(dc, 0, 0, static_cast<int>(w), static_cast<int>(h)) == ERROR) return false;

    // The printing backend records GDI vectors. Limit only Cairo's fallback
    // resolution for effects that GDI cannot represent.
    std::unique_ptr<cairo_surface_t, decltype(&cairo_surface_destroy)> surface(
        cairo_win32_printing_surface_create(dc), &cairo_surface_destroy);
    const double dpi = 96. * std::min(1., 4096. / std::max(w, h));
    cairo_surface_set_fallback_resolution(surface.get(), dpi, dpi);
    std::unique_ptr<cairo_t, decltype(&cairo_destroy)> cr(cairo_create(surface.get()), &cairo_destroy);
    cairo_scale(cr.get(), sx, sy);
    std::string error;
    if (!doc.render(cr.get(), error)) return false;
    cairo_show_page(cr.get());
    cairo_surface_finish(surface.get());
    return cairo_status(cr.get()) == CAIRO_STATUS_SUCCESS &&
           cairo_surface_status(surface.get()) == CAIRO_STATUS_SUCCESS;
}

Picture makeMetafile(const SvgDoc& doc) {
    Picture picture(nullptr, &DeleteEnhMetaFile);
    // The frame uses hundredths of a millimeter.
    const double w = std::round(doc.width() * 2540. / 96.);
    const double h = std::round(doc.height() * 2540. / 96.);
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

bool copyVector(HWND owner, const SvgDoc& doc, std::string& error) {
    error.clear();
    if (!owner || !doc.valid()) {
        error = "Open an SVG to copy.";
        return false;
    }
    std::string data;
    if (!doc.svgData(data, error)) return false;

    // Prepare data before opening the clipboard. Each format needs its own
    // handle, and Windows takes ownership only after SetClipboardData succeeds.
    const UINT mime = RegisterClipboardFormatW(L"image/svg+xml");
    const UINT svg = RegisterClipboardFormatW(L"SVG");
    auto original = svgBlock(data);
    auto alternate = svgBlock(data);
    auto picture = makeMetafile(doc);
    if (!(mime && original) && !(svg && alternate) && !picture) {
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
        put(mime, original);
        put(svg, alternate);
        put(CF_ENHMETAFILE, picture);
    }
    CloseClipboard();
    if (!copied) error = "Cannot copy to the Windows clipboard.";
    return copied;
}

#endif // WIN32
