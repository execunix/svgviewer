#
# Copyleft 2007 C.H Park <execunix@gmail.com>
# SPDX-License-Identifier: MIT
#

PKGDIR := ../pkg/bin$(CONF)$(MACH)
.PHONY: install strip
BOLD_FONT := $(dir $(FONT))NanumGothicBold.ttf
RES := $(OUTDIR)/res/Alpine.svg $(OUTDIR)/res/font/NanumGothic.ttf $(OUTDIR)/res/font/NanumGothicBold.ttf
$(OUTDIR)/res/Alpine.svg: res/Alpine.svg
$(OUTDIR)/res/font/NanumGothic.ttf: $(FONT)
$(OUTDIR)/res/font/NanumGothicBold.ttf: $(BOLD_FONT)
$(RES):
	@mkdir -p $(dir $@)
	install -m 0644 $< $@

strip: all
	$(STRIP) -d $(TARGET)

install: strip
	install -d "$(PKGDIR)/res/font"
	install -m 0755 "$(TARGET)" "$(PKGDIR)/"
	install -m 0644 res/Alpine.svg "$(PKGDIR)/res/"
	install -m 0644 $(FONT) $(BOLD_FONT) "$(PKGDIR)/res/font/"
	install -m 0644 ../LICENSE ../NOTICE "$(PKGDIR)/"
	install -m 0644 $(TOPDIR)/../LICENSE "$(PKGDIR)/LICENSE-EXTK"
	install -m 0644 $(TOPDIR)/$(FT)/docs/FTL.TXT "$(PKGDIR)/LICENSE-FreeType"
	install -m 0644 $(TOPDIR)/$(PNG)/LICENSE "$(PKGDIR)/LICENSE-libpng"
	install -m 0644 $(TOPDIR)/$(ZLIB)/LICENSE "$(PKGDIR)/LICENSE-zlib"
