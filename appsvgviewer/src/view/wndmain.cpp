/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "wndmain.h"
#include "input.h"
#include "res.h"
#include <explat.h>
#include <algorithm>
#include <cstdio>
#ifdef CONF_X11
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#endif

namespace {
constexpr int SplitterWidth = 8, MinTree = 192, MinView = 320;
}

WndMain::~WndMain() noexcept {
    if (ExApp::mainWnd == this) ExApp::mainWnd = nullptr;
    (void)destroy();
    ExApp::collect();
}

bool WndMain::start(bool interactive) {
    int width = 1280, height = 748;
#ifdef CONF_X11
    if (interactive) {
        const auto& x11 = ExApp::x11;
        width = std::clamp(DisplayWidth(x11.display, x11.screen) - 80, 640, width);
        height = std::clamp(DisplayHeight(x11.display, x11.screen) - 100, 360, height);
    }
#endif
    if (ExWindow::init("SVG Viewer", width, height)) return false;
    canvas = new ExCanvas;
    if (!canvas->init(width, height)) return false;
    ExApp::mainWnd = this;
    ExApp::double_click_time = 400000U; // microseconds
    ExApp::double_click_distance = 6U;
    setOpaque(true);
    drawFunc = ExDrawFunc(this, &WndMain::onDrawTitle);
    flushFunc = ExFlushFunc(&display, &LcdOut::onFlush);
#ifdef WIN32
    paintFunc = ExFlushFunc(&display, &LcdOut::onPaint);
#endif
    addListener(this, &WndMain::onLayout, Ex_CbLayout);
    addFilter(this, &WndMain::onFilter);

    const char* const names[Count] = {
        "Open", "Copy", "Reload", "Zoom out", "Zoom in", "1:1", "Fit", "Background", "Explorer",
        "Decrease UI font", "Reset UI font", "Increase UI font", "Edit",
        "Select", "Edit nodes", "Rectangle", "Ellipse", "Line", "Text", "Curve",
        "Undo", "Redo", "Duplicate", "Delete", "Group", "Ungroup",
        "Align left", "Center horizontally", "Align right", "Align top", "Center vertically", "Align bottom",
        "Save as SVG"
    };
    for (int i = 0; i < Count; ++i) {
        auto& button = buttons[i];
        if (button.init(this, names[i], names[i], i)) return false;
        button.drawFunc = ExDrawFunc(this, &WndMain::onDrawButton);
        button.addListener(this, &WndMain::onButton, Ex_CbActivate);
    }
    if (!tree.init(this, [this](const auto& path) { load(path); })) return false;
    if (splitter.init(this, "Splitter", nullptr)) return false;
    splitter.setFlags(Ex_Selectable);
    splitter.setOpaque(true);
    splitter.drawFunc = ExDrawFunc(this, &WndMain::onDrawSplitter);
    splitter.addListener(this, &WndMain::onSplitter, Ex_CbActivate);
    if (!tabs.init(this, [this](int i) { giveFocus(&svg); selectTab(i, true); },
                   [this](int i) { closeTab(i); })) return false;
    if (!svg.init(this) || status.init(this, "Status", nullptr)) return false;
    if (properties.init(this)) return false;
    svg.onEdited = [this] { edited(false); };
    properties.onChanged = [this] { edited(); };
    svg.onEditText = [this] { properties.editText(); };
    status.setOpaque(true);
    status.drawFunc = ExDrawFunc(this, &WndMain::onDrawStatus);
    layout(area);
    if (!interactive) return true;
#ifdef WIN32
    return showWindow(0UL, WS_OVERLAPPEDWINDOW);
#elif defined(CONF_X11)
    if (!showWindow(0UL, 0, 0, false)) return false;
    XSizeHints hints{};
    hints.flags = PMinSize;
    hints.min_width = 640;
    hints.min_height = 360;
    XSetWMNormalHints(ExApp::x11.display, getHwnd(), &hints);
    return true;
#else
    return false;
#endif
}

