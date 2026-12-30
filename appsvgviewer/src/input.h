/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef __input_h__
#define __input_h__

#include <extk2.h>

#ifdef WIN32
// Match the key modifiers that EXTK supplies on X11.
constexpr int64 Ex_KeyModShift = 1LL;
constexpr int64 Ex_KeyModCtrl = 2LL;
constexpr int64 Ex_KeyModAlt = 4LL;
#endif

#endif//__input_h__
