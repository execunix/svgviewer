/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef __wgttree_h__
#define __wgttree_h__

#include "files.h"
#include <extk2.h>
#include <functional>

class WgtTree final : public ExWidget {
public:
    bool init(ExWindow* window, std::function<void(const std::string&)> open);
    void arrange(const ExRect& rect);
    void reveal(const std::string& file);
    bool key(const ExMsg& message);
    void scroll(int rows);
    void scrollHorizontal(int direction);
    int horizontalOffset() const noexcept { return left; }
    const std::string& selection() const noexcept;

private:
    FileTree tree;
    std::function<void(const std::string&)> open;
    std::string workingDirectory, error;
    int current = 0, first = 0, hover = -1;
    int dragOffset = -1, pressed = -1;
    int left = 0, contentWidth = 0, measuredFont = 0;

    int count() const noexcept;
    int viewWidth() const noexcept;
    int viewHeight() const noexcept;
    int horizontalLimit() const noexcept;
    int page() const noexcept;
    int hit(const ExPoint& point) const noexcept;
    ExRect thumb(int axis) const noexcept;
    void measure();
    void scrollTo(int axis, int position);
    void select(int index);
    void activate(int index);
    void goToWorkingDirectory();
    void refresh();
    uint32 onInput(ExWidget* widget, ExCbInfo* info);
    void onDraw(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage);
};

#endif//__wgttree_h__