bool WndMain::load(const std::string& file) {
    const std::string path = ExPath::absolute(file);
    for (int i = 0; i < tabCount(); ++i) {
        if (pages[i]->doc.path() == path) {
            selectTab(i, false);
            return true;
        }
    }
    auto page = std::make_unique<WgtSvg::Page>();
    if (!page->doc.load(path, error)) {
        std::fprintf(stderr, "svgviewer: %s\n", error.c_str());
        status.damage();
        return false;
    }
    pages.push_back(std::move(page));
    selectTab(tabCount() - 1, false);
    return true;
}

void WndMain::selectTab(int index, bool reveal) {
    properties.finish();
    error.clear();
    copied = false;
    active = index;
    svg.show(active < 0 ? nullptr : pages[active].get());
    const auto& doc = svg.document();
    if (reveal && doc.valid()) tree.reveal(doc.path());
    updateTabs();
    syncEditor();
    char size[96];
    std::snprintf(size, sizeof(size), "%.6g \xc3\x97 %.6g px", doc.width(), doc.height());
    dimensions = doc.valid() ? size : "";
    status.damage();
    damage();
}

void WndMain::closeTab(int index, bool discard) {
    if (index < 0 || index >= tabCount()) return;
    properties.finish();
    if (!discard && pages[index]->editor.modified()) {
        picker.confirm(this, WgtOpen::Confirm::Discard,
                       "Close " + std::string(ExPath::baseName(pages[index]->doc.path())) + "?",
                       [this, index] { closeTab(index, true); });
        return;
    }
    properties.bind(nullptr);
    svg.show(nullptr);
    pages.erase(pages.begin() + index);
    selectTab(std::min(active - (index < active ? 1 : 0), tabCount() - 1), index == active);
}

bool WndMain::drawFrame(ExRegion& painted) {
    // The event loop batches motion messages. Rasterize the final view once per frame.
    std::string reason;
    if (!svg.prepare(reason)) {
        fail(reason);
        return false;
    }
    return render(painted) == 0;
}

bool WndMain::snapshot(const std::string& path) {
    ExRegion painted;
    return drawFrame(painted) && canvas->fbo.savePng(path.c_str());
}

void WndMain::fail(const std::string& reason) {
    std::fprintf(stderr, "svgviewer: %s\n", reason.c_str());
    fatal = true;
    ExQuitMainLoop();
}

int WndMain::treeWidth(int requested) const noexcept {
    const int minimum = Ui::px(MinTree);
    const int view = svg.editing() ? 300 + properties.preferredWidth() : MinView;
    return std::clamp(requested, minimum, std::max(minimum, area.w - Ui::px(SplitterWidth) - view));
}

void WndMain::showResizeCursor(bool show) {
    if (resizeHover == show) return;
    resizeHover = show;
    splitter.damage();
    status.damage();
#ifdef WIN32
    if (getHwnd()) SetCursor(LoadCursor(nullptr, show ? IDC_SIZEWE : IDC_ARROW));
#elif defined(CONF_X11)
    auto* const display = ExApp::x11.display;
    if (!display || getHwnd() == None) return;
    if (show) {
        const Cursor cursor = XCreateFontCursor(display, XC_sb_h_double_arrow);
        if (cursor != None) {
            XDefineCursor(display, getHwnd(), cursor);
            XFreeCursor(display, cursor);
        }
    } else {
        XUndefineCursor(display, getHwnd());
    }
#endif
}

