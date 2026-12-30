/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "watch.h"
#include "clipboard.h"
#include "appsvgviewer.h"
#include "res.h"
#include "view/wndmain.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>

int32 WatchApp::runApp(const Options& options) {
    if (!init(16U, 0U)) return EXIT_FAILURE;
    struct Finalize {
        WatchApp& app;
        ~Finalize() { (void)app.fini(); }
    } finalize{*this};

    WatchGui gui(options);
    return ExApp::runGui(gui, [](void* data) {
        return static_cast<WatchGui*>(data)->runGui();
    }, &gui, 16U);
}

#ifdef CONF_X11
uint32 WatchGui::onX11(ExWatch* watch, const epoll_event* event) {
    return onXeventSample(watch, event);
}
#endif

int32 WatchGui::runGui() {
    const bool interactive = options.snapshot.empty();
    struct Cleanup {
        WatchGui& gui;
        ~Cleanup() {
            finiRes();
#ifdef CONF_X11
            releaseClipboard();
            if (ExApp::x11.display) {
                (void)gui.ioDel(ConnectionNumber(ExApp::x11.display));
                (void)ExApp::finiX11(&gui);
            }
#endif
        }
    } cleanup{*this};

    if (interactive) {
#ifdef CONF_X11
        if (!ExApp::initX11(this) || !ioAdd(x11Handler, ConnectionNumber(ExApp::x11.display))) {
            std::fputs("svgviewer: cannot open X11. Check DISPLAY or use --snapshot.\n", stderr);
            return EXIT_FAILURE;
        }
#elif !defined(WIN32)
        std::fputs("svgviewer: use --snapshot or build with CONF_X11=y.\n", stderr);
        return EXIT_FAILURE;
#endif
    }

    if (!initRes()) {
        std::fputs("svgviewer: cannot load a font. Set EX_FONT to a font file.\n", stderr);
        return EXIT_FAILURE;
    }
    WndMain window;
    if (!window.start(interactive)) {
        std::fputs("svgviewer: cannot initialize the window.\n", stderr);
        return EXIT_FAILURE;
    }
    const auto open = [&](const std::string& path) {
        std::error_code ec;
        namespace fs = std::filesystem;
        if (!interactive && fs::equivalent(fs::u8path(path), fs::u8path(options.snapshot), ec)) {
            std::fputs("svgviewer: refusing to overwrite an input SVG.\n", stderr);
            return false;
        }
        return window.load(path);
    };
    if (options.files.empty()) {
        if (!open(sampleFile())) return EXIT_FAILURE;
    } else {
        for (const auto& path : options.files) {
            if (!open(path) && !interactive) return EXIT_FAILURE;
        }
        if (!window.tabCount()) return EXIT_FAILURE;
    }
    if (!interactive) {
        if (!window.snapshot(options.snapshot)) {
            std::fprintf(stderr, "svgviewer: could not save %s\n", options.snapshot.c_str());
            return EXIT_FAILURE;
        }
        return EXIT_SUCCESS;
    }
    (void)window.flush();
    const int32 result = ExMainLoop();
    return window.failed() ? EXIT_FAILURE : result;
}
