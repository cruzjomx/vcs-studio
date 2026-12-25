#!/bin/sh
# run.sh - builds every template and the AtariVox test cartridge, then checks
# them on the emulator (scanlines, ARM budget, EEPROM and speech).
#
# (c) 2026 JCV Games
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
A26="$ROOT/bin/a26"
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
export A26_SDK="$ROOT/sdk" A26_TEMPLATES="$ROOT/templates"

cc -O2 -I"$ROOT/emu" "$ROOT/tests/emu_test.c" "$ROOT/emu/libemu.a" -lunicorn -lm -o "$TMP/emu_test"

for t in blank collect shooter platformer rad pong breakout racer; do
    (cd "$TMP" && "$A26" new "$t" --template "$t" > /dev/null)
    (cd "$TMP/$t" && "$A26" check --frames 600 | sed 's/^/  /')
    "$TMP/emu_test" "$TMP/$t/build/$t.bin"
done

(cd "$TMP" && "$A26" new palshooter --template shooter --pal > /dev/null)
(cd "$TMP/palshooter" && "$A26" build > /dev/null)
"$TMP/emu_test" "$TMP/palshooter/build/palshooter.bin" --pal

cp -r "$ROOT/tests/avox" "$TMP/avox"
(cd "$TMP/avox" && "$A26" build > /dev/null)
"$TMP/emu_test" "$TMP/avox/build/avoxtest.bin" --avox --frames 120
cp -r "$ROOT/tests/avox" "$TMP/avoxpal"
sed -i 's/"NTSC"/"PAL"/; s/kernel_lines = 192/kernel_lines = 228/' "$TMP/avoxpal/project.toml"
(cd "$TMP/avoxpal" && "$A26" build > /dev/null)
"$TMP/emu_test" "$TMP/avoxpal/build/avoxtest.bin" --avox --pal --frames 120
for t in voice display; do
    cp -r "$ROOT/tests/$t" "$TMP/$t"
    (cd "$TMP/$t" && "$A26" check --frames 120 > /dev/null)
done
"$TMP/emu_test" "$TMP/voice/build/voicetest.bin" --voice --frames 90
# 48-pixel text, a sprite, a missile moved between bands, the moved ball
"$TMP/emu_test" "$TMP/display/build/displaytest.bin" --frames 10 \
    --pixel 62 52 0x1E --pixel 60 122 0x4C --pixel 110 166 0x4C --pixel 110 143 0x9C
# kernel options: line colors + logo + two paddles; asymmetric playfield +
# keyboard controller (key 5 turns the background red, # sets column 39)
for t in colors asym; do
    cp -r "$ROOT/tests/kernel/$t" "$TMP/k_$t"
    (cd "$TMP/k_$t" && "$A26" check --frames 120 > /dev/null)
done
"$TMP/emu_test" "$TMP/k_colors/build/colorstest.bin" --frames 10 --paddle 0 100 --paddle 1 120 \
    --pixel 100 147 0x36 --pixel 100 140 0x88 --pixel 60 53 0x42 --pixel 64 55 0x46 --pixel 62 53 0x42
"$TMP/emu_test" "$TMP/k_colors/build/colorstest.bin" --frames 10 --paddle 1 200 --pixel 100 217 0x36
"$TMP/emu_test" "$TMP/k_asym/build/asymtest.bin" --frames 10 --keys 0 \
    --pixel 100 120 0x00 --pixel 157 162 0x00 --pixel 78 85 0x1E --pixel 70 85 0x00 --pixel 74 100 0x1E --pixel 70 100 0x00
"$TMP/emu_test" "$TMP/k_asym/build/asymtest.bin" --frames 10 --keys 0x810 \
    --pixel 100 120 0x44 --pixel 157 162 0x1E
