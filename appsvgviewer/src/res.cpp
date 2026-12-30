/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "res.h"
#include <exglfont.h>
#include <exiconv.h>
#include <exux2.h>
#include <explat.h>
#include <algorithm>
#include <cmath>
#include <utility>

namespace {

constexpr int fontSizes[] = {9, 11, 13, 15, 17};
int fontLevel = Ui::DefaultLevel;

Exgl::FontFace* face(bool bold) {
    return ExRes::get().font(bold ? "bold" : "");
}

// Keep both ends of a filename, including its extension. Split only between code points.
std::string shorten(const std::string& text, int width, bool bold) {
    std::u32string chars;
    if (!exUtf8ToU32(text, chars)) return {};
    std::string result;
    size_t low = 0, high = chars.size();
    while (low < high) {
        const size_t keep = low + (high - low) / 2;
        auto parts = chars.substr(0, (keep + 1) / 2);
        parts += U'\u2026';
        parts.append(chars, chars.size() - keep / 2);
        std::string candidate;
        if (exU32ToUtf8(parts, candidate) && Ui::textWidth(candidate, bold) <= width) {
            result = std::move(candidate);
            low = keep + 1;
        } else {
            high = keep;
        }
    }
    return result;
}

std::string resourceDir() {
    const auto path = exJoinPath(exExeDir(), "res");
    return exFileExists(exJoinPath(path, "Alpine.svg")) ? path : "res";
}

} // namespace

int Ui::level() noexcept {
    return fontLevel;
}

bool Ui::setLevel(int level) {
    level = std::clamp(level, 0, LastLevel);
    if (fontLevel == level) return false;
    fontLevel = level;
    ExTheme::get().fontSize = font();
    return true;
}

double Ui::iconScale() noexcept {
    // The icon paths use a 10 by 10 coordinate system.
    return font() / 10.;
}

int Ui::px(int base) noexcept {
    // Preserve the original fixed portion of the control padding.
    const double scale = (font() + 4.) / (fontSizes[DefaultLevel] + 4.);
    return static_cast<int>(std::lround(base * scale));
}

int Ui::font() noexcept {
    return fontSizes[fontLevel];
}

int Ui::treeRowHeight() noexcept {
    return font() + 2; // One device pixel above and below the text and icons.
}

int Ui::textWidth(const std::string& text, bool bold) {
    Exgl::TextExtents extents{};
    exglTextExtents(face(bold), font(), text.c_str(), &extents);
    return static_cast<int>(std::ceil(extents.x_advance));
}

bool initRes() {
    fontLevel = Ui::DefaultLevel;
    ExTheme::get() = {0xfff1f4f8U, 0xffa7b2c2U, 0xff74e4c1U, 0xff191c21U,
                      0xff363d46U, 0xff49525fU, Ui::font(), 6};
    auto& resources = ExRes::get();
    const auto dir = resourceDir();
    if (!resources.ensureDefaultFont(dir)) return false;
    std::string error;
    // ExRes falls back to the default face when the bold file is unavailable.
    resources.loadFont("bold", exJoinPath(dir, "font/NanumGothicBold.ttf"), error);
    return true;
}

void finiRes() {
    ExRes::get().clear();
}

std::string sampleFile() {
    return exJoinPath(resourceDir(), "Alpine.svg");
}

void Ui::color(exgl_t* cr, unsigned rgb, double alpha) {
    exgl_set_source_rgba(cr, ((rgb >> 16) & 255) / 255., ((rgb >> 8) & 255) / 255.,
                         (rgb & 255) / 255., alpha);
}

void Ui::box(exgl_t* cr, double x, double y, double w, double h, double radius, unsigned rgb) {
    constexpr double halfPi = 1.5707963267948966;
    color(cr, rgb);
    if (radius > 0) {
        exgl_new_sub_path(cr);
        exgl_arc(cr, x + w - radius, y + radius, radius, -halfPi, 0.);
        exgl_arc(cr, x + w - radius, y + h - radius, radius, 0., halfPi);
        exgl_arc(cr, x + radius, y + h - radius, radius, halfPi, halfPi * 2);
        exgl_arc(cr, x + radius, y + radius, radius, halfPi * 2, halfPi * 3);
        exgl_close_path(cr);
    } else {
        exgl_rectangle(cr, x, y, w, h);
    }
    exgl_fill(cr);
}

void Ui::label(exgl_t* cr, const std::string& text, int x, int centerY, int width,
               unsigned rgb, bool bold, bool center) {
    if (width <= 0 || text.empty()) return;
    auto* const typeface = face(bold);
    const char* shown = text.c_str();
    Exgl::TextExtents ink{};
    exglTextExtents(typeface, font(), shown, &ink);
    std::string compact;
    if (ink.x_advance > width) {
        compact = shorten(text, width, bold);
        if (compact.empty()) return;
        shown = compact.c_str();
        exglTextExtents(typeface, font(), shown, &ink);
    }
    // Mixed scripts can extend above and below the nominal size. EXGL scales
    // the baseline position only, so fit the glyphs by selecting a smaller face size.
    int pixels = font();
    while (ink.height > font() && pixels > 1) {
        --pixels;
        exglTextExtents(typeface, pixels, shown, &ink);
    }
    const int top = centerY - font() / 2;
    exgl_save(cr);
    exgl_rectangle(cr, x, top, width, font());
    exgl_clip(cr);
    exgl_set_font_face(cr, typeface);
    exgl_set_font_size(cr, pixels);
    color(cr, rgb);
    if (center) x += static_cast<int>((width - ink.x_advance) / 2);
    exglText(cr, shown, x, top + std::floor((font() - ink.height) / 2) - ink.y_bearing);
    exgl_restore(cr);
}
