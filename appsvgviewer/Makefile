#
# Copyleft 2007 C.H Park <execunix@gmail.com>
# SPDX-License-Identifier: MIT
#

CONF_X11 ?= y
TEST_NAMES := files_test view_test
include viewer.mk

TOOLKIT := $(OUTDIR)/libextk$(CONF)$(MACH).a
DFLAG += $(if $(filter _a64 _arm,$(MACH)),-DSTDCPP_EABI)
ifeq ($(CONF_X11),y)
DFLAG += -DCONF_X11
LIBS += -lX11 -lxcb
endif
LIBS += -licuuc -lpthread -lm

# EXTK passes these include paths to its core build in a different directory.
# Use its configured header roots and the bundled codecs, keeping the SDK sysroot.
.PHONY: force-libextk
$(TOOLKIT): force-libextk
	$(MAKE) -C $(TOPDIR)/libex2/exux target-ar CONF_X11=$(CONF_X11) \
	    CONF_IMAGE_JPEG=$(CONF_IMAGE_JPEG) OUTDIR="$(OUTDIR)" \
	    INCS="$(EXUX_INCS) $(SUPPORT_INCS)"

$(GUI_TARGETS): $(TOOLKIT)

test: all $(TESTS)
	TMPDIR="$(OBJDIR)" $(OBJDIR)/files_test.bin
	TMPDIR="$(OBJDIR)" $(OBJDIR)/svgdoc_test.bin
	TMPDIR="$(OBJDIR)" $(OBJDIR)/drawing_test.bin
	TMPDIR="$(OBJDIR)" $(OBJDIR)/editor_test.bin
	TMPDIR="$(OBJDIR)" DISPLAY= $(OBJDIR)/view_test.bin
	DISPLAY= $(TARGET) --snapshot "$(OBJDIR)/sample.png" res/Alpine.svg
	test -s "$(OBJDIR)/sample.png"

include $(TOPDIR)/mkcore/depend.mk
