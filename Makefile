.POSIX:

VERSION = 0.8
PREFIX = /usr/local

X11INC = /usr/X11R6/include
X11LIB = /usr/X11R6/lib
# on OpenBSD this is $(X11INC)/freetype2
FREETYPEINC = /usr/include/freetype2

CC = cc
CFLAGS = -Wall -Os
LDFLAGS =
LDLIBS = -lX11 -lXft -lXrandr
# lola needs these, so "make CFLAGS=-O2" still builds
LOLAFLAGS = -std=c99 -I$(X11INC) -I$(FREETYPEINC) \
	-D_POSIX_C_SOURCE=200809L -DVERSION=\"$(VERSION)\"

SRC = lola.c client.c menu.c conf.c ewmh.c
OBJ = lola.o client.o menu.o conf.o ewmh.o

all: lola

lola: $(OBJ)
	$(CC) $(LDFLAGS) -L$(X11LIB) -o lola $(OBJ) $(LDLIBS)

lola.o: lola.c lola.h
	$(CC) $(LOLAFLAGS) $(CFLAGS) -c lola.c
client.o: client.c lola.h
	$(CC) $(LOLAFLAGS) $(CFLAGS) -c client.c
menu.o: menu.c lola.h
	$(CC) $(LOLAFLAGS) $(CFLAGS) -c menu.c
conf.o: conf.c lola.h
	$(CC) $(LOLAFLAGS) $(CFLAGS) -c conf.c
ewmh.o: ewmh.c lola.h
	$(CC) $(LOLAFLAGS) $(CFLAGS) -c ewmh.c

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
