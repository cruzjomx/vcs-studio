#!/bin/sh
# run.sh - builds every template and the AtariVox test cartridge, then checks
# them on the emulator (scanlines, ARM budget, EEPROM and speech).
#
# (c) 2026 JCV Games
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
if command -v python3 > /dev/null; then "$ROOT/packaging/make-reference.py" --check; fi
A26="$ROOT/bin/a26"
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
export A26_SDK="$ROOT/sdk" A26_TEMPLATES="$ROOT/templates"

cc -O2 -I"$ROOT/emu" "$ROOT/tests/emu_test.c" "$ROOT/emu/libemu.a" -lunicorn -lm -o "$TMP/emu_test"
cc -O2 -I"$ROOT/emu" "$ROOT/tests/quest_test.c" "$ROOT/emu/libemu.a" -lunicorn -lm -o "$TMP/quest_test"

# cartridges without an ARM
export A26 TMP ROOT
sh "$ROOT/tests/classic.sh"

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

# rules, without any C: the key opens the door and gives 300 points, 300
# points turn the background red, after 2 seconds the second scene (5 lives,
# violet) is won by time
cp -r "$ROOT/tests/rules" "$TMP/rules"
(cd "$TMP/rules" && "$A26" build --scene one > /dev/null)
R="$TMP/rules/build/rulestest.bin"
"$TMP/emu_test" "$R" --frames 60 --pixel 120 150 0x44 --pixel 104 105 0x44 --pixel 44 105 0x1E
"$TMP/emu_test" "$R" --frames 160 --pixel 120 150 0x64 --pixel 44 227 0x1E
"$TMP/emu_test" "$R" --frames 300 --pixel 68 93 0x1E

# two players together and against each other, the camera, the best scores
# (kept in the EEPROM and shown in the next run)
cp -r "$ROOT/tests/players" "$TMP/players"
R="$TMP/players/build/playerstest.bin"
build_scene() { (cd "$TMP/players" && "$A26" build $1 > /dev/null); }
build_scene
G="--input 40 44 S - --input 60 64 F -"
"$TMP/emu_test" "$R" --frames 130 $G --input 70 100 R - --pixel 72 105 0x1E --pixel 104 165 0x9E
"$TMP/emu_test" "$R" --frames 130 --input 60 64 F - --pixel 44 105 0x1E --pixel 104 165 0x00     # alone
"$TMP/emu_test" "$R" --eep "$TMP/scores.eep" --frames 520 $G --input 70 120 R R \
    --input 400 404 D - --input 410 414 F - --input 420 424 D - --input 430 434 F - --input 440 444 F -
test "$(od -A n -t x1 -j 12288 -N 9 "$TMP/scores.eep" | tr -d ' ')" = "a59246000042424100"
"$TMP/emu_test" "$R" --eep "$TMP/scores.eep" --frames 400 --pixel 61 96 0x1E --pixel 69 124 0x0E
build_scene "--scene duel"
"$TMP/emu_test" "$R" --frames 190 --input 10 12 R - --input 70 72 F - --pixel 46 105 0x1E --pixel 104 105 0x9E --pixel 71 47 0x0E
build_scene "--scene up"
"$TMP/emu_test" "$R" --frames 175 --input 10 60 L - --pixel 30 210 0x0E --pixel 30 163 0x80 --pixel 26 219 0x80   # crushed
"$TMP/emu_test" "$R" --frames 300 --input 10 60 L - --pixel 80 201 0x1E --pixel 30 145 0x0E                        # and back
build_scene "--scene follow"
"$TMP/emu_test" "$R" --frames 100 --input 10 34 U - --input 34 45 R - --input 45 90 U - --pixel 122 119 0x1E --pixel 122 109 0x0E

# 40 columns: a level that goes down by itself, 262 lines and the end reached
cp -r "$ROOT/tests/wide" "$TMP/wide"
(cd "$TMP/wide" && "$A26" check --frames 600 2> /dev/null | grep -q "262..262")
(cd "$TMP/wide" && "$A26" build --scene down > /dev/null 2>&1)
"$TMP/emu_test" "$TMP/wide/build/widetest.bin" --frames 160 --pixel 78 95 0x1E --pixel 30 79 0x0E --pixel 150 79 0x0E
"$TMP/emu_test" "$TMP/wide/build/widetest.bin" --frames 400 --pixel 80 95 0x1E
# the boss of tutorial 7: its code, taken from the page
(cd "$TMP" && "$A26" make siege --game hunt --levels 1 > /dev/null)
cp "$ROOT/tests/boss/boss.json" "$TMP/siege/assets/"
(cd "$TMP/siege" && "$A26" library add sprite skull > /dev/null && sed -i 's/"start": true,/"start": true, "next": "boss",/' assets/level1.json)
awk '/^```c/ {on=1; next} /^```/ {on=0} on' "$ROOT/docs/tutorials/07-boss.md" > "$TMP/siege/src/game.c"
(cd "$TMP/siege" && "$A26" check --scene boss --frames 900 | grep -q "262..262")

