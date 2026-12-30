/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "appsvgviewer.h"
#include "res.h"
#include "view/wndmain.h"
#include "watch.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace {

void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "view_test: %s\n", message);
        std::exit(EXIT_FAILURE);
    }
}

void testViewer() {
    WndMain window;
    check(window.start(false), "memory canvas");
    check(window.load("res/Alpine.svg"), "open sample");
    namespace fs = std::filesystem;
    check(window.explorer().selection() == fs::current_path().string(), "initial folder");
    const auto& view = window.view();
    const auto& image = window.canvas->gc;
    const auto draw = [&] {
        ExRegion painted;
        check(window.drawFrame(painted) && !painted.empty() && !window.failed(), "draw frame");
    };
    const auto send = [&](ExMsg msg) {
        const ExCbInfo info(Ex_CbFilter, 0U, &msg);
        check(window.invokeFilter(&info) & Ex_Break, "viewer did not consume input");
    };
    const auto key = [&](uint32 code, int64 flags = 0) {
        send(ExMsg(None, WM_KEYDOWN, code, flags));
    };

    draw();
    const auto center = view.area.center();
    uint32 page = 0, margin = 0;
    check(image.getPixel(center.x, center.y, page) && image.getPixel(1, center.y, margin)
          && page && margin && page != margin, "page and workspace pixels");
    const double fit = view.scale();
    check(view.fitting() && fit > 0, "initial fit");

    ExMsg wheel(None, WM_MOUSEWHEEL, 120U << 16);
    wheel.pt = center;
    send(wheel);
    check(!view.fitting() && view.scale() > fit, "wheel zoom");
    draw();
    const double zoom = view.scale();
    check(Ui::font() == 13, "default UI font");
    key(VK_OEM_MINUS, Ex_KeyModCtrl);
    key(VK_SUBTRACT, Ex_KeyModCtrl);
    key(VK_OEM_MINUS, Ex_KeyModCtrl);
    for (int size : {9, 11, 13, 15, 17}) {
        check(Ui::font() == size && ExTheme::get().fontSize == size, "five UI font sizes");
        check(Ui::treeRowHeight() == size + 2 && Ui::iconScale() == size / 10.,
              "tree keeps one pixel above and below text and icons");
        const auto& tabs = window.tabBar().area;
        check(tabs.h == size + 8 && view.area.y == tabs.bottom(), "four pixels above and below tab text");
        check(image.height - view.area.bottom() == size + 8, "four pixels above and below status text");
        check(view.scale() == zoom && !view.fitting(), "manual SVG scale independent of UI text");
        draw();
        for (int x : {Ui::px(200), image.width / 2}) {
            const auto* button = window.getSelectable(ExPoint(x, tabs.y / 2));
            check(button && button->area.h == size + 8, "four pixels inside toolbar buttons");
            check(button->area.y == 4 && tabs.y - button->area.bottom() == 4,
                  "four pixels above and below toolbar buttons");
        }
        key(VK_OEM_PLUS, Ex_KeyModCtrl);
    }
    check(Ui::font() == 17, "clamp maximum font size");
    key('0', Ex_KeyModCtrl);
    check(Ui::font() == 13 && view.area.y == 50 && view.scale() == zoom, "reset UI font");
    draw();
    key(VK_F5);
    check(!view.fitting() && view.scale() == zoom, "reload preserves zoom");
    key('1');
    check(!view.fitting() && view.scale() == 1., "actual size");
    key('F');
    check(view.fitting() && view.scale() == fit, "restore fit");

    check(ExApp::double_click_time && ExApp::double_click_distance, "enable double-click events");
    const int original = view.area.x;
    const int edge = window.explorer().area.w;
    auto* splitter = window.getSelectable(ExPoint(edge + 3, center.y));
    check(splitter && splitter->area.x == edge && splitter->area.right() == original, "splitter hit");
    const auto drag = [&](int x, int event, uint32 type) {
        ExMsg msg(None, event);
        msg.pt = ExPoint(x, center.y);
        const ExCbInfo info(type, 0U, &msg);
        splitter->invokeListener(Ex_CbActivate, &info);
    };
    drag(edge + 3, WM_LBUTTONDOWN, Ex_CbButPress);
    check(window.getCapture() == splitter, "capture splitter");
    drag(-10, WM_MOUSEMOVE, Ex_CbPtrMove);
    check(window.explorer().area.w >= 192 && view.area.x < original, "minimum explorer width");
    drag(2000, WM_MOUSEMOVE, Ex_CbPtrMove);
    check(view.area.w == 320, "minimum view width");
    drag(edge + 183, WM_MOUSEMOVE, Ex_CbPtrMove);
    drag(edge + 183, WM_LBUTTONUP, Ex_CbButRelease);
    draw();
    check(!window.getCapture() && view.area.x == original + 180 && view.fitting() && view.scale() < fit
          && window.tabBar().area.x == view.area.x, "drag resizes document and tab bar");
    key('B', Ex_KeyModCtrl);
    check(!splitter->isFlagVisible() && !view.area.x, "hide splitter");
    key('B', Ex_KeyModCtrl);
    check(splitter->isFlagVisible() && view.area.x == original + 180, "restore chosen width");

    ExMsg resize(None, WM_SIZE);
    resize.sz = ExSize(640, 400);
    send(resize);
    check(view.area.w == 320, "clamp explorer in a smaller window");
    resize.sz = ExSize(1280, 748);
    send(resize);
    check(view.area.x == original + 180, "restore chosen width after resize");
    drag(splitter->area.x + 3, WM_LBUTTONDBLCLK, Ex_CbButPress);
    drag(splitter->area.x + 3, WM_LBUTTONUP, Ex_CbButRelease);
    check(view.area.x == original && view.scale() == fit, "double-click resets splitter");
    draw();

    resize.sz = ExSize(700, 400);
    send(resize);
    draw();
    check(image.width == 700 && image.height == 400 && view.fitting() && view.scale() < fit,
          "resize and refit");
    key('B');
    check(view.paper() == WgtSvg::Paper::Grid, "transparency grid");
    draw();

    key('O', Ex_KeyModCtrl);
    check(ExDialog::active(window), "open picker");
    draw();
    wheel.pt = view.area.center();
    send(wheel);
    check(view.fitting(), "picker intercepts wheel");
    key(VK_ESCAPE);
    check(!ExDialog::active(window) && view.document().valid(), "cancel picker");
    draw();

    std::string dir = (fs::temp_directory_path() / "tabs-XXXXXX").string();
    check(mkdtemp(dir.data()) != nullptr, "temporary SVG directory");
    const auto longName = dir + "/" + std::string(120, 'W') + ".svg";
    std::ofstream{longName};
    for (int i = 0; i < 6; ++i) {
        const auto path = dir + "/" + std::to_string(i) + ".svg";
        std::ofstream(path) << "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'/>";
        check(window.load(path), "open new tab");
    }
    ExRegion changed;
    check(window.drawFrame(changed) && changed.contain(72, (view.area.bottom() + image.height) / 2),
          "switching tabs repaints the filename in the status bar");
    const auto& tabs = window.tabBar();
    check(window.load(dir + "/5.svg") && window.tabCount() == 7, "reuse open tab");
    const int right = tabs.offset();
    check(right > 0, "auto-reveal active tab");
    const auto selected = view.document().path();
    key('1');
    wheel.pt = tabs.area.center();
    send(wheel);
    check(tabs.offset() < right && view.document().path() == selected && view.scale() == 1.,
          "tab wheel scrolls left without switching or zooming");
    wheel.wParam = static_cast<uint32>(-120) << 16;
    send(wheel);
    check(tabs.offset() == right, "tab wheel scrolls right");
    for (int i = 0; i < 8; ++i) send(wheel);
    check(tabs.offset() == right, "clamp at last tab");
    wheel.wParam = 120U << 16;
    for (int i = 0; i < 8; ++i) send(wheel);
    check(tabs.offset() == 0, "clamp at first tab");
    wheel.message = WM_MOUSEHWHEEL;
    send(wheel);
    check(tabs.offset() > 0 && view.scale() == 1., "horizontal wheel on tabs");
    wheel.message = WM_MOUSEWHEEL;
    wheel.wParam = static_cast<uint32>(-120) << 16;
    for (int i = 0; i < 8; ++i) send(wheel);
    wheel.pt = window.explorer().area.center();
    send(wheel);
    check(tabs.offset() == right && view.scale() == 1., "tree wheel stays in tree");
    key(VK_TAB, Ex_KeyModCtrl);
    check(view.fitting() && tabs.offset() == 0, "wrap to first tab");
    key(VK_TAB, Ex_KeyModCtrl | Ex_KeyModShift);
    check(view.document().path() == selected && view.scale() == 1. && !view.fitting(), "restore zoom");
    const auto& tree = window.explorer();
    const auto file = tree.selection();
    check(file == selected, "tree reveals active tab");
    wheel.pt = tree.area.center();
    wheel.message = WM_MOUSEHWHEEL;
    wheel.wParam = 120U << 16;
    const int offset = tree.horizontalOffset();
    send(wheel);
    check(tree.horizontalOffset() > offset, "horizontal wheel moves the file tree");
    wheel.message = WM_MOUSEWHEEL;
    wheel.wParam |= Ex_PtrModShift;
    for (int i = 0; i < 40; ++i) send(wheel);
    check(!tree.horizontalOffset(), "shift+wheel clamps at the left edge");
    draw();
    const int y = tree.area.bottom() - Ui::px(6);
    auto* const row = window.getSelectable(ExPoint(5, y));
    check(row == &tree, "horizontal track belongs to the tree");
    const auto scrollBar = [&](int x, uint32 type) {
        ExMsg msg(None, WM_MOUSEMOVE);
        msg.pt = ExPoint(x, y);
        const ExCbInfo info(type, 0U, &msg);
        row->invokeListener(Ex_CbActivate, &info);
    };
    scrollBar(5, Ex_CbButPress);
    check(window.getCapture() == &tree, "drag horizontal thumb");
    scrollBar(tree.area.w, Ex_CbPtrMove);
    scrollBar(tree.area.w, Ex_CbButRelease);
    const int end = tree.horizontalOffset();
    check(end > tree.area.w && !window.getCapture(), "right edge of a long file name");
    scrollBar(5, Ex_CbButPress);
    scrollBar(5, Ex_CbButRelease);
    check(tree.horizontalOffset() < end && tree.selection() == file && view.scale() == 1. &&
          tabs.offset() == right, "page scroll keeps the document and tabs unchanged");
    key('B', Ex_KeyModCtrl);
    check(!window.explorer().isFlagVisible() && view.area.x == 0, "hide explorer");
    key('B', Ex_KeyModCtrl);
    check(window.explorer().isFlagVisible() && view.area.x > 0, "restore explorer");
    draw();
    for (int i = 7; i > 0; --i) {
        key('W', Ex_KeyModCtrl);
        check(window.tabCount() == i - 1, "close active tab");
    }
    check(!view.document().valid(), "empty workspace");
    draw();
    check(window.load("res/Alpine.svg"), "reopen after closing last tab");
    draw();
    fs::remove_all(dir);
}

int32 runTest(void*) {
    check(initRes(), "resources");
    testViewer();
    finiRes();
    std::puts("view_test: passed");
    return EXIT_SUCCESS;
}

} // namespace

int main(int argc, char* argv[]) {
    dprint_verbose = 0;
    WatchApp app;
    ExApp::init(&app, argc, argv);
    check(app.init(16U, 0U), "main watch");
    const Options options;
    WatchGui gui(options);
    const int result = ExApp::runGui(gui, runTest);
    (void)app.fini();
    ExApp::fini(result);
    return result;
}
