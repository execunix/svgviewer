/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef __wndmain_h__
#define __wndmain_h__

#include "wgtsvg.h"
#include "wgtopen.h"
#include "wgtproperties.h"
#include "lcdout.h"
#include "wgttree.h"
#include "wgttabs.h"
#include <vector>

class WndMain final : public ExWindow {
public:
    ~WndMain() noexcept override;
    bool start(bool interactive);
    bool load(const std::string& file);
    bool snapshot(const std::string& path);
    bool drawFrame(ExRegion& painted);
    void fail(const std::string& reason);
    bool failed() const noexcept { return fatal; }
    const WgtTree& explorer() const noexcept { return tree; }
    const WgtTabs& tabBar() const noexcept { return tabs; }
    int tabCount() const noexcept { return static_cast<int>(pages.size()); }
    const WgtSvg& view() const noexcept { return svg; }

private:
    enum Action {
        OpenFile, Copy, Reload, Smaller, Larger, Original, Fit, Background, Sidebar,
        FontSmaller, FontReset, FontLarger, ToggleEdit,
        Pick, Points, DrawRect, DrawOval, DrawLine, DrawLabel, DrawPath,
        Undo, Redo, Duplicate, Remove, Group, Ungroup,
        AlignLeft, AlignHCenter, AlignRight, AlignTop, AlignVCenter, AlignBottom, SaveSvg, Count
    };
    ExButton buttons[Count];
    ExWidget status;
    std::vector<std::unique_ptr<WgtSvg::Page>> pages;
    int active = -1;
    WgtTree tree;
    ExWidget splitter;
    int preferredWidth = 0, grabOffset = 0;
    bool resizeHover = false;
    WgtTabs tabs;
    WgtSvg svg;
    WgtProperties properties;
    WgtOpen picker;
    bool dirtyTab = false;
    ExRect editStrip{0};
    LcdOut display;
    std::string error;
    std::string filename;
    std::string dimensions;
    bool copied = false;
    bool copiedObjects = false;
    bool fatal = false;

    void selectTab(int index, bool reveal);
    void closeTab(int index, bool discard = false);
    void requestQuit();
    void updateTabs();
    void reload();
    void saveAs();
    void copy(bool shapesOnly);
    void syncEditor();
    void edited(bool refreshCanvas = true);
    void editCommand(Action action);
    bool editKey(ExMsg& msg);
    int layoutEditor(int x, int top, int width, int height);
    void drawEditIcon(exgl_t* cr, Action action);
    void command(Action action, bool shapesOnly = false);
    int treeWidth(int requested) const noexcept;
    void showResizeCursor(bool show);
    uint32 onSplitter(ExWidget* widget, ExCbInfo* info);
    void onDrawSplitter(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage);
    bool key(ExMsg& msg);
    uint32 onFilter(ExWindow* window, ExCbInfo* info);
    uint32 onLayout(ExWidget* widget, ExCbInfo* info);
    uint32 onButton(ExWidget* widget, ExCbInfo* info);
    void onDrawTitle(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage);
    void onDrawButton(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage);
    void onDrawStatus(ExCanvas* canvas, const ExWgtRes* widget, const ExRegion* damage);
};

#endif//__wndmain_h__
