# VCS Studio - top level build.
#   make            a26 tool, emulator library and VCS Studio editor
#   make install    PREFIX=/usr/local (default)
#   make test       builds every template and checks it on the emulator
#   make deb        Debian package in dist/
#
# (c) 2026 JCV Games
# SPDX-License-Identifier: GPL-3.0-or-later

PREFIX   ?= /usr/local
CC       ?= cc
CFLAGS   ?= -O2 -g
CFLAGS   += -std=c11 -Wall -Wextra
SHARE    := $(DESTDIR)$(PREFIX)/share/vcs-studio
CC2600_DIR ?= third_party/cc2600

EMU_SRC  := emu/a26emu.c emu/avox.c emu/hw.c emu/gen_interp.c emu/lib.c emu/dis6502.c
EMU_OBJ  := $(EMU_SRC:.c=.o)
A26_SRC  := a26/driver.c a26/pftemplates.c a26/main.c a26/util.c a26/assets.c a26/speech.c a26/debug.c a26/import.c
STUDIO_SRC := $(wildcard studio/*.c) a26/driver.c a26/pftemplates.c a26/util.c a26/assets.c a26/speech.c a26/import.c
SDL_CFLAGS := $(shell sdl2-config --cflags 2>/dev/null)
SDL_LIBS   := $(shell sdl2-config --libs 2>/dev/null) -lSDL2_ttf

all: bin/a26 bin/vcs-studio

emu/libemu.a: $(EMU_OBJ)
	ar rcs $@ $^

emu/%.o: emu/%.c emu/*.h
	$(CC) $(CFLAGS) -Wno-unused-parameter -c $< -o $@

bin/a26: $(A26_SRC) a26/*.h emu/libemu.a
	@mkdir -p bin
	$(CC) $(CFLAGS) -Iemu $(A26_SRC) emu/libemu.a -lunicorn -lm -o $@

bin/vcs-studio: $(STUDIO_SRC) studio/*.h a26/*.h emu/libemu.a
	@mkdir -p bin
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Iemu -Ia26 -Istudio $(STUDIO_SRC) emu/libemu.a \
	    $(SDL_LIBS) -lunicorn -lm -o $@

install: all
	install -d $(DESTDIR)$(PREFIX)/bin $(SHARE)
	install -m 755 bin/a26 bin/vcs-studio $(DESTDIR)$(PREFIX)/bin/
	cp -r sdk templates docs $(SHARE)/
	if [ -d $(CC2600_DIR)/headers ]; then install -d $(SHARE)/cc2600 && cp -r $(CC2600_DIR)/headers $(SHARE)/cc2600/; fi
	install -Dm 644 packaging/vcs-studio.desktop $(DESTDIR)$(PREFIX)/share/applications/vcs-studio.desktop

uninstall:
	rm -rf $(DESTDIR)$(PREFIX)/bin/a26 $(DESTDIR)$(PREFIX)/bin/vcs-studio $(SHARE) \
	       $(DESTDIR)$(PREFIX)/share/applications/vcs-studio.desktop

test: bin/a26
	tests/run.sh

docs:
	doxygen docs/Doxyfile

appimage: all
	packaging/make-appimage.sh

deb: all
	packaging/make-deb.sh

clean:
	rm -rf bin emu/*.o emu/libemu.a dist

.PHONY: all install uninstall test docs deb appimage clean
