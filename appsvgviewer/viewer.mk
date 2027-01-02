#
# Copyleft 2007 C.H Park <execunix@gmail.com>
# SPDX-License-Identifier: MIT
#

-include ../local.mk

# Paths supplied by the caller are relative to the viewer repository.
EXTK_DIR ?= ../extk/extk-1.2
TOPDIR := $(abspath $(if $(filter /%,$(EXTK_DIR)),$(EXTK_DIR),../$(EXTK_DIR)))
ifeq ($(wildcard $(TOPDIR)/mkcore/config.mk),)
$(error EXTK not found. Set EXTK_DIR to the extk-1.2 directory or see README.md)
endif
OUTDIR ?= ../out/$(if $(filter y,$(RELEASE_BUILD)),rel,dbg)
override CONF_IMM_JPEG := n
include $(TOPDIR)/mkcore/config.mk
include $(TOPDIR)/libex2/exgl.mk

.DEFAULT_GOAL := all
FONT := $(TOPDIR)/appdemo/res/font/NanumGothic.ttf
include resources.mk

CONF_CAIRO ?= n
OBJDIR := $(OUTDIR)/appsvgviewer$(CONF)$(MACH)$(if $(filter y,$(CONF_CAIRO)),_cairo)
BINEXT := $(if $(filter _win32,$(CONF)),exe,bin)
TARGET := $(OBJDIR)_a.$(BINEXT)
CORE := $(OUTDIR)/libex2$(CONF)$(MACH).a
STRIP ?= $(CCPREFIX)strip

include support.mk

INCS := $(EXUX_INCS)
ifeq ($(CONF_CAIRO),y)
include $(TOPDIR)/mkcore/cairo.mk
PKG_CONFIG ?= pkg-config
ifneq ($(MAKECMDGOALS),clean)
CAIRO_LIBS := $(shell $(PKG_CONFIG) --libs cairo-ft)
ifeq ($(strip $(CAIRO_LIBS)),)
$(error Install the Cairo development package with cairo-ft support)
endif
INCS += -I$(TOPDIR)/appcommon $(shell $(PKG_CONFIG) --cflags cairo-ft)
endif
else ifneq ($(CONF_CAIRO),n)
$(error CONF_CAIRO must be y or n)
endif
INCS += -Isrc $(SUPPORT_INCS)

# cairo.mk supplies the optional adapter from EXTK's appcommon directory.
APPSRCS := $(filter-out src/appgl.cpp,$(sort $(wildcard src/*.cpp src/view/*.cpp)))
APPOBJS := $(addprefix $(OBJDIR)/,$(APPSRCS:.cpp=.o)) $(CAIRO_OBJ)
COMMON_OBJS := $(filter-out $(OBJDIR)/src/appsvgviewer.o,$(APPOBJS))
TEST_NAMES += svgdoc_test drawing_test editor_test
TESTS := $(addprefix $(OBJDIR)/,$(addsuffix .$(BINEXT),$(TEST_NAMES)))
CXXSRCS := $(APPSRCS) $(addprefix tests/,$(addsuffix .cpp,$(TEST_NAMES)))
GUI_TARGETS := $(TARGET) $(TESTS)
# Resolve AppGl and EXGL against Cairo's FreeType before the bundled fallback.
GUI_LIBS = $(TOOLKIT) $(CORE) $(CAIRO_LIBS) $(SUPPORT) $(LIBS) $(LDLIBS)

DFLAG += -Wall $(if $(filter y,$(RELEASE_BUILD)),-O2 -D_FORTIFY_SOURCE=2,-O0 -g -D_DEBUG -DDPRINT)
CXXFLAGS += $(DFLAG) $(INCS) $(CPPFLAGS) -std=c++17

.PHONY: all clean release test
all: $(TARGET)
release: strip

$(OBJDIR)/%.o: %.cpp $(OBJDIR)/%.d viewer.mk $(firstword $(MAKEFILE_LIST))
	@mkdir -p $(dir $@)
	$(CXX) $(DEPFLAGS) $(CXXFLAGS) -c $< -o $@

$(TARGET): $(APPOBJS) | $(RES)
	$(CXX) $(GUI_FLAGS) $(LDFLAGS) $(APPOBJS) $(GUI_LIBS) -o $@

$(TESTS): $(OBJDIR)/%.$(BINEXT): $(OBJDIR)/tests/%.o $(COMMON_OBJS)
	$(CXX) $(LDFLAGS) $< $(COMMON_OBJS) $(GUI_LIBS) -o $@

$(GUI_TARGETS): $(SUPPORT)

clean:
	$(RM) -r $(OBJDIR) $(TARGET)
