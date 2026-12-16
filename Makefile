CC ?= cc
CFLAGS ?= -O2
CFLAGS += -std=gnu99 -Wall

PKGS = glib-2.0 gio-2.0 json-glib-1.0
PKG_CFLAGS := $(shell pkg-config --cflags $(PKGS))
PKG_LIBS := $(shell pkg-config --libs $(PKGS))
LIBS = $(PKG_LIBS) -lncurses -lm

cclock: curses_clock.c
	$(CC) $(CFLAGS) $(PKG_CFLAGS) -o $@ curses_clock.c $(LDFLAGS) $(LIBS)

clean:
	rm -f cclock

.PHONY: clean