# the game maker: every kind of game, first and last level, up to the .bin
for g in maze invaders platform catch hunt survive river climb duel crossing pong bricks race run flight; do
    (cd "$TMP" && "$A26" make "mk_$g" --game "$g" --levels 5 --difficulty hard --out "mk_$g.bin" > /dev/null)
    test "$(wc -c < "$TMP/mk_$g.bin")" -eq 32768
    for l in level1 level5; do
        (cd "$TMP/mk_$g" && "$A26" check --scene $l --frames 300 > ../mk.log)
        grep -q "262..262" "$TMP/mk.log"
        if grep -q "too slow" "$TMP/mk.log"; then cat "$TMP/mk.log"; exit 1; fi
    done
done
for g in maze invaders platform catch hunt survive river climb crossing bricks race run flight; do
    (cd "$TMP" && "$A26" make "mk2_$g" --game "$g" --difficulty hard --two-players --save-scores > /dev/null)
    (cd "$TMP/mk2_$g" && "$A26" check --scene level3 --frames 400 > ../mk.log) || { cat "$TMP/mk.log"; exit 1; }
done
# games with a ball, and levels of several screens side by side, played
cc -O2 -I"$ROOT/emu" "$ROOT/tests/scene_test.c" "$ROOT/emu/libemu.a" -lunicorn -lm -o "$TMP/scene_test"
for o in "pong" "bricks" "pong --paddles --two-players" "bricks --paddles" "bricks --paddles --pal" "run --pal" "flight --pal" "race --pal"; do
    set -- $o; g=$1; shift
    rm -rf "$TMP/play"
    (cd "$TMP" && "$A26" make play --game "$g" "$@" > /dev/null && cd play && "$A26" check --frames 400 > ../mk.log) || { cat "$TMP/mk.log"; exit 1; }
    case "$o" in pong|bricks) "$TMP/scene_test" ball "$TMP/play" 6000;; esac
    case "$o" in pong) "$TMP/scene_test" turns "$TMP/play";; esac
done
for s in 1 2 3; do
    rm -rf "$TMP/play"
    (cd "$TMP" && "$A26" make play --game run --seed $s > /dev/null)
    for l in 1 2 3; do
        (cd "$TMP/play" && "$A26" build --scene level$l > /dev/null)
        "$TMP/scene_test" run "$TMP/play" $l
    done
done
says() { (cd "$TMP/play" && "$A26" build 2>&1 || true) | grep -q "$1" || { echo "no message: $1"; exit 1; }; }
sed -i 's/"land1_1", //; s/, "land1_3"//' "$TMP/play/assets/level1.json"; says '"screens" lists 2 to 8'
sed -i 's/"screens": \["land1_2"/"screens": ["land1_2", "nowhere"/' "$TMP/play/assets/level1.json"; says 'no playfield asset "nowhere"'
sed -i 's/"asymmetric"/"symmetric"/' "$TMP/play/project.toml"; says '40 columns'
# a shot below a formation: visible, and not copied like the sprites above
(cd "$TMP/mk_invaders" && "$A26" build --scene level1 > /dev/null)
"$TMP/emu_test" "$TMP/mk_invaders/build/mk_invaders.bin" --frames 95 --input 60 80 R - --input 85 88 F - \
    --pixel 88 153 0x0E --pixel 104 153 0x00 --pixel 120 153 0x00
(cd "$TMP" && "$A26" make mk2_pal --game river --pal --two-players --save-scores > /dev/null)
(cd "$TMP/mk2_pal" && "$A26" check --frames 200 | grep -q "312..312")
(cd "$TMP" && "$A26" make mk_pal --game platform --pal --hero cat --enemy bat --item star --colors dusk --music none > /dev/null)
(cd "$TMP/mk_pal" && "$A26" check --frames 200 | grep -q "312..312")
(cd "$TMP" && "$A26" new radpal --template rad --pal > /dev/null && cd radpal && "$A26" check --frames 200 | grep -q "312..312")
if "$A26" make "$TMP/mk_bad" --hero unicorn > /dev/null 2>&1; then exit 1; fi
(cd "$TMP/mk_maze" && "$A26" library add sprite dragonfly 2>&1 | grep -q "a26 library list" && "$A26" library add sprite key > /dev/null && test -f assets/key.json)
# the player: a project folder, a ROM alone, a PAL project, a bad file
SDL_VIDEODRIVER=dummy "$ROOT/bin/a26-player" "$TMP/mk_maze" --frames 30 --screenshot "$TMP/play.ppm" | grep -q "30 frames, 262 lines"
test -s "$TMP/play.ppm"
"$ROOT/bin/a26-player" "$TMP/mk_catch.bin" --frames 30 | grep -q "262 lines"
"$ROOT/bin/a26-player" "$TMP/mk_pal" --frames 30 | grep -q "312 lines"
(cd "$TMP/mk_pal" && PATH="$ROOT/bin:$PATH" "$A26" play --mute --frames 30 | grep -q "312 lines")
if "$ROOT/bin/a26-player" "$TMP/mk.log" --frames 1 > /dev/null 2>&1; then exit 1; fi
echo "game maker, rules and player: ok"

# the built-in assembler gives the ROM of dasm, byte by byte
if command -v dasm > /dev/null; then
    for t in rad breakout shooter; do
        cp "$TMP/$t/build/$t.bin" "$TMP/ref.bin"
        (cd "$TMP/$t" && rm -f "build/$t.bin" && A26_ASM=dasm "$A26" build > /dev/null)
        cmp "$TMP/ref.bin" "$TMP/$t/build/$t.bin"
    done
    echo "same ROMs as dasm: ok"
fi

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