# CDFJ drivers: a stand-in for Open CDFJ (the original driver with an OCDJ
# block; the emulator does not run driver code) selected with driver = "open"
mkdir -p "$TMP/drivers"
cp "$ROOT/sdk/driver/cdfj_driver.bin" "$TMP/drivers/opencdfj.bin"
printf 'OCDJ\002\001\001\000\364\005\000\100\014\002\000\000' | dd of="$TMP/drivers/opencdfj.bin" bs=1 seek=1856 conv=notrunc 2> /dev/null
cp -r "$ROOT/tests/driver" "$TMP/driver"
(cd "$TMP/driver" && "$A26" build > /dev/null)
"$TMP/emu_test" "$TMP/driver/build/drivertest.bin" --frames 10 --pixel 10 100 0x84     # original: version 0
"$A26" driver info "$TMP/driver/build/drivertest.bin" | grep -q "original CDFJ driver"
sed -i 's/^driver = .*/driver = "open"/' "$TMP/driver/project.toml"
(cd "$TMP/driver" && A26_DRIVERS="$TMP/drivers" "$A26" build > /dev/null)
"$A26" driver info "$TMP/driver/build/drivertest.bin" | grep -q "Open CDFJ 1.0.2, 524 bytes"
"$TMP/emu_test" "$TMP/driver/build/drivertest.bin" --frames 10 --pixel 10 100 0x44     # open: version + RAM
(cd "$TMP/driver" && A26_DRIVERS="$TMP/drivers" "$A26" driver swap build/drivertest.bin --to original -o "$TMP/sw.bin" > /dev/null)
"$A26" driver info "$TMP/sw.bin" | grep -q "original CDFJ driver"
(cd "$TMP/driver" && ! XDG_DATA_HOME="$TMP/none" A26_DRIVERS="$TMP/none" "$A26" build 2>&1 | grep -q "a26 driver install") && exit 1

# playfield templates, a scene that names a missing sprite, a26 build --scene
"$A26" playfield list | grep -q "maze"
"$A26" playfield preview maze "$TMP/maze.png" > /dev/null
(cd "$TMP/rad" && "$A26" playfield new court --from court > /dev/null && grep -q '"row_height": 4' assets/court.json)
cp -r "$TMP/rad" "$TMP/radbad"
sed -i 's/"sprite": "guard"/"sprite": "ghost"/' "$TMP/radbad/assets/level1.json"
(cd "$TMP/radbad" && "$A26" build 2>&1 | grep -q 'no sprite named "ghost" (sprites: gem, guard, hero)')
(cd "$TMP/rad" && "$A26" build --scene level2 > /dev/null && grep -q "a26_test_scene = 1" build/assets.c)
"$TMP/emu_test" "$TMP/rad/build/rad.bin" --frames 40 --pixel 60 45 0x0E   # HUD: playing at once
(cd "$TMP/rad" && "$A26" build > /dev/null && ! grep -q a26_test_scene build/assets.c)

# imports (PNG sprite and playfield, MIDI song), a pattern song, the debugger
(cd "$TMP" && "$A26" new imp > /dev/null)
cd "$TMP/imp"
"$A26" import sprite "$ROOT/tests/import/ball.png" > /dev/null
"$A26" import playfield "$ROOT/tests/import/level.png" --row-height 16 > /dev/null
"$A26" import song "$ROOT/tests/import/tune.mid" > /dev/null
"$A26" import logo "$ROOT/tests/import/title.png" > /dev/null
"$A26" import playfield "$ROOT/tests/import/wide.png" --wide --name wide > /dev/null
cp "$ROOT/tests/import/pat.json" assets/
grep -q '"C3", 30' assets/tune.json
grep -q '"XXXXXXXXXXXXXXXX"' assets/level.json
grep -q '"XXXXXX......XXXXXX......XXXXXX......XXXXXX......"' assets/title.json
grep -q '"colors": \["0x44", "0x44", "0x44", "0x84"' assets/title.json
grep -q '".XXX....................................",' assets/wide.json
grep -q '".......................................X",' assets/wide.json
"$A26" build > /dev/null
grep -q 'logo_title_gfx\[\] = {0x03,0xF0,0x3F' build/assets.c
grep -q 'const uint8_t pf_wide\[20\]' build/assets.c
grep -q 'song_pat_melody\[\] = {72,8,76,8,74,8,78,8,79,16,60,8,64,8,' build/assets.c
printf 'b a26_draw_bands\nc\nm 80 16\nq\n' | "$A26" debug | grep -q "breakpoint 0"
cd "$ROOT"
echo "imports, patterns and debugger: ok"
echo "all tests passed"
