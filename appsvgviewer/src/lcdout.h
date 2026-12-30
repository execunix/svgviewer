/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef __lcdout_h__
#define __lcdout_h__

#include <extk2.h>

class WndMain;

class LcdOut {
public:
    bool mapped = false;
    void onFlush(WndMain* window, const ExRegion* update);
};

#endif//__lcdout_h__
