/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "res.h"
#include <pango/pangocairo.h>
#include <exux2.h>
#include <explat.h>
#include <algorithm>
#include <cmath>

namespace {

constexpr int fontSizes[] = {8, 9, 10, 11, 12};
int fontLevel = Ui::DefaultLevel;
PangoLayout* measure = nullptr;

void configureText(PangoLayout* layout, const std::string& text, double size, bool bold) {
    auto* const font = pango_font_description_new();
    pango_font_description_set_family(font, "Lato, Noto Sans CJK KR, Segoe UI, sans");
    pango_font_description_set_absolute_size(font, size * PANGO_SCALE);
    if (bold) pango_font_description_set_weight(font, PANGO_WEIGHT_BOLD);
    pango_layout_set_font_description(layout, font);
    pango_font_description_free(font);
    pango_layout_set_single_paragraph_mode(layout, true);
    pango_layout_set_text(layout, text.c_str(), -1);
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

double Ui::scale() noexcept {
    // Leave fixed padding for the mouse targets even at the smallest font.
    return (font() + 4.) / (fontSizes[DefaultLevel] + 4.);
}

int Ui::px(int base) noexcept {
    return static_cast<int>(std::lround(base * scale()));
}

int Ui::font() noexcept {
    return fontSizes[fontLevel];
}

int Ui::textWidth(const std::string& text, bool bold) {
    if (!measure) {
        auto* context = pango_font_map_create_context(pango_cairo_font_map_get_default());
        measure = pango_layout_new(context);
        g_object_unref(context);
    }
    configureText(measure, text, font(), bold);
    int width = 0;
    pango_layout_get_pixel_size(measure, &width, nullptr);
    return width;
}

bool initRes() {
    fontLevel = Ui::DefaultLevel;
    ExTheme::get() = {0xfff1f4f8U, 0xffa7b2c2U, 0xff74e4c1U, 0xff191c21U,
                      0xff363d46U, 0xff49525fU, Ui::font(), 6};
    return ExRes::get().ensureDefaultFont(resourceDir());
}

void finiRes() {
    g_clear_object(&measure);
    ExRes::get().clear();
}

std::string sampleFile() {
    return exJoinPath(resourceDir(), "Alpine.svg");
}

void Ui::color(cairo_t* cr, unsigned rgb, double alpha) {
    cairo_set_source_rgba(cr, ((rgb >> 16) & 255) / 255., ((rgb >> 8) & 255) / 255.,
                          (rgb & 255) / 255., alpha);
}

void Ui::box(cairo_t* cr, double x, double y, double w, double h, double radius, unsigned rgb) {
    constexpr double halfPi = 1.5707963267948966;
    color(cr, rgb);
    if (radius > 0) {
        cairo_new_sub_path(cr);
        cairo_arc(cr, x + w - radius, y + radius, radius, -halfPi, 0.);
        cairo_arc(cr, x + w - radius, y + h - radius, radius, 0., halfPi);
        cairo_arc(cr, x + radius, y + h - radius, radius, halfPi, halfPi * 2);
        cairo_arc(cr, x + radius, y + radius, radius, halfPi * 2, halfPi * 3);
        cairo_close_path(cr);
    } else {
        cairo_rectangle(cr, x, y, w, h);
    }
    cairo_fill(cr);
}

void Ui::label(cairo_t* cr, const std::string& text, int x, int centerY, int width,
               unsigned rgb, bool bold, bool center) {
    if (width <= 0 || text.empty()) return;
    auto* const layout = pango_cairo_create_layout(cr);
    // Convert the requested device pixels to the current drawing coordinates.
    double dx = 0., size = font();
    cairo_device_to_user_distance(cr, &dx, &size);
    configureText(layout, text, size, bold);
    pango_layout_set_width(layout, width * PANGO_SCALE);
    pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_MIDDLE);
    if (center) pango_layout_set_alignment(layout, PANGO_ALIGN_CENTER);
    int height = 0;
    pango_layout_get_pixel_size(layout, nullptr, &height);
    cairo_move_to(cr, x, centerY - height / 2);
    color(cr, rgb);
    pango_cairo_show_layout(cr, layout);
    g_object_unref(layout);
}
