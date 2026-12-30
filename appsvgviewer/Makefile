#
# Copyleft 2007 C.H Park <execunix@gmail.com>
# SPDX-License-Identifier: MIT
#

#############################################################################
# Tool Chain
CONF_X11 ?= y
-include ../local.mk

# Paths supplied by the caller are relative to the viewer repository.
EXTK_DIR ?= ../extk/extk-1.2
TOPDIR := $(if $(filter /%,$(EXTK_DIR)),$(EXTK_DIR),../$(EXTK_DIR))
ifeq ($(wildcard $(TOPDIR)/mkcore/config.mk),)
$(error EXTK not found. Set EXTK_DIR to the extk-1.2 directory or see README.md)
endif
OUTDIR ?= ../out/$(if $(filter y,$(RELEASE_BUILD)),rel,dbg)
PKG_CONFIG ?= pkg-config
include $(TOPDIR)/mkcore/config.mk
include $(TOPDIR)/libex2/exgl.mk

#############################################################################
# Make options
OBJDIR := $(OUTDIR)/appsvgviewer$(CONF)$(MACH)
PKGDIR := ../pkg/bin$(CONF)$(MACH)
FONT := $(TOPDIR)/appdemo/res/font/NanumGothic.ttf
TARGET := $(OBJDIR)_a.bin
TOOLKIT := $(OUTDIR)/libextk$(CONF)$(MACH).a
CORE := $(OUTDIR)/libex2$(CONF)$(MACH).a

DFLAG += -Wall $(if $(filter y,$(RELEASE_BUILD)),-O2 -D_FORTIFY_SOURCE=2,-O0 -g -D_DEBUG -DDPRINT)
DFLAG += $(if $(filter _a64 _arm,$(MACH)),-DSTDCPP_EABI)
ifeq ($(CONF_X11),y)
DFLAG += -DCONF_X11
LIBS += -lX11
endif

include $(TOPDIR)/mkcore/cairo.mk
ifneq ($(MAKECMDGOALS),clean)
SVG_PKGS := 'librsvg-2.0 >= 2.52' pangocairo
ifneq ($(shell $(PKG_CONFIG) --exists $(SVG_PKGS) && echo y),y)
$(error Install librsvg-2.0 >= 2.52 and pangocairo development files for the target)
endif
SVG_INCS := $(shell $(PKG_CONFIG) --cflags $(SVG_PKGS))
SVG_LIBS := $(shell $(PKG_CONFIG) --libs $(SVG_PKGS))
endif

APPSRCS := $(sort $(wildcard src/*.cpp src/view/*.cpp))
CXXSRCS := $(APPSRCS) tests/svgdoc_test.cpp tests/view_test.cpp tests/files_test.cpp
APPOBJS := $(addprefix $(OBJDIR)/,$(APPSRCS:.cpp=.o))
INCS := $(EXUX_INCS) -I$(TOPDIR)/appcommon -Isrc $(CAIRO_INCS) $(SVG_INCS)
CXXFLAGS += $(DFLAG) $(INCS) $(CPPFLAGS) -std=c++17
LIBS += $(SVG_LIBS) $(CAIRO_LIBS) $(RENDER_LIBS) -licui18n -licuuc -licudata -lpthread -lm
GUI_LIBS := $(CAIRO_OBJ) $(TOOLKIT) $(CORE) $(LIBS) $(LDLIBS)
STRIP ?= $(CCPREFIX)strip

#############################################################################
# Targets start here
.PHONY: all clean strip release install test force-libextk
RES := $(OUTDIR)/res/Alpine.svg $(OUTDIR)/res/font/NanumGothic.ttf
all: $(TARGET)

$(OUTDIR)/res/Alpine.svg: res/Alpine.svg
$(OUTDIR)/res/font/NanumGothic.ttf: $(FONT)
$(RES):
	@mkdir -p $(dir $@)
	install -m 0644 $< $@

$(OBJDIR)/%.o: %.cpp $(OBJDIR)/%.d Makefile
	@mkdir -p $(dir $@)
	$(CXX) $(DEPFLAGS) $(CXXFLAGS) -c $< -o $@

# libextk also checks the matching libex2 archive in the viewer output tree.
$(TOOLKIT): force-libextk
	$(MAKE) -C $(TOPDIR)/libex2/exux target-ar CONF_X11=$(CONF_X11) OUTDIR="$(OUTDIR)"

$(TARGET): $(APPOBJS) $(CAIRO_OBJ) $(TOOLKIT) | $(RES)
	$(CXX) $(LDFLAGS) $(APPOBJS) $(GUI_LIBS) -o $@

FILE_TEST := $(OBJDIR)/files_test.bin
DOC_TEST := $(OBJDIR)/svgdoc_test.bin
VIEW_TEST := $(OBJDIR)/view_test.bin
VIEW_OBJS := $(filter-out $(OBJDIR)/src/appsvgviewer.o,$(APPOBJS)) $(OBJDIR)/tests/view_test.o

$(DOC_TEST): $(OBJDIR)/src/svgdoc.o $(OBJDIR)/tests/svgdoc_test.o
	$(CXX) $(LDFLAGS) $^ $(SVG_LIBS) -o $@

$(VIEW_TEST): $(VIEW_OBJS) $(CAIRO_OBJ) $(TOOLKIT)
	$(CXX) $(LDFLAGS) $(VIEW_OBJS) $(GUI_LIBS) -o $@

$(FILE_TEST): $(OBJDIR)/src/files.o $(OBJDIR)/tests/files_test.o $(TOOLKIT)
	$(CXX) $(LDFLAGS) $^ $(CORE) $(LIBS) -o $@

test: all $(DOC_TEST) $(VIEW_TEST) $(FILE_TEST)
	TMPDIR="$(OBJDIR)" $(FILE_TEST)
	TMPDIR="$(OBJDIR)" $(DOC_TEST)
	TMPDIR="$(OBJDIR)" DISPLAY= $(VIEW_TEST)
	DISPLAY= $(TARGET) --snapshot "$(OBJDIR)/sample.png" res/Alpine.svg
	test -s "$(OBJDIR)/sample.png"

strip: all
	$(STRIP) -d $(TARGET)

release: strip

install: strip
	install -d "$(PKGDIR)/res/font"
	install -m 0755 "$(TARGET)" "$(PKGDIR)/"
	install -m 0644 res/Alpine.svg "$(PKGDIR)/res/"
	install -m 0644 $(FONT) "$(PKGDIR)/res/font/"
	install -m 0644 ../LICENSE ../NOTICE "$(PKGDIR)/"
	install -m 0644 $(TOPDIR)/../LICENSE "$(PKGDIR)/LICENSE-EXTK"

clean:
	$(RM) -r $(OBJDIR) $(TARGET)

GUI_TARGETS := $(TARGET)
include $(TOPDIR)/mkcore/depend.mk
