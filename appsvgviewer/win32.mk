#
# Copyleft 2007 C.H Park <execunix@gmail.com>
# SPDX-License-Identifier: MIT
#

override CONF := _win32
include viewer.mk

# The GCC implementation of EXTK text layout uses the ICU C++ API.
PKG_CONFIG ?= pkg-config
ifneq ($(MAKECMDGOALS),clean)
ICU_INCS := $(shell $(PKG_CONFIG) --cflags icu-uc)
ICU_LIBS := $(shell $(PKG_CONFIG) --libs icu-uc)
ifeq ($(strip $(ICU_LIBS)),)
$(error Install the ICU development package for your MSYS2 environment)
endif
endif

TOOLKIT := $(OBJDIR)/libexux.a
EXUX_SRCS := $(notdir $(wildcard $(TOPDIR)/libex2/exux/*.cpp))
EXUX_OBJS := $(addprefix $(OBJDIR)/,$(EXUX_SRCS:.cpp=.o))
CXXSRCS += $(EXUX_SRCS)
vpath %.cpp $(TOPDIR)/libex2/exux

DFLAG += -DWIN32 -finput-charset=UTF-8 -fexec-charset=UTF-8
INCS += $(ICU_INCS)
LIBS += $(ICU_LIBS) -lgdi32 -luser32 -lshell32 -limm32 -lws2_32
GUI_FLAGS := -mwindows

.PHONY: force-libex2
# Supply local codec headers instead of probing MSYS2 for libpng.
$(CORE): force-libex2
	$(MAKE) -C $(TOPDIR)/libex2/target-ar all CONF=_win32 OUTDIR="$(OUTDIR)" \
	    CONF_IMAGE_JPEG=$(CONF_IMAGE_JPEG) WIN_PKGS= INCS="$(EXTK_INCS) $(CODEC_INCS)"

$(TOOLKIT): $(EXUX_OBJS) win32.mk
	$(RM) $@.tmp
	$(AR) rcs $@.tmp $(filter %.o,$^)
	mv -f $@.tmp $@

$(GUI_TARGETS): $(TOOLKIT) $(CORE)

# Relative paths work both in an MSYS2 shell and under a cross-build runner.
test: all $(TESTS)
	cd "$(OBJDIR)" && $(RUNNER) ./svgdoc_test.exe
	cd "$(OBJDIR)" && $(RUNNER) ./drawing_test.exe ../res/Alpine.svg
	cd "$(OBJDIR)" && $(RUNNER) ./editor_test.exe
	$(RM) "$(OBJDIR)/sample.png"
	cd "$(OBJDIR)" && $(RUNNER) "../$(notdir $(TARGET))" --snapshot sample.png
	test -s "$(OBJDIR)/sample.png"

include $(TOPDIR)/mkcore/depend.mk
