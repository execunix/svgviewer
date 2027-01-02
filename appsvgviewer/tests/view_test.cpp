/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "appsvgviewer.h"
#include "res.h"
#include "view/wndmain.h"
#include "watch.h"

#include <cmath>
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

void checkNestedDrawing(ExWidget& widget) {
    const auto rect = widget.calcRect();
    const int ox = rect.x + 2, oy = rect.y + 3;
    ExCanvas layer;
    layer.origin.set(ox, oy);
    check(layer.init(8, 4) && layer.fbo.fill(0), "prepare offset layer");
    const ExRegion outer(ExBox(ox + 2, oy, ox + 4, oy + 2));
    ExRegion damage(ExBox(ox, oy, ox + 2, oy + 2));
    damage.combine(ExBox(ox + 6, oy, ox + 8, oy + 2));
#if CONF_CAIRO
    check(layer.prepare<AppGl>(), "prepare Cairo layer");
    auto& gc = layer.gc<AppGl>();
    check(gc.saveDraw(), "save outer draw");
    cairo_identity_matrix(gc);
    gc.clip(&outer);
    cairo_translate(gc, 10, 11);
    cairo_move_to(gc, 7, 8);
#else
    auto& gc = layer.gc();
    check(gc.saveDraw(), "save outer draw");
    gc.identityMatrix();
    gc.clip(&outer);
    gc.rectangle(ox + 2, oy, 2, 1);
    gc.clip();
    ExglClip clip(&gc, ExglRect(ox + 2, oy, 1, 2));
    const auto* const callerClip = gc.clipObj;
    gc.translate(10, 11);
    gc.moveTo(7, 8);

    // A callback needing a local save must leave the last slot and pixels intact.
    for (int i = 1; i < ExglCtx::SaveCapacity - 1; ++i) gc.save();
    widget.drawFunc(&layer, &widget, &damage);
    uint32 untouched = 0;
    check(gc.depth == ExglCtx::SaveCapacity - 1 && gc.status() == ExglStatus::Ok &&
          layer.fbo.getPixel(0, 0, untouched) && !untouched, "skip drawing without a local save slot");
    for (int i = 1; i < ExglCtx::SaveCapacity - 1; ++i) gc.restore();
#endif
    widget.drawFunc(&layer, &widget, &damage);
    double x, y;
#if CONF_CAIRO
    cairo_matrix_t matrix;
    cairo_get_matrix(gc, &matrix);
    cairo_get_current_point(gc, &x, &y);
    check(matrix.x0 == 10 - layer.origin.x && matrix.y0 == 11 - layer.origin.y &&
          cairo_has_current_point(gc) && x == 7 && y == 8, "restore caller matrix and path");
    cairo_identity_matrix(gc);
    double left, top, right, bottom;
    cairo_clip_extents(gc, &left, &top, &right, &bottom);
    check(left == 2 && top == 0 && right == 4 && bottom == 2, "restore caller clip in layer pixels");
    gc.restoreDraw();
    check(cairo_status(gc) == CAIRO_STATUS_SUCCESS, "balanced draw state");
#else
    gc.getCurrentPoint(x, y);
    check(gc.damage == &outer && gc.clipObj == callerClip && gc.clipped && gc.clipBox == ExBox(2, 0, 4, 1),
          "restore caller region, widget clip and rectangle");
    check(gc.getMatrix().x0() == 10 && gc.getMatrix().y0() == 11 && gc.hasCurrentPoint() && x == 7 && y == 8,
          "restore caller matrix and path");
    clip.restore();
    gc.restoreDraw();
    check(gc.depth == 0 && gc.status() == ExglStatus::Ok, "balanced draw state");
#endif
    for (int j = 0; j < 4; ++j) {
        for (int i = 0; i < 8; ++i) {
            uint32 pixel = 0;
            const bool visible = j < 2 && (i < 2 || i >= 6);
            check(layer.fbo.getPixel(i, j, pixel) && pixel == (visible ? 0xff000000U | Ui::Panel : 0U),
                  "preserve disjoint damage and canvas origin");
        }
    }
}

