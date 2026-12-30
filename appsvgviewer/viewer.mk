#
# Copyleft 2007 C.H Park <execunix@gmail.com>
# SPDX-License-Identifier: MIT
#

-include ../local.mk

# Paths supplied by the caller are relative to the viewer repository.
EXTK_DIR ?= ../extk/extk-1.2
TOPDIR := $(if $(filter /%,$(EXTK_DIR)),$(EXTK_DIR),../$(EXTK_DIR))
ifeq ($(wildcard $(TOPDIR)/mkcore/config.mk),)
$(error EXTK not found. Set EXTK_DIR to the extk-1.2 directory or see README.md)
endif
OUTDIR ?= ../out/$(if $(filter y,$(RELEASE_BUILD)),rel,dbg)
PKG_CONFIG ?= pkg-config

.DEFAULT_GOAL := all
FONT := $(TOPDIR)/appdemo/res/font/NanumGothic.ttf
ifneq ($(MAKECMDGOALS),clean)
SVG_PKGS := 'librsvg-2.0 >= 2.52' pangocairo
ifneq ($(shell $(PKG_CONFIG) --exists $(SVG_PKGS) && echo y),y)
$(error Install librsvg-2.0 >= 2.52 and pangocairo development files for the target)
endif
endif
