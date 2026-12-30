/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "wndmain.h"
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
    addListener(this, &WndMain::onLayout, Ex_CbLayout);
    addFilter(this, &WndMain::onFilter);

    const char* const names[Count] = {"Open", "Reload", "Zoom out", "Zoom in", "1:1", "Fit", "Background", "Explorer"};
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
    status.setOpaque(true);
    status.drawFunc = ExDrawFunc(this, &WndMain::onDrawStatus);
    layout(area);
    if (!interactive) return true;
#ifdef CONF_X11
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
    const std::string path = exAbsolutePath(file);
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
    error.clear();
    active = index;
    svg.show(active < 0 ? nullptr : pages[active].get());
    const auto& doc = svg.document();
    std::vector<std::string> paths;
    for (const auto& page : pages) paths.push_back(page->doc.path());
    tabs.setTabs(paths, active);
    if (reveal && doc.valid()) tree.reveal(doc.path());
    filename = exBaseName(doc.path());
    if (getHwnd() != None) setTitle(doc.valid() ? filename + " - SVG Viewer" : "SVG Viewer");
    char size[96];
    std::snprintf(size, sizeof(size), "%.6g \xc3\x97 %.6g px", doc.width(), doc.height());
    dimensions = doc.valid() ? size : "";
    status.damage();
    damage();
}

void WndMain::closeTab(int index) {
    if (index < 0 || index >= tabCount()) return;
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
    return drawFrame(painted) && canvas->gc.savePng(path.c_str());
}

void WndMain::fail(const std::string& reason) {
    std::fprintf(stderr, "svgviewer: %s\n", reason.c_str());
    fatal = true;
    ExQuitMainLoop();
}

int WndMain::treeWidth(int requested) const noexcept {
    return std::clamp(requested, MinTree, std::max(MinTree, area.w - SplitterWidth - MinView));
}

void WndMain::showResizeCursor(bool show) {
    if (resizeHover == show) return;
    resizeHover = show;
    splitter.damage();
    status.damage();
#ifdef CONF_X11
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
    const int left = w >= 730 ? 180 : 16;
    const auto position = [&](Action action, int x, int width) {
        buttons[action].setArea(ExRect(x, 13, width, 34));
    };
    position(OpenFile, left, 94);
    position(Reload, left + 102, 36);
    position(Sidebar, left + 144, 36);
    position(Smaller, w - 370, 34);
    position(Larger, w - 262, 34);
    position(Original, w - 210, 48);
    position(Fit, w - 158, 72);
    position(Background, w - 60, 40);

    int sidebar = 0;
    if (tree.isFlagVisible()) {
        const int natural = std::clamp(w / 4, 204, 248) - SplitterWidth;
        const int width = treeWidth(preferredWidth ? preferredWidth : natural);
        const int height = std::max(1, h - Ui::Header - Ui::Footer);
        tree.arrange(ExRect(0, Ui::Header, width, height));
        splitter.setArea(ExRect(width, Ui::Header, SplitterWidth, height));
        sidebar = width + SplitterWidth;
    }
    const int content = std::max(1, w - sidebar);
    tabs.arrange(ExRect(sidebar, Ui::Header, content, 40));
    svg.arrange(ExRect(sidebar, Ui::Header + 40, content, std::max(1, h - Ui::Header - Ui::Footer - 40)));
    status.setArea(ExRect(0, h - Ui::Footer, w, Ui::Footer));
    picker.layout(w, h);
    info->subtype = Ex_LayoutDone;
    return Ex_Continue;
}

void WndMain::command(Action action) {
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
    case Sidebar:
        showResizeCursor(false);
        tree.setVisible(!tree.isFlagVisible());
        splitter.setVisible(tree.isFlagVisible());
        layout(area);
        break;
    case Reload:
        if (pages[active]->doc.load(svg.document().path(), error)) selectTab(active, false);
        else {
            std::fprintf(stderr, "svgviewer: %s\n", error.c_str());
            status.damage();
        }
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
    case 'Q': ExQuitMainLoop(); break;
    default: return false;
    }
    return true;
}

uint32 WndMain::onFilter(ExWindow*, ExCbInfo* info) {
    auto& msg = *info->exmsg;
    if (picker.key(msg)) return Ex_Break;
    switch (msg.message) {
    case WM_KEYDOWN:
        if (key(msg)) return Ex_Break;
        break;
    case WM_MOUSEHWHEEL:
        if (!picker.active() && tabs.area.contain(msg.pt))
            tabs.scroll(static_cast<int16>(msg.wParam >> 16) > 0 ? 1 : -1);
        return Ex_Break;
    case WM_MOUSEWHEEL: {
        const bool up = static_cast<int16>(msg.wParam >> 16) > 0;
        if (picker.active()) {
            picker.wheel(up ? -1 : 1);
        } else if (tree.isFlagVisible() && tree.area.contain(msg.pt)) {
            tree.scroll(up ? -3 : 3);
        } else if (tabs.area.contain(msg.pt)) {
            tabs.scroll(up ? -1 : 1);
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
    case WM_PAINT:
        damage(area);
        return Ex_Break;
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