void checkViewportDamage(WndMain& window) {
    const auto center = window.view().area.center();
    auto* const view = window.getSelectable(center);
    check(view == &window.view(), "find the document widget");
    ExCanvas layer;
    layer.origin = center;
    check(layer.init(8, 4) && layer.fbo.fill(0), "prepare viewport capture");
    const int x = center.x, y = center.y;
    ExRegion damage(ExBox(x, y, x + 2, y + 2));
    damage.combine(ExBox(x + 6, y + 2, x + 8, y + 4));
#if !CONF_CAIRO
    auto& gc = layer.gc();
    // A cached image only needs saveDraw. The empty page also clips its labels.
    const int needed = window.view().document().valid() ? 1 : 2;
    const int depth = ExglCtx::SaveCapacity - needed;
    for (int i = 0; i < depth; ++i) gc.save();
#endif
    view->drawFunc(&layer, view, &damage);
#if !CONF_CAIRO
    check(gc.depth == depth && gc.status() == ExglStatus::Ok, "restore viewport save slots");
    for (int i = 0; i < depth; ++i) gc.restore();
#endif
    for (int j = 0; j < 4; ++j) {
        for (int i = 0; i < 8; ++i) {
            uint32 expected = 0, pixel = 0;
            if (damage.contain(x + i, y + j))
                check(window.canvas->fbo.getPixel(x + i, y + j, expected) && expected, "visible viewport pixel");
            check(layer.fbo.getPixel(i, j, pixel) && pixel == expected, "clip viewport to disjoint damage");
        }
    }
}

