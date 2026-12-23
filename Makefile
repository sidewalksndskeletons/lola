.POSIX:

VERSION = 0.9.1
PREFIX = /usr/local

X11INC = /usr/X11R6/include
X11LIB = /usr/X11R6/lib
# on OpenBSD this is $(X11INC)/freetype2
FREETYPEINC = /usr/include/freetype2

CC = cc
# small: no tables for C++ exceptions, no symbols. To debug, use
# "make CFLAGS=-g LDFLAGS="
CFLAGS = -Wall -Os -fno-asynchronous-unwind-tables
LDFLAGS = -s
LDLIBS = -lX11 -lXft -lXrandr
# lola needs these, so "make CFLAGS=-O2" still builds
LOLAFLAGS = -std=c99 -I$(X11INC) -I$(FREETYPEINC) \
	-D_POSIX_C_SOURCE=200809L -DVERSION=\"$(VERSION)\"

SRC = lola.c client.c menu.c conf.c ewmh.c
OBJ = $(SRC:.c=.o)

all: lola

lola: $(OBJ)
	$(CC) $(LDFLAGS) -L$(X11LIB) -o lola $(OBJ) $(LDLIBS)

.c.o:
	$(CC) $(LOLAFLAGS) $(CFLAGS) -c $<

$(OBJ): lola.h

clean:
	rm -f lola $(OBJ)

install: lola
	mkdir -p $(DESTDIR)$(PREFIX)/bin
	cp -f lola $(DESTDIR)$(PREFIX)/bin/lola
	chmod 755 $(DESTDIR)$(PREFIX)/bin/lola

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/lola

dist: clean
	mkdir -p lola-$(VERSION)
	cp LICENSE.md Makefile README.md screenshot.png example_lolarc lola.h \
	    $(SRC) lola-$(VERSION)
	tar -cf - lola-$(VERSION) | gzip > lola-$(VERSION).tar.gz
	rm -rf lola-$(VERSION)

.PHONY: all clean install uninstall dist
