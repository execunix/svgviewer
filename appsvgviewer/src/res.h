/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef __res_h__
#define __res_h__

#include "draw.h"
#include <string>

bool initRes();
void finiRes();
std::string sampleFile();

namespace Ui {
constexpr unsigned Panel = 0x24282f, Workspace = 0x191c21;
constexpr unsigned Ink = 0xf1f4f8, Muted = 0xa7b2c2, Accent = 0x74e4c1;
constexpr unsigned Edge = 0x383e47;
constexpr int TreePadding = 2, BarPadding = 4;
constexpr int DefaultLevel = 2, LastLevel = 4;
int level() noexcept;
bool setLevel(int level);
int px(int base) noexcept;
int font() noexcept;
int treeRowHeight() noexcept;
double iconScale() noexcept;
int textWidth(const std::string& text, bool bold = false);

void color(ExglCtx& gc, unsigned rgb, double alpha = 1);
#if CONF_CAIRO
void color(AppGl& gc, unsigned rgb, double alpha = 1);
#endif
void box(Context& gc, double x, double y, double w, double h, double radius, unsigned rgb);
void label(Context& gc, const std::string& text, int x, int centerY, int width,
           unsigned rgb, bool bold = false, bool center = false);
} // namespace Ui

#endif//__res_h__
