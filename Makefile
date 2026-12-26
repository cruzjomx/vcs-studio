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
CFLAGS   += -std=c11 -Wall -Wextra -ffile-prefix-map=$(CURDIR)=.
SHARE    := $(DESTDIR)$(PREFIX)/share/vcs-studio
CC2600_DIR ?= third_party/cc2600

EMU_SRC  := emu/a26emu.c emu/avox.c emu/hw.c emu/gen_interp.c emu/lib.c emu/dis6502.c
EMU_OBJ  := $(EMU_SRC:.c=.o)
A26_SRC  := a26/driver.c a26/pftemplates.c a26/library.c a26/maker.c a26/main.c a26/util.c a26/assets.c a26/speech.c a26/debug.c a26/import.c a26/classic.c a26/classic_maker.c
STUDIO_SRC := $(wildcard studio/*.c) a26/driver.c a26/pftemplates.c a26/library.c a26/maker.c a26/util.c a26/assets.c a26/speech.c a26/import.c a26/classic.c a26/classic_maker.c
SDL_CFLAGS := $(shell sdl2-config --cflags 2>/dev/null)
SDL_LIBS   := $(shell sdl2-config --libs 2>/dev/null) -lSDL2_ttf

all: bin/a26 bin/a26-player bin/vcs-studio bin/cc2600

emu/libemu.a: $(EMU_OBJ)
	ar rcs $@ $^

emu/%.o: emu/%.c emu/*.h
	$(CC) $(CFLAGS) -Wno-unused-parameter -c $< -o $@

bin/a26: $(A26_SRC) a26/*.h emu/libemu.a
	@mkdir -p bin
	$(CC) $(CFLAGS) -Iemu $(A26_SRC) emu/libemu.a -lunicorn -lm -o $@

bin/a26-player: player/main.c a26/util.c a26/util.h emu/a26emu.h emu/libemu.a
	@mkdir -p bin
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Iemu -Ia26 player/main.c a26/util.c emu/libemu.a \
	    $(SDL_LIBS) -lunicorn -lm -o $@

bin/vcs-studio: $(STUDIO_SRC) studio/*.h a26/*.h emu/libemu.a
	@mkdir -p bin
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -Iemu -Ia26 -Istudio $(STUDIO_SRC) emu/libemu.a \
	    $(SDL_LIBS) -lunicorn -lm -o $@

# The 6507 compiler and assembler, from the submodule. Needs cargo; without
# it the build goes on and a cc2600 from the PATH is used.
bin/cc2600: $(wildcard $(CC2600_DIR)/src/*.rs) $(wildcard $(CC2600_DIR)/Cargo.*)
	@mkdir -p bin
	@if [ -f $(CC2600_DIR)/Cargo.toml ] && command -v cargo > /dev/null; then \
	    RUSTFLAGS="-C target-feature=+crt-static -C strip=symbols --remap-path-prefix=$(CURDIR)=. --remap-path-prefix=$${CARGO_HOME:-$$HOME/.cargo}=cargo" cargo build --release --quiet --target-dir bin/cargo \
	        --target $$(rustc -vV | sed -n 's/^host: //p') --manifest-path $(CC2600_DIR)/Cargo.toml && \
	    install -m 755 bin/cargo/$$(rustc -vV | sed -n 's/^host: //p')/release/cc2600 $@; \
	else echo "cc2600: no cargo or no submodule, using the one in the PATH"; fi

install: all
	install -d $(DESTDIR)$(PREFIX)/bin $(SHARE)
	install -m 755 bin/a26 bin/a26-player bin/vcs-studio $(DESTDIR)$(PREFIX)/bin/
	if [ -x bin/cc2600 ]; then install -m 755 bin/cc2600 $(DESTDIR)$(PREFIX)/bin/; fi
	cp -r sdk templates docs $(SHARE)/
	if command -v pandoc > /dev/null; then packaging/make-docs.sh $(SHARE)/docs/html; else echo "no pandoc: the guide is installed as text (.md)"; fi
	rm -rf $(SHARE)/sdk/driver/private $(SHARE)/docs/api
	if [ -d $(CC2600_DIR)/headers ]; then install -d $(SHARE)/cc2600 && cp -r $(CC2600_DIR)/headers $(SHARE)/cc2600/; fi
	install -Dm 644 packaging/vcs-studio.desktop $(DESTDIR)$(PREFIX)/share/applications/vcs-studio.desktop
	install -Dm 644 packaging/a26-player.desktop $(DESTDIR)$(PREFIX)/share/applications/a26-player.desktop

uninstall:
	rm -rf $(DESTDIR)$(PREFIX)/bin/a26 $(DESTDIR)$(PREFIX)/bin/a26-player $(DESTDIR)$(PREFIX)/share/applications/a26-player.desktop $(DESTDIR)$(PREFIX)/bin/vcs-studio $(DESTDIR)$(PREFIX)/bin/cc2600 $(SHARE) \
	       $(DESTDIR)$(PREFIX)/share/applications/vcs-studio.desktop

test: bin/a26 bin/a26-player
	tests/run.sh

docs:
	doxygen docs/Doxyfile

reference:
	packaging/make-reference.py

html:
	packaging/make-docs.sh dist/html

appimage: all
	packaging/make-appimage.sh

deb: all
	packaging/make-deb.sh

clean:
	rm -rf bin emu/*.o emu/libemu.a dist

.PHONY: all install uninstall test docs reference html deb appimage clean
