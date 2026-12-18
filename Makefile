CC ?= cc
CFLAGS ?= -O2
CFLAGS += -std=gnu99 -Wall

# Where `make install` puts things. DESTDIR is the usual staging prefix for
# packagers: it's prepended at install time but never compiled in.
PREFIX ?= /usr/local
BINDIR ?= $(PREFIX)/bin
# The installed binary searches FONTDIR for fonts, between ./fonts and
# ~/.local/share/consolefonts. Build with FONTDIR= (empty) to leave it out.
FONTDIR ?= $(PREFIX)/share/curses-clock/fonts

FONTDIR_CFLAGS := $(if $(FONTDIR),-DFONTDIR=\"$(FONTDIR)\")

PKGS = glib-2.0 gio-2.0 json-glib-1.0
PKG_CFLAGS := $(shell pkg-config --cflags $(PKGS))
PKG_LIBS := $(shell pkg-config --libs $(PKGS))
LIBS = $(PKG_LIBS) -lncurses -lm

FONTS = $(wildcard fonts/*.psf.gz fonts/*.psfu) fonts/LICENSE.spleen fonts/LICENSE.terminus fonts/README.md

# FONTDIR is compiled in, so a change to it has to rebuild cclock. .fontdir
# records the value the last build used; when that changes, the old cclock is
# removed right here, while the Makefile is read, since a stamp file's
# timestamp isn't enough for make 3.81 (macOS), which only keeps to the second.
ifneq ($(shell cat .fontdir 2>/dev/null),$(FONTDIR))
$(shell rm -f cclock; echo '$(FONTDIR)' > .fontdir)
endif

cclock: curses_clock.c
	$(CC) $(CFLAGS) $(FONTDIR_CFLAGS) $(PKG_CFLAGS) -o $@ curses_clock.c $(LDFLAGS) $(LIBS)

install: cclock
	install -d $(DESTDIR)$(BINDIR)
	install -m 755 cclock $(DESTDIR)$(BINDIR)/cclock
ifneq ($(FONTDIR),)
	install -d $(DESTDIR)$(FONTDIR)
	install -m 644 $(FONTS) $(DESTDIR)$(FONTDIR)
endif

uninstall:
	rm -f $(DESTDIR)$(BINDIR)/cclock
ifneq ($(FONTDIR),)
	rm -f $(addprefix $(DESTDIR)$(FONTDIR)/,$(notdir $(FONTS)))
	-rmdir $(DESTDIR)$(FONTDIR) $(DESTDIR)$(PREFIX)/share/curses-clock
endif

clean:
	rm -f cclock .fontdir

.PHONY: install uninstall clean
