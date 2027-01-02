/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "svgdoc.h"
#include <eximage.h>

#include <zlib.h>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace {

void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "svgdoc_test: %s\n", message);
        std::exit(EXIT_FAILURE);
    }
}

void writeFile(const std::string& path, const std::string& data) {
    std::ofstream file(std::filesystem::u8path(path), std::ios::binary);
    file << data;
    file.close();
    check(file.good(), "writing test SVG");
}

void checkSize(const std::string& path, const std::string& attributes, double w, double h) {
    writeFile(path, "<svg xmlns='http://www.w3.org/2000/svg' " + attributes + "/>");
    SvgDoc doc;
    std::string error;
    check(doc.load(path, error), "opening test SVG");
    check(std::abs(doc.width() - w) < 1e-6 && std::abs(doc.height() - h) < 1e-6, attributes.c_str());
}

void checkCopy(const std::string& path) {
    std::string xml = "<svg xmlns='http://www.w3.org/2000/svg' width='32' height='48'/>";

    z_stream gzip{};
    char compressed[512]{};
    check(deflateInit2(&gzip, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 16 + MAX_WBITS, 8, Z_DEFAULT_STRATEGY)
          == Z_OK, "initialize compression");
    gzip.next_in = reinterpret_cast<Bytef*>(xml.data());
    gzip.avail_in = static_cast<uInt>(xml.size());
    gzip.next_out = reinterpret_cast<Bytef*>(compressed);
    gzip.avail_out = sizeof(compressed);
    check(deflate(&gzip, Z_FINISH) == Z_STREAM_END, "compress clipboard fixture");
    const auto bytes = gzip.total_out;
    deflateEnd(&gzip);
    SvgDoc doc;
    std::string data, error;
    check(!doc.svgData(data, error) && !error.empty(), "cannot copy an empty page");
    writeFile(path, xml);
    check(doc.load(path, error), "load clipboard fixture");
    writeFile(path, std::string(compressed, bytes));
    check(doc.svgData(data, error) && data == xml, "copy the opened source after the file changes");
    check(doc.load(path, error), "open SVGZ");
    writeFile(path, std::string(compressed, bytes - 1));
    check(!doc.load(path, error) && !error.empty(), "reject truncated SVGZ");
    compressed[bytes - 8] ^= 1;
    writeFile(path, std::string(compressed, bytes));
    check(!doc.load(path, error) && !error.empty(), "reject invalid gzip CRC");
    writeFile(path, "<svg");
    check(!doc.load(path, error), "reject replacement");
    data.clear();
    check(doc.svgData(data, error) && error.empty() && data == xml, "copy SVGZ after a failed reload");
}

void checkRender(const SvgDoc& doc) {
    uint32_t pixels[32][48]{};
    ExImage* const image = ExglSurface::createForData(
        reinterpret_cast<unsigned char*>(pixels), ExglFormat::Argb32, 48, 32, sizeof(pixels[0]));
    ExglCtx* const gc = ExglCtx::create(image);
    check(gc != nullptr, "create viewport context");
    gc->translate(4, 6);
    gc->scale(2, 2);
    std::string error;
    gc->moveTo(1, 2);
    check(doc.render(gc, error) && error.empty(), "rendering after a failed open");
    double x, y;
    gc->getCurrentPoint(x, y);
    check(gc->hasCurrentPoint() && x == 1 && y == 2 && gc->getMatrix().xx() == 2 &&
          gc->getMatrix().x0() == 4, "restore pending path and viewport transform");
    for (int i = 0; i < ExglCtx::SaveCapacity; ++i) gc->save();
    check(!doc.render(gc, error) && !error.empty(), "reject drawing without a save slot");
    for (int i = 0; i < ExglCtx::SaveCapacity; ++i) gc->restore();
    check(gc->status() == ExglStatus::Ok, "retain caller save slots");
    check(pixels[12][3] == 0 && pixels[12][4] == 0xff3377cc && pixels[12][23] == 0xff3377cc
          && pixels[12][24] == 0 && pixels[26][10] == 0, "scaled viewBox, offset and alpha");
    gc->restore(); // No matching save. Exercise a failed drawing context.
    check(!doc.render(gc, error) && !error.empty(), "invalid EXGL context");
    ExglCtx::destroy(gc);
    ExglSurface::release(image);
}

