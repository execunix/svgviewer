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

namespace {

void usage(FILE* output) {
    std::fputs("Usage: appsvgviewer [--snapshot FILE.png] [--] [FILE.svg ...]\n"
               "       appsvgviewer --help\n"
               "Without a file, open the bundled example.\n"
               "Ctrl+Tab  Next tab     Ctrl+W  Close tab     Ctrl+B  Explorer\n"
               "Ctrl+O  Open     R  Reload     F  Fit     1  Actual size\n"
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

int main(int argc, char* argv[]) {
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
    ExApp::init(&app, argc, argv);
    int result = EXIT_FAILURE;
    try {
        result = app.runApp(options);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "svgviewer: %s\n", e.what());
    }
    ExApp::fini(result);
    return result;
}
