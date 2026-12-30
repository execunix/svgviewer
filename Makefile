#
# Copyleft 2007 C.H Park <execunix@gmail.com>
# SPDX-License-Identifier: MIT
#

#############################################################################
# Tool Chain
CONF_X11 ?= y

#############################################################################
# Make options
GOALS := $(or $(filter all clean release test install strip,$(MAKECMDGOALS)),all)

#############################################################################
# Targets start here
.PHONY: all appsvgviewer clean release test install strip
all clean release test install strip: appsvgviewer

appsvgviewer:
	$(MAKE) -C $@ $(GOALS) CONF_X11=$(CONF_X11) $(if $(OUTDIR),OUTDIR="$(abspath $(OUTDIR))") $(if $(PKGDIR),PKGDIR="$(abspath $(PKGDIR))")
