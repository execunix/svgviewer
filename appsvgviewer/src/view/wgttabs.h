/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef __wgttabs_h__
#define __wgttabs_h__

#include <extk2.h>
#include <functional>
#include <string>
#include <vector>

class WgtTabs final : public ExWidget {
public:
    bool init(ExWindow* parent, std::function<void(int)> selectTab, std::function<void(int)> closeTab);
    void arrange(const ExRect& rect);
    void setTabs(const std::vector<std::string>& paths, int activeIndex);
    void scroll(int direction);
    int offset() const noexcept { return firstPixel; }

private:
    enum class Part { Empty, Tab, Close, Previous, Next };
    struct Target {
        Part part = Part::Empty;
        int index = -1;
        bool operator==(const Target& other) const noexcept {
            return part == other.part && index == other.index;
        }
    };

    std::function<void(int)> selectTab, closeTab;
    std::vector<std::string> labels;
    int active = -1, firstPixel = 0;
    Target hover, pressed;

    int contentWidth() const noexcept;
    int page() const noexcept;
    int limit() const noexcept;
    void reveal();
    Target hit(const ExPoint& point) const noexcept;
    uint32 onInput(ExWidget* widget, ExCbInfo* info);
    void onDraw(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage);
};

#endif//__wgttabs_h__
