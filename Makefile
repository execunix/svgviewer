#
# Copyleft 2007 C.H Park <execunix@gmail.com>
# SPDX-License-Identifier: MIT
#

#############################################################################
# Tool Chain
CONF_X11 ?= y

#############################################################################
# Make options
WIN32 := $(if $(filter win32,$(MAKECMDGOALS))$(filter Windows_NT,$(OS)),y,n)
GOALS := $(or $(filter all clean release test install strip,$(MAKECMDGOALS)),all)

#############################################################################
# Targets start here
.PHONY: all appsvgviewer win32 clean release test install strip
all win32 clean release test install strip: appsvgviewer

appsvgviewer:
	$(MAKE) -C $@ $(if $(filter y,$(WIN32)),-f win32.mk,CONF_X11=$(CONF_X11)) $(GOALS) \
	    $(if $(OUTDIR),OUTDIR="$(abspath $(OUTDIR))") $(if $(PKGDIR),PKGDIR="$(abspath $(PKGDIR))")
