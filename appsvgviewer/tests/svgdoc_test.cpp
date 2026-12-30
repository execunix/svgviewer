/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "svgdoc.h"

#include <gio/gio.h>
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
    std::ofstream file(path);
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
    const std::string xml = "<svg xmlns='http://www.w3.org/2000/svg' width='32' height='48'/>";

    auto* gzip = g_zlib_compressor_new(G_ZLIB_COMPRESSOR_FORMAT_GZIP, -1);
    char compressed[512]{};
    gsize read = 0, bytes = 0;
    const auto result = g_converter_convert(G_CONVERTER(gzip), xml.data(), xml.size(),
                                             compressed, sizeof(compressed), G_CONVERTER_INPUT_AT_END,
                                             &read, &bytes, nullptr);
    g_object_unref(gzip);
    check(result == G_CONVERTER_FINISHED && read == xml.size(), "compress clipboard fixture");
    SvgDoc doc;
    std::string data, error;
    check(!doc.svgData(data, error) && !error.empty(), "cannot copy an empty page");
    writeFile(path, xml);
    check(doc.load(path, error), "load clipboard fixture");
    writeFile(path, std::string(compressed, bytes));
    check(doc.svgData(data, error) && data == xml, "copy the opened source after the file changes");
    check(doc.load(path, error), "open SVGZ");
    writeFile(path, "<svg");
    check(!doc.load(path, error), "reject replacement");
    data.clear();
    check(doc.svgData(data, error) && error.empty() && data == xml, "copy SVGZ after a failed reload");
}

void checkRender(const SvgDoc& doc) {
    uint32_t pixels[32][48]{};
    cairo_surface_t* const image = cairo_image_surface_create_for_data(
        reinterpret_cast<unsigned char*>(pixels), CAIRO_FORMAT_ARGB32, 48, 32, sizeof(pixels[0]));
    cairo_t* const cr = cairo_create(image);
    cairo_translate(cr, 4, 6);
    cairo_scale(cr, 2, 2);
    std::string error;
    check(doc.render(cr, error) && error.empty(), "rendering after a failed open");
    cairo_surface_flush(image);
    check(pixels[12][3] == 0 && pixels[12][4] == 0xff3377cc && pixels[12][23] == 0xff3377cc
          && pixels[12][24] == 0 && pixels[26][10] == 0, "scaled viewBox, offset and alpha");
    cairo_restore(cr); // No matching save. Exercise a failed drawing context.
    check(!doc.render(cr, error) && !error.empty(), "Cairo error");
    cairo_destroy(cr);
    cairo_surface_destroy(image);
}

} // namespace

int main() {
    namespace fs = std::filesystem;
    std::string dir = (fs::temp_directory_path() / "svgdoc-XXXXXX").string();
    check(mkdtemp(dir.data()) != nullptr, "creating test directory");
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
    fs::remove(bad);
    fs::remove(path);
    fs::remove(dir);
    std::puts("svgdoc_test: passed");
}