void testViewer() {
    WndMain window;
    check(window.start(false), "memory canvas");
    check(window.load("res/Alpine.svg"), "open sample");
    namespace fs = std::filesystem;
    check(window.explorer().selection() == fs::current_path().string(), "initial folder");
    const auto& view = window.view();
    const auto& image = window.canvas->fbo;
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
    checkNestedDrawing(window);
    checkViewportDamage(window);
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
        check(Ui::treeRowHeight() == size + 4 && Ui::iconScale() == size / 10.,
              "tree keeps two pixels above and below text and icons");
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
    checkViewportDamage(window);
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
    // Exercise real UI actions against the empty last tab, including a
    // non-destructive save, cancellation, and state restoration across tabs.
    resize.sz = ExSize(1280, 748);
    send(resize);
    key('F');
    const auto full = view.area;
    key('E');
    check(view.editing() && view.area.x == full.x && view.area.w < full.w && view.area.y > full.y,
          "show tools and property panel without moving the explorer");
    draw();
    auto* const properties = window.getPointOwner({view.area.right() + 2, view.area.y + 3});
    check(properties && properties->area.x == view.area.right(), "find the properties panel");
    checkNestedDrawing(*properties); // No selection takes the early return path.
    const auto pointer = [&](ExPoint where, uint32 event, uint32 kind) {
        ExMsg msg(None, event);
        msg.pt = where;
        const ExCbInfo info(kind, 0U, &msg);
        window.getSelectable(where)->invokeListener(Ex_CbActivate, &info);
    };
    const auto gesture = [&](ExPoint a, ExPoint b) {
        pointer(a, WM_LBUTTONDOWN, Ex_CbButPress);
        pointer(b, WM_MOUSEMOVE, Ex_CbPtrMove);
        draw();
        pointer(b, WM_LBUTTONUP, Ex_CbButRelease);
        check(!window.getCapture(), "release after editing");
    };
    const auto mid = view.area.center();
    key('M');
    gesture({mid.x - 70, mid.y - 60}, {mid.x + 70, mid.y + 60});
    const auto& shapes = view.document().drawing().shapes;
    check(shapes.size() == 1 && shapes.front().kind == Drawing::Kind::Rectangle, "create rectangle");
    const double startX = shapes.front().x, widthBefore = shapes.front().w;
    gesture(mid, {mid.x + 32, mid.y});
    check(shapes.front().x > startX, "drag object");
    key('Z', Ex_KeyModCtrl);
    check(std::abs(shapes.front().x - startX) < 1e-6, "single undo per drag");
    gesture({mid.x + 70, mid.y + 60}, {mid.x + 100, mid.y + 85});
    check(shapes.front().w > widthBefore, "corner resize");
    key('D', Ex_KeyModCtrl);
    check(shapes.size() == 2, "duplicate");
    key(VK_DELETE);
    check(shapes.size() == 1, "delete selected");
    key('Z', Ex_KeyModCtrl);
    check(shapes.size() == 2, "undo deletion");
    key('Y', Ex_KeyModCtrl);
    check(shapes.size() == 1, "redo deletion");
    key('A', Ex_KeyModCtrl);
    key(VK_RIGHT);
    check(shapes.front().x > startX, "nudge selection");
    const auto edited = view.document().xml();
    key('R');
    check(ExDialog::active(window), "protect unsaved changes on reload");
    key(VK_ESCAPE);
    key('W', Ex_KeyModCtrl);
    check(ExDialog::active(window) && window.tabCount() == 7, "protect unsaved changes on close");
    key(VK_ESCAPE);
    key('Q');
    check(ExDialog::active(window), "protect unsaved changes on quit");
    key(VK_ESCAPE);
    key(VK_TAB, Ex_KeyModCtrl);
    check(!view.editing(), "edit mode local to tab");
    key(VK_TAB, Ex_KeyModCtrl | Ex_KeyModShift);
    check(view.editing() && view.document().xml() == edited, "edits restored with tab");
    key('S', Ex_KeyModCtrl);
    check(ExDialog::active(window), "save picker");
    draw();
    key(VK_RETURN);
    const auto saved = (fs::path(selected).parent_path() / "5-edited.svg").string();
    check(!ExDialog::active(window) && view.document().path() == saved && fs::is_regular_file(saved),
          "save to suggested path");
    SvgDoc savedDoc;
    std::string reason;
    check(savedDoc.load(saved, reason) && savedDoc.xml() == edited, "save edited XML");
    check(savedDoc.load(selected, reason) && savedDoc.drawing().shapes.empty(), "leave original untouched");
    key('A', Ex_KeyModCtrl);
    key(VK_DOWN);
    const auto replaceSaved = [&] {
        key('S', Ex_KeyModCtrl | Ex_KeyModShift);
        key('L', Ex_KeyModCtrl);
        for (const char c : std::string("5-edited.svg")) send(ExMsg(None, WM_CHAR, c, 0));
        key(VK_RETURN);
        check(ExDialog::active(window), "replace prompts separately");
    };
    replaceSaved();
    key(VK_RETURN);
    check(!ExDialog::active(window) && savedDoc.load(saved, reason) && savedDoc.xml() == edited,
          "default action cancels replacement");
    replaceSaved();
    key(VK_TAB);
    key(VK_RETURN);
    check(!ExDialog::active(window) && savedDoc.load(saved, reason) && savedDoc.xml() != edited &&
          savedDoc.xml() == view.document().xml(), "explicit replacement");
    key('T');
    gesture(mid, mid);
    check(shapes.size() == 2 && shapes.back().kind == Drawing::Kind::Text, "text tool");
    send(ExMsg(None, WM_CHAR, 0xD55C, 0));
    send(ExMsg(None, WM_CHAR, 0xAE00, 0));
    key(VK_RETURN);
    check(shapes.back().text == u8"\uD55C\uAE00", "apply Unicode from the properties panel");
    key('Z', Ex_KeyModCtrl);
    key('Z', Ex_KeyModCtrl);
    check(view.document().xml() == savedDoc.xml(), "undo text field and creation separately");
    key('P');
    gesture({mid.x - 90, mid.y - 20}, {mid.x + 90, mid.y + 40});
    check(view.tool() == EditTool::Nodes && shapes.size() == 2, "curve tool switches to nodes");
    const double originalControl = shapes.back().path.at(1).control1.y;
    gesture({mid.x - 30, mid.y - 20}, {mid.x - 30, mid.y - 80});
    check(shapes.back().path.at(1).control1.y < originalControl, "drag Bezier control");
    key('Z', Ex_KeyModCtrl);
    key('Z', Ex_KeyModCtrl);
    key('M');
    pointer(mid, WM_LBUTTONDOWN, Ex_CbButPress);
    pointer({mid.x + 60, mid.y + 30}, WM_MOUSEMOVE, Ex_CbPtrMove);
    key(VK_ESCAPE);
    check(!window.getCapture() && view.document().xml() == savedDoc.xml(), "cancel drag without editing");
    key('E');
    check(!view.editing() && view.area.w == full.w && view.area.y == full.y, "restore view layout");
    draw();

    for (int i = 7; i > 0; --i) {
        key('W', Ex_KeyModCtrl);
        check(window.tabCount() == i - 1, "close active tab");
    }
    check(!view.document().valid(), "empty workspace");
    draw();
    checkViewportDamage(window);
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
