#
# Copyleft 2007 C.H Park <execunix@gmail.com>
# SPDX-License-Identifier: MIT
#

# Compile EXTK's FreeType, libpng and zlib sources for both Linux and Windows.
# Keep all objects and archives in the viewer's configuration directory.
FT := freetype-2.10.1
PNG := libpng-1.6.37
ZLIB := zlib-1.3.1
FT_UNITS := autofit/autofit base/ftbase base/ftbbox base/ftbdf base/ftbitmap base/ftcid \
    base/ftdebug base/ftfstype base/ftgasp base/ftglyph base/ftgxval base/ftinit base/ftmm \
    base/ftotval base/ftpatent base/ftpfr base/ftstroke base/ftsynth base/ftsystem base/fttype1 \
    base/ftwinfnt bdf/bdf cache/ftcache cff/cff cid/type1cid gzip/ftgzip lzw/ftlzw pcf/pcf \
    pfr/pfr psaux/psaux pshinter/pshinter psnames/psmodule raster/raster sfnt/sfnt \
    smooth/smooth truetype/truetype type1/type1 type42/type42 winfonts/winfnt
PNG_UNITS := png pngerror pngget pngmem pngpread pngread pngrio pngrtran pngrutil pngset \
    pngtrans pngwio pngwrite pngwtran pngwutil
Z_UNITS := adler32 compress crc32 deflate infback inffast inflate inftrees trees uncompr zutil
CSRCS := $(addsuffix .c,$(addprefix $(FT)/src/,$(FT_UNITS)) $(addprefix $(PNG)/,$(PNG_UNITS)) \
    $(addprefix $(ZLIB)/,$(Z_UNITS)))
COBJS := $(addprefix $(OBJDIR)/,$(CSRCS:.c=.o))
SUPPORT := $(OBJDIR)/libexgl-support.a
CODEC_INCS := -I$(TOPDIR)/$(PNG) -I$(TOPDIR)/$(ZLIB)
SUPPORT_INCS := -I$(TOPDIR)/$(FT)/include $(CODEC_INCS)

vpath %.c $(TOPDIR)

$(OBJDIR)/$(FT)/%.o: override CFLAGS += -DFT2_BUILD_LIBRARY -DFT_CONFIG_OPTION_SYSTEM_ZLIB
$(OBJDIR)/%.o: %.c $(OBJDIR)/%.d support.mk
	@mkdir -p $(dir $@)
	$(CC) $(DEPFLAGS) $(SUPPORT_INCS) $(CPPFLAGS) $(CFLAGS) $(if $(filter y,$(RELEASE_BUILD)),-O2,-g) -c $< -o $@

$(SUPPORT): $(COBJS) support.mk
	$(RM) $@.tmp
	$(AR) rcs $@.tmp $(COBJS)
	mv -f $@.tmp $@
