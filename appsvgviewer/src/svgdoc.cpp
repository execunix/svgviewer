/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "svgdoc.h"

#include <librsvg/rsvg.h>
#include <cmath>
#include <utility>

namespace {

constexpr double dpi = 96.0;

bool reportError(std::string& error, GError* detail) {
    const std::unique_ptr<GError, decltype(&g_error_free)> owned(detail, g_error_free);
    error = detail ? detail->message : "Unknown SVG error.";
    return false;
}

// A single fixed dimension can still determine the other via the viewBox.
double pixels(RsvgLength length) noexcept {
    if (length.length == 0) return 0;
    switch (length.unit) {
    case RSVG_UNIT_PX: return length.length;
    case RSVG_UNIT_IN: return length.length * dpi;
    case RSVG_UNIT_CM: return length.length * dpi / 2.54;
    case RSVG_UNIT_MM: return length.length * dpi / 25.4;
    case RSVG_UNIT_PT: return length.length * dpi / 72;
    case RSVG_UNIT_PC: return length.length * dpi / 6;
    default: return -1;
    }
}

bool pageSize(RsvgHandle* svg, double& width, double& height) {
    rsvg_handle_set_dpi(svg, dpi);
    if (!rsvg_handle_get_intrinsic_size_in_pixels(svg, &width, &height)) {
        RsvgLength w{}, h{};
        RsvgRectangle box{};
        gboolean hasWidth, hasHeight, hasBox;
        rsvg_handle_get_intrinsic_dimensions(svg, &hasWidth, &w, &hasHeight, &h, &hasBox, &box);
        width = hasWidth ? pixels(w) : -1;
        height = hasHeight ? pixels(h) : -1;
        if (hasBox) {
            if (box.width <= 0 || box.height <= 0) return false;
            if (width < 0) width = height < 0 ? box.width : height * box.width / box.height;
            if (height < 0) height = width * box.height / box.width;
        } else {
            // Standard fallback viewport for a document with no intrinsic ratio.
            if (width < 0) width = 300;
            if (height < 0) height = 150;
        }
    }
    return width > 0 && height > 0 && std::isfinite(width) && std::isfinite(height);
}

} // namespace

void SvgDoc::Unref::operator()(RsvgHandle* svg) const noexcept {
    g_object_unref(svg);
}

bool SvgDoc::load(const std::string& path, std::string& error) {
    if (path.empty()) {
        error = "Missing SVG file name.";
        return false;
    }
    GError* detail = nullptr;
    GFile* const file = g_file_new_for_path(path.c_str());
    char* buffer = nullptr;
    gsize length = 0;
    if (!g_file_load_contents(file, nullptr, &buffer, &length, nullptr, &detail)) {
        g_object_unref(file);
        return reportError(error, detail);
    }
    auto* const stream = g_memory_input_stream_new_from_data(buffer, length, g_free);
    // Preserve the base file for SVGs that refer to resources in the same folder.
    decltype(handle) next(rsvg_handle_new_from_stream_sync(stream, file, RSVG_HANDLE_FLAGS_NONE, nullptr, &detail));
    std::unique_ptr<GInputStream, decltype(&g_object_unref)> input(stream, g_object_unref);
    g_object_unref(file);
    if (!next) return reportError(error, detail);

    double w, h;
    if (!pageSize(next.get(), w, h)) {
        error = "SVG has an invalid or empty page size.";
        return false;
    }
    source.assign(buffer, length);
    filename = path;
    handle = std::move(next);
    pageWidth = w;
    pageHeight = h;
    error.clear();
    return true;
}

bool SvgDoc::svgData(std::string& data, std::string& error) const {
    error.clear();
    if (!valid()) {
        error = "No SVG loaded.";
        return false;
    }
    if (source.compare(0, 2, "\x1f\x8b") != 0) {
        data = source;
        return true;
    }
    // SVGZ is compressed on disk, but the clipboard type is plain SVG.
    auto* const input = g_memory_input_stream_new_from_data(source.data(), source.size(), nullptr);
    auto* const gzip = g_zlib_decompressor_new(G_ZLIB_COMPRESSOR_FORMAT_GZIP);
    std::unique_ptr<GInputStream, decltype(&g_object_unref)> decoded(
        g_converter_input_stream_new(input, G_CONVERTER(gzip)), g_object_unref);
    g_object_unref(gzip);
    g_object_unref(input);
    GError* detail = nullptr;
    char buffer[16384];
    std::string xml;
    for (;;) {
        const auto n = g_input_stream_read(decoded.get(), buffer, sizeof(buffer), nullptr, &detail);
        if (n < 0) return reportError(error, detail);
        if (n == 0) break;
        xml.append(buffer, n);
    }
    data.swap(xml);
    return true;
}

bool SvgDoc::render(cairo_t* cr, std::string& error) const {
    if (!valid() || !cr) {
        error = !valid() ? "No SVG loaded." : "Missing Cairo context.";
        return false;
    }
    if (cairo_status(cr) != CAIRO_STATUS_SUCCESS) {
        error = cairo_status_to_string(cairo_status(cr));
        return false;
    }
    const RsvgRectangle page{0, 0, pageWidth, pageHeight};
    GError* detail = nullptr;
    cairo_save(cr);
    cairo_new_path(cr);
    cairo_rectangle(cr, 0, 0, pageWidth, pageHeight);
    cairo_clip(cr);
    const bool ok = rsvg_handle_render_document(handle.get(), cr, &page, &detail);
    cairo_restore(cr);
    if (!ok) return reportError(error, detail);
    if (cairo_status(cr) != CAIRO_STATUS_SUCCESS) {
        error = cairo_status_to_string(cairo_status(cr));
        return false;
    }
    error.clear();
    return true;
}
