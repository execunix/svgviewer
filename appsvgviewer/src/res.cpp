/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "res.h"
#include <exiconv.h>
#include <exux2.h>
#include <explat.h>
#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

namespace {

constexpr int fontSizes[] = {9, 11, 13, 15, 17};
int fontLevel = Ui::DefaultLevel;
#if CONF_CAIRO
AppGl::Face regularFace, boldFace;
bool cairoFontsInitialized = false;
#endif

ExglFontFace* face(bool bold) {
    return ExRes::get().font(bold ? "bold" : "");
}

// Keep both ends of a filename, including its extension. Split only between code points.
std::string shorten(std::string_view text, int width, bool bold) {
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
    const auto path = ExPath::join(ExModule::getPath(), "res");
    return exFileExists(ExPath::join(path, "Alpine.svg")) ? path : "res";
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
    return font() + 2 * TreePadding;
}

int Ui::textWidth(const std::string& text, bool bold) {
    ExglTextExtents extents{};
    exglTextExtents(face(bold), font(), text.c_str(), &extents);
    return static_cast<int>(std::ceil(extents.x_advance));
}

bool initRes() {
    fontLevel = Ui::DefaultLevel;
    ExTheme::get() = {0xfff1f4f8U, 0xffa7b2c2U, 0xff74e4c1U, 0xff191c21U,
                      0xff363d46U, 0xff49525fU, Ui::font(), 6};
    auto& resources = ExRes::get();
    const auto dir = resourceDir();
    std::string regular;
    if (!resources.ensureDefaultFont(dir, &regular)) return false;
    const auto bold = ExPath::join(dir, "font/NanumGothicBold.ttf");
    std::string error;
    // ExRes falls back to the default face when the bold file is unavailable.
    resources.loadFont("bold", bold, error);
#if CONF_CAIRO
    AppGl::Face::initFtLib();
    cairoFontsInitialized = true;
    if (regular.empty()) regular = ExPath::join(dir, "font/NanumGothic.ttf");
    if (!regularFace.load("", regular.c_str())) return false;
    if (resources.hasFont("bold")) boldFace.load("", bold.c_str());
#endif
    return true;
}

void finiRes() {
#if CONF_CAIRO
    if (cairoFontsInitialized) {
        boldFace.destroy();
        regularFace.destroy();
        AppGl::Face::finiFtLib();
        cairoFontsInitialized = false;
    }
#endif
    ExRes::get().clear();
}

std::string sampleFile() {
    return ExPath::join(resourceDir(), "Alpine.svg");
}

void Ui::color(ExglCtx& gc, unsigned rgb, double alpha) {
    gc.setSourceRgba(((rgb >> 16) & 255) / 255., ((rgb >> 8) & 255) / 255.,
                     (rgb & 255) / 255., alpha);
}

#if CONF_CAIRO
void Ui::color(AppGl& gc, unsigned rgb, double alpha) {
    cairo_set_source_rgba(gc, ((rgb >> 16) & 255) / 255., ((rgb >> 8) & 255) / 255.,
                          (rgb & 255) / 255., alpha);
}
#endif

void Ui::box(Context& gc, double x, double y, double w, double h, double radius, unsigned rgb) {
    constexpr double halfPi = 1.5707963267948966;
    color(gc, rgb);
#if CONF_CAIRO
    if (radius > 0) {
        cairo_new_sub_path(gc);
        cairo_arc(gc, x + w - radius, y + radius, radius, -halfPi, 0.);
        cairo_arc(gc, x + w - radius, y + h - radius, radius, 0., halfPi);
        cairo_arc(gc, x + radius, y + h - radius, radius, halfPi, halfPi * 2);
        cairo_arc(gc, x + radius, y + radius, radius, halfPi * 2, halfPi * 3);
        cairo_close_path(gc);
    } else {
        cairo_rectangle(gc, x, y, w, h);
    }
    cairo_fill(gc);
#else
    if (radius > 0) {
        gc.newSubPath();
        gc.arc(x + w - radius, y + radius, radius, -halfPi, 0.);
        gc.arc(x + w - radius, y + h - radius, radius, 0., halfPi);
        gc.arc(x + radius, y + h - radius, radius, halfPi, halfPi * 2);
        gc.arc(x + radius, y + radius, radius, halfPi * 2, halfPi * 3);
        gc.closePath();
    } else {
        gc.rectangle(x, y, w, h);
    }
    gc.fill();
#endif
}

void Ui::label(Context& gc, const std::string& text, int x, int centerY, int width,
               unsigned rgb, bool bold, bool center) {
    if (width <= 0 || text.empty()) return;
#if CONF_CAIRO
    // Invalid UTF-8 would permanently put the shared Cairo context in error.
    if (!exValidUtf8(text)) return;
#endif
    // Use the same font metrics for layout and filename shortening in both builds.
    auto* const typeface = face(bold);
    const char* shown = text.c_str();
    ExglTextExtents ink{};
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
    const int left = center ? x + static_cast<int>((width - ink.x_advance) / 2) : x;
    const double baseline = top + std::floor((font() - ink.height) / 2) - ink.y_bearing;
#if CONF_CAIRO
    cairo_save(gc);
    cairo_rectangle(gc, x, top, width, font());
    cairo_clip(gc);
    color(gc, rgb);
    cairo_set_font_face(gc, bold && boldFace.crf ? boldFace.crf : regularFace.crf);
    cairo_set_font_size(gc, pixels);
    cairo_move_to(gc, left, baseline);
    cairo_show_text(gc, shown);
    cairo_new_path(gc);
    cairo_restore(gc);
#else
    gc.save();
    gc.rectangle(x, top, width, font());
    gc.clip();
    color(gc, rgb);
    gc.setFontFace(typeface);
    gc.setFontSize(pixels);
    gc.drawText(shown, left, baseline);
    gc.restore();
#endif
}