uint32 WndMain::onSplitter(ExWidget*, ExCbInfo* info) {
    if (!info->exmsg) return Ex_Continue;
    const auto& msg = *info->exmsg;
    if (info->type == Ex_CbButPress) {
        if (msg.message == WM_LBUTTONDBLCLK) {
            preferredWidth = 0;
            layout(area);
            showResizeCursor(splitter.area.contain(msg.pt));
        } else {
            grabOffset = msg.pt.x - splitter.area.x;
            setCapture(&splitter);
            showResizeCursor(true);
        }
    } else if (info->type == Ex_CbPtrMove && getCapture() == &splitter) {
        const int width = treeWidth(msg.pt.x - grabOffset);
        if (width != tree.area.w) {
            preferredWidth = width;
            layout(area);
        }
    } else if (info->type == Ex_CbButRelease) {
        if (getCapture() == &splitter) setCapture(nullptr);
        showResizeCursor(!(msg.flag & Ex_PtrCancelled) && splitter.area.contain(msg.pt));
    } else if (info->type == Ex_CbPtrEnter || info->type == Ex_CbPtrLeave) {
        showResizeCursor(info->type == Ex_CbPtrEnter);
    }
    return Ex_Continue;
}

uint32 WndMain::onLayout(ExWidget*, ExCbInfo* info) {
    const int w = area.w, h = area.h;
    using Ui::px;
    const int rowHeight = Ui::font() + 2 * Ui::BarPadding;
    const int top = rowHeight + 2 * Ui::BarPadding;
    // Show only the Open, Copy and Fit icons when space is limited.
    const bool compact = w < px(844);
    const int left = w >= px(1024) ? 180 : compact ? 8 : 16;
    const auto position = [&](Action action, int x, int width) {
        const int start = (x < 0 ? w : 0) + px(x);
        buttons[action].setArea(ExRect(start, Ui::BarPadding, px(x + width) - px(x), rowHeight));
    };
    const bool narrow = w < px(584);
    position(OpenFile, left, narrow ? 32 : compact ? 42 : 94);
    position(Copy, left + (narrow ? 34 : compact ? 44 : 102), narrow ? 32 : compact ? 42 : 88);
    position(Reload, left + (narrow ? 68 : compact ? 88 : 198), narrow ? 30 : 36);
    position(Sidebar, left + (narrow ? 99 : compact ? 126 : 240), narrow ? 30 : 36);
    position(ToggleEdit, left + (narrow ? 130 : compact ? 166 : 282), narrow ? 42 : compact ? 54 : 68);
    position(Smaller, compact ? -252 : -370, 34);
    position(Larger, compact ? -166 : -262, 34);
    position(Original, compact ? -128 : -210, compact ? 42 : 48);
    position(Fit, compact ? -84 : -158, compact ? 40 : 72);
    position(Background, compact ? -44 : -60, compact ? 36 : 40);

    // Keep the font controls near the center during successive size changes.
    const int step = px(narrow ? 26 : compact ? 28 : 34);
    const int minimum = buttons[ToggleEdit].area.right() + px(4);
    const int maximum = buttons[Smaller].area.x - 3 * step - px(4);
    const int fontLeft = std::clamp((w - 3 * step) / 2, minimum, std::max(minimum, maximum));
    for (int i = 0; i < 3; ++i)
        buttons[FontSmaller + i].setArea(ExRect(fontLeft + i * step, Ui::BarPadding, step, rowHeight));

    const int height = std::max(1, h - top - rowHeight);
    int sidebar = 0;
    if (tree.isFlagVisible()) {
        const int divider = px(SplitterWidth);
        const int natural = std::clamp(w / 4, px(204), px(248)) - divider;
        const int width = treeWidth(preferredWidth ? preferredWidth : natural);
        tree.arrange(ExRect(0, top, width, height));
        splitter.setArea(ExRect(width, top, divider, height));
        sidebar = width + divider;
    }
    const int content = std::max(1, w - sidebar);
    tabs.arrange(ExRect(sidebar, top, content, rowHeight));
    const int strip = layoutEditor(sidebar, top + rowHeight, content, height - rowHeight);
    const int viewWidth = content - (svg.editing() ? properties.area.w : 0);
    svg.arrange(ExRect(sidebar, top + rowHeight + strip, std::max(1, viewWidth),
                       std::max(1, height - rowHeight - strip)));
    status.setArea(ExRect(0, h - rowHeight, w, rowHeight));
    picker.layout(w, h);
    info->subtype = Ex_LayoutDone;
    return Ex_Continue;
}

