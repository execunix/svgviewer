#
# Copyleft 2007 C.H Park <execunix@gmail.com>
# SPDX-License-Identifier: MIT
#

#############################################################################
# Tool Chain
override CONF := _win32
include viewer.mk

#############################################################################
# Make options
# The shared rules normally assume the app lives inside the EXTK checkout.
override TGTDIR := appsvgviewer
override EXUX_SRCS := $(notdir $(wildcard $(TOPDIR)/libex2/exux/*.cpp))
override PACKAGES := cairo freetype2 libjpeg libpng harfbuzz icu-uc icu-i18n $(SVG_PKGS)
CPPFLAGS += -I$(TOPDIR)/appcommon
include $(TOPDIR)/mkcore/extk-win32.mk
include resources.mk
STRIP ?= strip

#############################################################################
# Targets start here
$(TARGET): $(APPOBJS) $(CAIRO_OBJ) $(TOOLKIT) $(CORE) | $(RES)
	$(CXX) -mwindows $^ $(LDFLAGS) $(LIBS) $(LDLIBS) -o $@

# Relative paths work both in an MSYS2 shell and under a cross-build runner.
test: all
	$(RM) "$(OBJDIR)/sample.png"
	cd "$(OBJDIR)" && $(RUNNER) "../$(notdir $(TARGET))" --snapshot sample.png
	test -s "$(OBJDIR)/sample.png"