void checkArtwork(const std::string& path) {
    std::string svg = "<svg width='40' height='32'><defs><linearGradient id='g'>"
        "<stop stop-color='red'/><stop offset='100%' stop-color='blue'/></linearGradient></defs>"
        "<rect width='40' height='8' fill='url(#g)'/>"
        "<path d='M1 10";
    for (int i = 0; i < 100; ++i) svg += "h.35";
    svg += " V30 H1 Z M12 14H25V26H12Z' fill='#008800' fill-rule='evenodd'/>"
           "<circle cx='18' cy='20' r='3' fill='red' opacity='.5'/></svg>";
    writeFile(path, svg);
    SvgDoc doc;
    std::string error;
    check(doc.load(path, error), "load gradient and compound path");
    uint32_t pixels[32][40]{};
    auto* image = ExglSurface::createForData(reinterpret_cast<unsigned char*>(pixels),
        ExglFormat::Argb32, 40, 32, sizeof(pixels[0]));
    auto* gc = ExglCtx::create(image);
    gc->rectangle(2, 1, 35, 30);
    gc->clip();
    check(doc.render(gc, error), "render compound path");
    check(!pixels[4][1] && !pixels[0][15] && !pixels[4][37], "respect viewport clip");
    check((pixels[4][3] & 255) < 32 && (pixels[4][36] & 255) > 223, "red to blue gradient");
    check(pixels[20][5] == 0xff008800 && pixels[20][14] == 0, "long path and even-odd hole");
    check(pixels[20][18] == ExImage::premultiplyArgb(0x80ff0000U), "premultiplied half opacity");
    ExglCtx::destroy(gc);
    ExglSurface::release(image);
}

} // namespace

int main() {
    namespace fs = std::filesystem;
    const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto folder = fs::temp_directory_path() / ("svgdoc-" + std::to_string(unique));
    check(fs::create_directory(folder), "creating test directory");
    const auto dir = folder.u8string();
    const std::string path = dir + u8"/\uadf8\ub9bc 1.svg";
    const std::string bad = dir + "/bad.svg";

    SvgDoc doc;
    std::string error;
    check(!doc.valid() && !doc.render(nullptr, error) && !error.empty(), "empty document");
    check(!doc.load(path, error) && !error.empty() && !doc.valid(), "missing file");
    writeFile(path, "<svg xmlns='http://www.w3.org/2000/svg' viewBox='10 5 20 10'>"
                    "<rect x='10' y='5' width='10' height='10' fill='#3377cc'/></svg>");
    check(doc.load(path, error) && doc.valid() && error.empty(), "loading viewBox");
    writeFile(bad, "<svg");
    check(!doc.load(bad, error) && !error.empty(), "malformed XML");
    writeFile(bad, "<svg xmlns='http://www.w3.org/2000/svg' width='0' height='60'/>");
    check(!doc.load(bad, error) && !error.empty(), "zero width");
    check(doc.path() == path && doc.width() == 20 && doc.height() == 10, "preserving prior page");
    checkRender(doc);

    checkSize(path, "width='2in' height='72pt'", 192, 96);
    checkSize(path, "width='40' viewBox='0 0 20 30'", 40, 60);
    checkSize(path, "width='100%' height='100%' viewBox='0 0 60 10'", 60, 10);
    checkSize(path, "", 300, 150);
    check(doc.load(doc.path(), error) && doc.width() == 300, "reloading the current path");
    checkCopy(path);
    checkArtwork(path);
    writeFile(path, "<svg><rect width='10' height='10'/><image href='photo.jpg'/></svg>");
    check(doc.load(path, error) && doc.partial(), "warn about omitted artwork");
    writeFile(path, "<svg width='24' height='24'><defs><radialGradient id='rad'>"
                    "<stop stop-color='red'/><stop offset='1' stop-color='blue'/>"
                    "</radialGradient></defs><style>.disk {fill:url(#rad)}</style>"
                    "<circle class='disk' r='11' cx='12' cy='12'/></svg>");
    check(doc.load(path, error) && !doc.partial(), "reset preview warning");
    auto* image = ExglSurface::create(ExglFormat::Argb32, 24, 24);
    auto* gc = ExglCtx::create(image);
    check(doc.render(gc, error), "CSS and radial gradient");
    const auto* row = reinterpret_cast<const uint32_t*>(image->bits + 12 * image->bpl);
    check((row[12] & 255) < 32 && (row[22] & 255) > 220, "radial gradient from center to edge");
    ExglCtx::destroy(gc);
    ExglSurface::release(image);
    fs::remove(fs::u8path(bad));
    fs::remove(fs::u8path(path));
    fs::remove(folder);
    std::puts("svgdoc_test: passed");
}