void WndMain::command(Action action, bool shapesOnly) {
    if (svg.editing()) properties.finish();
    if (action >= ToggleEdit) {
        editCommand(action);
        return;
    }
    if (action == FontSmaller || action == FontReset || action == FontLarger) {
        const int level = action == FontReset ? Ui::DefaultLevel : Ui::level() + (action == FontLarger ? 1 : -1);
        if (Ui::setLevel(level)) {
            layout(area);
            damage(area);
        }
        return;
    }
    if (active < 0 && action != OpenFile && action != Sidebar) return;
    const auto center = svg.area.center();
    switch (action) {
    case OpenFile:
        showResizeCursor(false);
        if (!picker.show(this, tree.selection(), [this](const std::string& path) {
                if (load(path)) tree.reveal(path);
            })) {
            error = "Cannot open the file picker.";
            status.damage();
        }
        return;
    case Copy:
        copy(shapesOnly);
        return;
    case Sidebar:
        showResizeCursor(false);
        tree.setVisible(!tree.isFlagVisible());
        splitter.setVisible(tree.isFlagVisible());
        layout(area);
        break;
    case Reload:
        if (pages[active]->editor.modified()) {
            picker.confirm(this, WgtOpen::Confirm::Discard,
                           "Reload " + std::string(ExPath::baseName(svg.document().path())) + " from disk?", [this] { reload(); });
        } else reload();
        return;
    case Smaller: svg.zoom(.8, center.x, center.y); break;
    case Larger: svg.zoom(1.25, center.x, center.y); break;
    case Original: svg.actualSize(); break;
    case Fit: svg.fit(); break;
    case Background: svg.switchPaper(); break;
    default: return;
    }
    damage();
}

uint32 WndMain::onButton(ExWidget* button, ExCbInfo* info) {
    if (info->type == Ex_CbActivate) command(static_cast<Action>(button->id));
    if (info->type == Ex_CbPtrEnter || info->type == Ex_CbPtrLeave) status.damage();
    return Ex_Continue;
}

bool WndMain::key(ExMsg& msg) {
    if (msg.lParam & Ex_KeyModAlt) return false;
    if (msg.lParam & Ex_KeyModCtrl) {
        switch (msg.wParam) {
        case VK_OEM_MINUS: case VK_SUBTRACT: command(FontSmaller); return true;
        case VK_OEM_PLUS: case VK_ADD: command(FontLarger); return true;
        case '0': case VK_NUMPAD0: command(FontReset); return true;
        case 'O': command(OpenFile); return true;
        case 'C': command(Copy, msg.lParam & Ex_KeyModShift); return true;
        case 'W': closeTab(active); return true;
        case 'B': command(Sidebar); return true;
        case VK_TAB:
            if (tabCount()) {
                const int step = msg.lParam & Ex_KeyModShift ? -1 : 1;
                selectTab((active + step + tabCount()) % tabCount(), true);
            }
            return true;
        }
    }
    if (getFocused() == &tree && tree.key(msg)) return true;
    if (editKey(msg)) return true;
    switch (msg.wParam) {
    case 'O': command(OpenFile); break;
    case VK_F5: case 'R': command(Reload); break;
    case 'F': case '0': case VK_NUMPAD0: command(Fit); break;
    case '1': case VK_NUMPAD1: command(Original); break;
    case VK_OEM_PLUS: case VK_ADD: command(Larger); break;
    case VK_OEM_MINUS: case VK_SUBTRACT: command(Smaller); break;
    case 'B': command(Background); break;
    case VK_LEFT: svg.pan(48, 0); damage(); break;
    case VK_RIGHT: svg.pan(-48, 0); damage(); break;
    case VK_UP: svg.pan(0, 48); damage(); break;
    case VK_DOWN: svg.pan(0, -48); damage(); break;
    case VK_TAB: ExFocusScope(*this).move(msg.lParam & Ex_KeyModShift ? -1 : 1); break;
    case VK_RETURN: case VK_SPACE: return ExFocusScope(*this).activate(msg);
    case VK_ESCAPE:
        if (!error.empty()) {
            error.clear();
            status.damage();
            break;
        }
        [[fallthrough]];
    case 'Q': requestQuit(); break;
    default: return false;
    }
    return true;
}

