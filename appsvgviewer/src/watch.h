/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef __watch_h__
#define __watch_h__

#include <extk2.h>

struct Options;

class WatchApp final : public ExWatch {
public:
    WatchApp() noexcept : ExWatch("App") {}
    int32 runApp(const Options& options);
};

class WatchGui final : public ExWatch {
public:
    explicit WatchGui(const Options& options) noexcept : ExWatch("Gui"), options(options) {}
    int32 runGui();

private:
    const Options& options;
#ifdef CONF_X11
    uint32 onX11(ExWatch* watch, const epoll_event* event);
    ExCallback x11Handler{this, &WatchGui::onX11};
#endif
};

#endif//__watch_h__
