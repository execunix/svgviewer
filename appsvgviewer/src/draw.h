/*
 * Copyright (C) 2007 C.H Park <execunix@gmail.com>
 * SPDX-License-Identifier:     MIT
 */

#ifndef __draw_h__
#define __draw_h__

#include <exgl.h>
#if CONF_CAIRO
#include <appgl.h>
#endif

namespace Ui {
#if CONF_CAIRO
using Context = AppGl;
#else
using Context = ExglCtx;
#endif
} // namespace Ui

#endif//__draw_h__