uint32 WndMain::onFilter(ExWindow*, ExCbInfo* info) {
    auto& msg = *info->exmsg;
#ifdef WIN32
    if (!display.normalize(msg)) return Ex_Break;
    if (msg.message == WM_SETCURSOR && LOWORD(msg.lParam) == HTCLIENT && resizeHover) {
        SetCursor(LoadCursor(nullptr, IDC_SIZEWE));
        msg.lResult = TRUE;
        return Ex_Break;
    }
#endif
    if (msg.message == WM_CLOSE) {
        requestQuit();
        return Ex_Break;
    }
    if ((msg.message == WM_KEYUP && msg.wParam == VK_SPACE) || msg.message == WM_KILLFOCUS)
        svg.setSpace(false);
    if (picker.key(msg)) return Ex_Break;
    if (!picker.active() && svg.editing()) {
        if ((msg.message == WM_KEYDOWN || msg.message == WM_CHAR) && properties.key(msg)) return Ex_Break;
        if ((msg.message == WM_LBUTTONDOWN || msg.message == WM_LBUTTONDBLCLK) &&
            !properties.area.contain(msg.pt)) properties.finish();
    }
    if (copied && (msg.message == WM_KEYDOWN || msg.message == WM_LBUTTONDOWN ||
                   msg.message == WM_MOUSEWHEEL)) {
        copied = false;
        buttons[Copy].damage();
        status.damage();
    }
    switch (msg.message) {
    case WM_KEYDOWN:
        if (key(msg)) return Ex_Break;
        break;
    case WM_MOUSEHWHEEL: {
        if (picker.active()) return Ex_Break;
        const int direction = static_cast<int16>(msg.wParam >> 16) > 0 ? 1 : -1;
        if (tree.isFlagVisible() && tree.area.contain(msg.pt)) tree.scrollHorizontal(direction);
        else if (tabs.area.contain(msg.pt)) tabs.scroll(direction);
        return Ex_Break;
    }
    case WM_MOUSEWHEEL: {
        const bool up = static_cast<int16>(msg.wParam >> 16) > 0;
        if (picker.active()) {
            picker.wheel(up ? -1 : 1);
        } else if (tree.isFlagVisible() && tree.area.contain(msg.pt)) {
            if (msg.wParam & Ex_PtrModShift) tree.scrollHorizontal(up ? -1 : 1);
            else tree.scroll(up ? -3 : 3);
        } else if (tabs.area.contain(msg.pt)) {
            tabs.scroll(up ? -1 : 1);
        } else if (svg.editing() && properties.area.contain(msg.pt)) {
            properties.wheel(up ? 1 : -1);
        } else if (svg.area.contain(msg.pt)) {
            svg.zoom(up ? 1.25 : .8, msg.pt.x, msg.pt.y);
            damage();
        }
        return Ex_Break;
    }
    case WM_SHOWWINDOW:
        display.mapped = msg.wParam != 0;
        if (display.mapped) damage(area);
        break;
#ifndef WIN32
    case WM_PAINT:
        damage(area);
        return Ex_Break;
#endif
    case WM_SIZE:
        if (!msg.sz.empty() && msg.sz != area.u.sz) {
            if (!canvas->ensureSize(msg.sz.w, msg.sz.h)) {
                fail("Cannot resize the canvas.");
                return Ex_Break;
            }
            ExRect bounds(0, 0, msg.sz.w, msg.sz.h);
            layout(bounds);
            damage();
        }
        return Ex_Break;
    }
    return Ex_Continue;
}
