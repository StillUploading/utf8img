CC      ?= cc
CFLAGS  ?= -O2 -std=c11 -Wall -Wextra -Wno-unused-function
LDLIBS  ?= -lm -ldl
PREFIX  ?= $(HOME)/.local

utf8img: utf8img.c stb_image.h
	$(CC) $(CFLAGS) -o $@ utf8img.c $(LDLIBS)

install: utf8img
	install -Dm755 utf8img $(PREFIX)/bin/utf8img
	@echo "installé dans $(PREFIX)/bin/utf8img"

clean:
	rm -f utf8img

.PHONY: install clean
