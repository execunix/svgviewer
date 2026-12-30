/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#include "appsvgviewer.h"
#include "watch.h"

#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <string_view>
#ifdef WIN32
#include <exiconv.h>
#include <memory>
#include <shellapi.h>
#endif

namespace {

void usage(FILE* output) {
    std::fputs("Usage: appsvgviewer [--snapshot FILE.png] [--] [FILE.svg ...]\n"
               "       appsvgviewer --help\n"
               "Without a file, open the bundled example.\n"
               "Ctrl+Tab  Next tab     Ctrl+W  Close tab     Ctrl+B  Explorer\n"
               "Ctrl+plus/minus  UI font size     Ctrl+0  Reset UI font     Shift+wheel  Scroll tree sideways\n"
               "Ctrl+O  Open     Ctrl+C  Copy shapes and SVG     Ctrl+Shift+C  Shapes only\n"
               "R  Reload     F  Fit     1  Actual size\n"
               "+/- or wheel  Zoom     Drag or arrows  Pan     B  Background     Esc  Quit\n",
               output);
}

bool parse(int argc, char* argv[], Options& options) {
    bool positional = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (!positional && arg == "--") {
            positional = true;
        } else if (!positional && arg == "--snapshot" && options.snapshot.empty()) {
            if (++i >= argc || !argv[i][0] || argv[i][0] == '-') return false;
            options.snapshot = argv[i];
        } else if (!arg.empty() && (positional || arg[0] != '-')) {
            options.files.emplace_back(arg);
        } else {
            return false;
        }
    }
    return true;
}

} // namespace

#ifdef WIN32
int APIENTRY WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command, int show) {
    int argc = 0;
    std::unique_ptr<LPWSTR[], decltype(&LocalFree)> wide(
        CommandLineToArgvW(GetCommandLineW(), &argc), &LocalFree);
    if (!wide || argc < 1) return EXIT_FAILURE;
    std::vector<std::string> arguments(argc);
    std::vector<char*> pointers(argc + 1);
    for (int i = 0; i < argc; ++i) {
        if (!exWideToUtf8(wide[i], arguments[i])) return EXIT_FAILURE;
        pointers[i] = arguments[i].data();
    }
    auto* argv = pointers.data();
#else
int main(int argc, char* argv[]) {
#endif
    if (argc == 2 && (std::string_view(argv[1]) == "-h" || std::string_view(argv[1]) == "--help")) {
        usage(stdout);
        return EXIT_SUCCESS;
    }
    Options options;
    if (!parse(argc, argv, options)) {
        usage(stderr);
        return 2;
    }
    std::setlocale(LC_ALL, "");
    dprint_verbose = 0;
    WatchApp app;
#ifdef WIN32
    ExApp::init(&app, instance, previous, command, show);
#else
    ExApp::init(&app, argc, argv);
#endif
    int result = EXIT_FAILURE;
    try {
        result = app.runApp(options);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "svgviewer: %s\n", e.what());
    }
    ExApp::fini(result);
    return result;
}
