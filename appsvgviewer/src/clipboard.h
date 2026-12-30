/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef __clipboard_h__
#define __clipboard_h__

#include "svgdoc.h"
#include <extk2.h>

bool copyVector(HWND owner, const SvgDoc& doc, std::string& error, bool* objects = nullptr, bool shapesOnly = false);

#ifdef CONF_X11
void releaseClipboard();
#endif

#endif//__clipboard_h__
