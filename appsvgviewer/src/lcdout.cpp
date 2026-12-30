/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "lcdout.h"
#include "view/wndmain.h"
#ifdef CONF_X11
#include <X11/Xutil.h>
#endif

void LcdOut::onFlush(WndMain* window, const ExRegion*) {
#ifdef CONF_X11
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
