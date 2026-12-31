/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "svgdoc.h"
#include "svgxml.h"

#include <zlib.h>
#include <charconv>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string_view>

namespace {

// Cap both input and decoded bytes before constructing the XML tree.
constexpr size_t MaxBytes = 64 * 1024 * 1024;

bool readSource(const std::string& path, std::string& result, std::string& error) {
    std::ifstream file(std::filesystem::u8path(path), std::ios::binary | std::ios::ate);
    const std::streamoff size = file.tellg();
    if (size < 0 || size > static_cast<std::streamoff>(MaxBytes)) {
        error = size < 0 ? "Cannot open SVG file." : "SVG input exceeds 64 MiB.";
        return false;
    }
    std::string input(static_cast<size_t>(size), '\0');
    if (!file.seekg(0).read(input.data(), size)) {
        error = "Cannot read SVG file.";
        return false;
    }
    if (input.compare(0, 2, "\x1f\x8b") != 0) {
        result.swap(input);
        return true;
    }

    // The same zlib as EXTK's PNG codec checks the gzip header, CRC and size.
    z_stream stream{};
    stream.next_in = reinterpret_cast<Bytef*>(input.data());
    stream.avail_in = static_cast<uInt>(input.size());
    if (inflateInit2(&stream, MAX_WBITS + 16) != Z_OK) {
        error = "Cannot initialize SVGZ decoder.";
        return false;
    }
    struct End {
        z_stream& stream;
        ~End() { inflateEnd(&stream); }
    } end{stream};
    char buffer[32768];
    for (;;) {
        stream.next_out = reinterpret_cast<Bytef*>(buffer);
        stream.avail_out = sizeof(buffer);
        const int status = inflate(&stream, Z_NO_FLUSH);
        const size_t count = sizeof(buffer) - stream.avail_out;
        if (count > MaxBytes - result.size()) {
            error = "Decompressed SVG exceeds 64 MiB.";
            return false;
        }
        result.append(buffer, count);
        if (status == Z_STREAM_END) {
            if (!stream.avail_in) return true;
            if (inflateReset(&stream) == Z_OK) continue;
        }
        if (status != Z_OK) {
            error = "Invalid or truncated SVGZ data.";
            return false;
        }
    }
}

bool number(std::string_view& s, double& value) {
    if (!s.empty() && s.front() == '+') s.remove_prefix(1);
    const auto end = std::from_chars(s.data(), s.data() + s.size(), value);
    if (end.ec != std::errc() || !std::isfinite(value)) return false;
    s.remove_prefix(end.ptr - s.data());
    return true;
}

constexpr char Space[] = " \t\r\n";

bool dimension(const SvgXml::Node& root, const char* key, double& result) {
    const auto it = root.attributes.find(key);
    if (it == root.attributes.end()) return true;
    std::string_view s(it->second);
    s = s.substr(0, s.find_last_not_of(Space) + 1);
    if (s.empty()) return false;
    s.remove_prefix(s.find_first_not_of(Space));
    if (s == "auto") return true;
    double value;
    if (!number(s, value) || value <= 0) return false;
    if (s == "%") return true;
    if (s == "in") value *= 96;
    else if (s == "cm") value *= 96 / 2.54;
    else if (s == "mm") value *= 96 / 25.4;
    else if (s == "pt") value *= 96 / 72.;
    else if (s == "pc" || s == "em") value *= 16;
    else if (s == "ex") value *= 8;
    else if (!s.empty() && s != "px") return false;
    result = value;
    return true;
}

// A single fixed dimension can still determine the other via the viewBox.
bool pageSize(const SvgXml::Node& root, double& w, double& h) {
    if (!dimension(root, "width", w) || !dimension(root, "height", h)) return false;
    const auto it = root.attributes.find("viewBox");
    if (it != root.attributes.end()) {
        std::string_view s(it->second);
        double v[4];
        for (auto& value : v) {
            const auto pos = s.find_first_not_of(" \t\r\n,");
            if (pos == s.npos) return false;
            s.remove_prefix(pos);
            if (!number(s, value)) return false;
        }
        if (s.find_first_not_of(Space) != s.npos || v[2] <= 0 || v[3] <= 0) return false;
        if (!w) w = h ? h * v[2] / v[3] : v[2];
        if (!h) h = w * v[3] / v[2];
    } else {
        if (!w) w = 300;
        if (!h) h = 150;
    }
    return w > 0 && h > 0 && std::isfinite(w) && std::isfinite(h);
}

} // namespace

bool SvgDoc::load(const std::string& path, std::string& error) {
    std::string xml;
    if (!readSource(path, xml, error) || !setXml(std::move(xml), error)) return false;
    filename = path;
    return true;
}

bool SvgDoc::setXml(std::string xml, std::string& error) {
    SvgXml::Node root;
    if (!SvgXml::parse(xml, root, true) || root.name != "svg") {
        error = "Invalid SVG or unsupported XML.";
        return false;
    }
    double w = 0, h = 0;
    if (!pageSize(root, w, h)) {
        error = "SVG has an invalid or empty page size.";
        return false;
    }
    Drawing::Document next;
    if (!Drawing::parse(root, w, h, next, false)) {
        error = "Cannot interpret this SVG document.";
        return false;
    }
    source.swap(xml);
    page = std::move(next);
    error.clear();
    return true;
}

bool SvgDoc::svgData(std::string& data, std::string& error) const {
    if (!valid()) {
        error = "No SVG loaded.";
        return false;
    }
    data = source;
    error.clear();
    return true;
}
