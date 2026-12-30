/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "lcdout.h"
#include "view/wndmain.h"
#ifdef CONF_X11
#include <X11/Xutil.h>
#endif

#ifdef WIN32
bool LcdOut::normalize(ExMsg& msg) {
    if (!msg.hwnd) return true;
    if (msg.message == WM_SYSKEYDOWN && msg.wParam == VK_UP) msg.message = WM_KEYDOWN;
    if (msg.message == WM_KEYDOWN) {
        // Replace the Win32 repeat count with EXTK modifiers, retaining the repeat flag.
        msg.lParam = (msg.lParam & 0x40000000LL)
            | (GetKeyState(VK_SHIFT) < 0 ? Ex_KeyModShift : 0)
            | (GetKeyState(VK_CONTROL) < 0 ? Ex_KeyModCtrl : 0)
            | (GetKeyState(VK_MENU) < 0 ? Ex_KeyModAlt : 0);
    } else if (msg.message == WM_MOUSEWHEEL || msg.message == WM_MOUSEHWHEEL) {
        POINT pt{msg.pt.x, msg.pt.y};
        if (!ScreenToClient(msg.hwnd, &pt)) return false;
        msg.pt.set(pt.x, pt.y);
    }
    return true;
}

namespace {

bool prepareFrame(WndMain* window) {
    const HWND hwnd = window->getHwnd();
    if (!hwnd || !window->canvas) return false;
    ExRegion painted;
    if (!window->drawFrame(painted)) return false;
    if (!painted.empty()) {
        const auto& box = painted.extent;
        const RECT rect{box.l, box.t, box.r, box.b};
        if (!InvalidateRect(hwnd, &rect, FALSE)) window->canvas->update.combine(box);
    }
    return true;
}

} // namespace

void LcdOut::onPaint(WndMain* window, const ExRegion*) {
    // A native resize can dispatch WM_PAINT outside the usual EXTK flush loop.
    const bool ready = prepareFrame(window);
    const HWND hwnd = window->getHwnd();
    PAINTSTRUCT paint{};
    const HDC dc = BeginPaint(hwnd, &paint);
    if (!dc) return;
    if (ready) {
        const auto& gc = window->canvas->gc;
        ExBox clip(paint.rcPaint);
        if (clip.intersect(0, 0, gc.width, gc.height)) {
            BITMAPINFO bitmap{};
            bitmap.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bitmap.bmiHeader.biWidth = gc.bpl / 4;
            bitmap.bmiHeader.biHeight = -clip.height();
            bitmap.bmiHeader.biPlanes = 1;
            bitmap.bmiHeader.biBitCount = 32;
            bitmap.bmiHeader.biCompression = BI_RGB;
            gc.flushSurface();
            const auto* bits = gc.bits + static_cast<size_t>(clip.t) * gc.bpl;
            if (!SetDIBitsToDevice(dc, clip.l, clip.t, clip.width(), clip.height(), clip.l, 0,
                                   0, clip.height(), bits, &bitmap, DIB_RGB_COLORS)) {
                dprint1("svgviewer: SetDIBitsToDevice failed (%lu)\n", GetLastError());
            }
        }
    }
    EndPaint(hwnd, &paint);
}
#endif

void LcdOut::onFlush(WndMain* window, const ExRegion*) {
#ifdef WIN32
    (void)prepareFrame(window);
#elif defined(CONF_X11)
    const auto& x11 = ExApp::x11;
    if (!x11.display) return;

    ExRegion painted;
    if (mapped && window->drawFrame(painted) && !painted.empty()) {
        // XImage borrows the current canvas, which may change on the next resize.
        const auto& gc = window->canvas->gc;
        gc.flushSurface();
        XImage* const image = XCreateImage(x11.display, x11.visual, x11.depth, ZPixmap, 0,
                                            reinterpret_cast<char*>(gc.bits), gc.width, gc.height, 32, gc.bpl);
        if (!image || image->bits_per_pixel != 32) {
            window->fail("X11 requires a 32-bit pixel buffer.");
        } else {
            const auto& rect = painted.extent;
            XPutImage(x11.display, window->getHwnd(), DefaultGC(x11.display, x11.screen),
                      image, rect.l, rect.t, rect.l, rect.t, rect.width(), rect.height());
            XFlush(x11.display);
        }
        if (image) {
            image->data = nullptr;
            XDestroyImage(image);
        }
    }
    // Xlib can buffer events while sending a frame, before the next socket wakeup.
    (void)onXeventSample(exWatchDisp, nullptr);
#endif
}
