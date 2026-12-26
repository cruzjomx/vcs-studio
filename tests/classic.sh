#!/bin/sh
# classic.sh - VCS Studio Classic: every game in every cartridge, the worst
# case of the kernel with different alignments, banks, Superchip, speech and
# the saved score. Called by run.sh, which sets A26, TMP and ROOT.
#
# (c) 2026 JCV Games
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
C="$TMP/classic"
mkdir -p "$C"
cd "$C"
fails() { echo "classic: $1"; exit 1; }

# every game, size, difficulty and arena, NTSC and PAL
for cart in 4k 8k 16k 32k; do
    for sc in "" --superchip; do
        [ "$cart$sc" = 4k--superchip ] && continue
        for g in blank catch shooter duel climber maze bricks race dots quest; do
            case $g in climber|maze|bricks|dots|quest) [ $cart = 4k ] && continue;; esac
            rm -rf g
            "$A26" make g --cart $cart $sc --game $g --difficulty hard --music tension > make.log 2>&1 || { cat make.log; fails "$g $cart $sc"; }
            test "$(wc -c < g/build/g.bin)" -eq $((${cart%k} * 1024)) || fails "size of $g $cart"
            (cd g && "$A26" check --frames 400 > ../check.log) || { cat check.log; fails "$g $cart $sc"; }
        done
    done
done
for g in catch shooter duel climber maze bricks race dots quest; do
    for a in 1 2 3; do
        rm -rf p
        "$A26" make p --cart 8k --superchip --game $g --arena $a --colors lava --save-scores --pal > /dev/null
        (cd p && "$A26" check --frames 300 > ../check.log) || { cat check.log; fails "$g arena $a PAL"; }
        grep -q "312..312" check.log
    done
done
# with paddles: the bat follows the knob, and its button starts the game
for g in "bricks 8k --superchip" "duel 4k"; do
    set -- $g
    rm -rf p
    "$A26" make p --game $1 --cart $2 $3 --paddles > /dev/null
    grep -q 'controllers = "paddles"' p/project.toml
    (cd p && "$A26" check --frames 300 > ../check.log) || { cat check.log; fails "$1 with paddles"; }
done
"$A26" make q --game maze --cart 8k --paddles 2>&1 | grep -q "duel and bricks"
"$A26" make q --game dots --cart 8k --hero knight 2>&1 | grep -q "up to 8"
# maps of quest, played to the treasure
for s in 1 2 3 4 5 6; do
    rm -rf p; "$A26" make p --game quest --cart 8k --arena $((s % 3 + 1)) --seed $s > /dev/null
    sed -i 's/^#define ENEMY_SPEED .*/#define ENEMY_SPEED 0/' p/src/options.h
    (cd p && "$A26" build > /dev/null)
    "$TMP/quest_test" p > quest.log || { cat quest.log; fails "quest: map $s"; }
done
echo "classic: games in 4K, 8K, 16K and 32K: ok"

rm -rf g; "$A26" make g --cart 8k --game bricks > /dev/null      # its level.json, below

# everything on the screen at once, anywhere: the data changes size, so the
# loops of the kernel fall in different places of the pages
for v in "4k false NTSC" "8k true NTSC" "8k false PAL" "32k true NTSC"; do
    set -- $v
    rm -rf s; mkdir -p s/src s/assets
    printf '[project]\nname = "stress"\n[video]\nstandard = "%s"\n[cartridge]\ntype = "%s"\nsuperchip = %s\n' "$3" "$1" "$2" > s/project.toml
    cp "$ROOT/tests/classic/stress.c" s/src/
    cp g/assets/level.json s/assets/
    (cd s && "$A26" library add sprite runner && "$A26" library add sprite ghost && "$A26" library add song tension --as theme &&
        "$A26" library add sfx hit) > /dev/null
    echo '{ "type": "phrase", "name": "go", "text": "ready, go" }' > s/assets/go.json
    echo '{ "type": "text", "name": "title", "text": "STRESS" }' > s/assets/title.json
    [ "$3" = PAL ] && P=--pal || P=
    for pad in 1 14 27 40 53 60 67 73 80; do
        awk -v n=$pad 'BEGIN { printf "{ \"type\": \"sfx\", \"name\": \"a\", \"frames\": [[1,1,1]"; for (i = 1; i < n; i++) printf ",[1,1,1]"; print "] }" }' > s/assets/a.json
        (cd s && "$A26" build > ../make.log 2>&1) || { cat make.log; fails "stress $v $pad"; }
        "$TMP/emu_test" s/build/stress.bin --frames 1200 --say 5 $P > test.log || { head -5 test.log; fails "stress $v, data moved $pad"; }
    done
done
echo "classic: worst case of the kernel: ok"

# the other two kernels, also with the data in different places: seven lanes,
# and the playfield of 32 columns, whose pixels are compared one by one
awk 'BEGIN { srand(5); for (r = 0; r < 22; r++) { s = ""; for (i = 0; i < 32; i++) s = s (r == 0 || rand() < .4 ? "X" : "."); print s } }' > rows.txt
awk 'BEGIN { print "{ \"type\": \"playfield\", \"name\": \"level\", \"width\": 32, \"margin\": \"empty\", \"color\": \"0x86\", \"rows\": [" }
     { printf "%s\"%s\"\n", (NR > 1 ? "," : ""), $0 } END { print "] }" }' rows.txt > wide.json
for v in "4k false NTSC lanes" "8k true PAL lanes" "4k false NTSC wide" "8k true NTSC wide" "32k false PAL wide"; do
    set -- $v
    rm -rf s/src/* s/build
    printf '[project]\nname = "stress"\n[video]\nstandard = "%s"\n[cartridge]\ntype = "%s"\nsuperchip = %s\n' "$3" "$1" "$2" > s/project.toml
    [ "$3" = PAL ] && P=--pal || P=
    if [ $4 = wide ]; then cp wide.json s/assets/level.json; P="$P --rows rows.txt"; else cp g/assets/level.json s/assets/; fi
    cp "$ROOT/tests/classic/$4.c" s/src/
    [ "$4$2" = widefalse ] && sed -i '/pf_copy/d' s/src/wide.c
    [ "$4$1" = lanes8k ] && sed -i '/^#ifdef/,/^#endif/d' s/src/lanes.c       # one with paddles, one without
    sed -i 's/^    lives = 3;/    lives = 3; sfx_play(SFX_A);/;s/^    pf_mode(/    sfx_play(SFX_A); pf_mode(/' s/src/$4.c
    for pad in 1 9 17 25 33 41 49 57 65 73 81; do
        awk -v n=$pad 'BEGIN { printf "{ \"type\": \"sfx\", \"name\": \"a\", \"frames\": [[1,1,1]"; for (i = 1; i < n; i++) printf ",[1,1,1]"; print "] }" }' > s/assets/a.json
        (cd s && "$A26" build > ../make.log 2>&1) || { cat make.log; fails "$v $pad"; }
        "$TMP/emu_test" s/build/stress.bin --frames 600 $P > test.log || { head -5 test.log; fails "$v, data moved $pad"; }
    done
done
echo "classic: lanes and wide playfield: ok"

# drawings in several banks: the first and the last playfield of many
for v in "16k false 40" "16k true 40" "32k false 100" "32k true 70"; do
    set -- $v
    rm -rf s/src/* s/build s/assets/p??.json s/assets/a.json s/assets/level.json
    printf '[project]\nname = "stress"\n[cartridge]\ntype = "%s"\nsuperchip = %s\n' "$1" "$2" > s/project.toml
    awk -v n=$3 'BEGIN { srand(7); for (k = 0; k < n; k++) {
        name = sprintf("p%02d", k); file = "s/assets/" name ".json"; rows = name ".txt"; sum = 0
        printf "{ \"type\": \"playfield\", \"name\": \"%s\", \"width\": 32, \"margin\": \"empty\", \"color\": \"0x86\", \"rows\": [\n", name > file
        for (r = 0; r < 22; r++) {
            s = ""; for (i = 0; i < 32; i++) { x = r == 0 || rand() < .3; sum += x; s = s (x ? "X" : ".") }
            print s > rows; printf "%s\"%s\"\n", (r ? "," : ""), s > file }
        print "] }" > file; close(file); close(rows); print name, sum % 256 } }' > sums.txt
    for k in 00 $(($3 / 2)) $(($3 - 1)); do
        { echo "#define SHOW PF_P$k"; echo "#define BLOCKS $(sed -n "s/^p$k //p" sums.txt)"; cat "$ROOT/tests/classic/art.c"; } > s/src/art.c
        [ $2 = false ] && sed -i '/^#ifdef/,/^#else/d; /^#endif/d' s/src/art.c
        (cd s && "$A26" build > ../make.log 2>&1) || { cat make.log; fails "drawings in banks, $v"; }
        "$TMP/emu_test" s/build/stress.bin --frames 440 --rows p$k.txt --pixel 4 150 0xC4 > test.log || { head -5 test.log; fails "drawings in banks, $v, $k"; }
    done
done
echo "classic: drawings in several banks: ok"

# banks and Superchip; the best score, in the EEPROM and back
for cart in 16k 32k; do
    rm -rf b
    "$A26" new b --cart $cart --superchip > /dev/null
    cp "$ROOT/tests/classic/banks.c" b/src/game.c
    (cd b && "$A26" build > /dev/null)
    "$TMP/emu_test" b/build/b.bin --frames 200 --pixel 150 200 0xC4
done
rm -rf b
"$A26" new b --cart 4k > /dev/null
cp "$ROOT/tests/classic/save.c" b/src/game.c
(cd b && "$A26" check --frames 200 > /dev/null)
"$TMP/emu_test" b/build/b.bin --frames 150 --eep score.eep --pixel 150 200 0x84
"$TMP/emu_test" b/build/b.bin --frames 150 --eep score.eep --pixel 150 200 0xC4

# the shot of the shooter takes one of the three, bricks break, joystick 2
rm -rf t; "$A26" make t --cart 4k --game shooter > /dev/null
"$TMP/emu_test" t/build/t.bin --frames 110 --input 40 45 F - --input 50 70 L - --input 72 76 F - --pixel 0 0 0x00
rm -rf t; "$A26" make t --cart 4k --game duel > /dev/null
"$TMP/emu_test" t/build/t.bin --frames 82 --input 20 24 S - --input 40 45 F - --input 50 80 - D --pixel 144 205 0x0E --pixel 144 150 0x00

# messages that a beginner can use
rm -rf e; "$A26" new e --cart 8k > /dev/null
says() { sed -i "$1" e/src/game.c; (cd e && "$A26" build 2>&1 || true) | grep -q "$2" || fails "message: $2"; cp game.c e/src/game.c; }
cp e/src/game.c .
says 's/x = 76;/xx = 76;/' "^src/game.c:14: error: .*xx"
says 's/x = 76;/x = 76/' "^src/game.c:15: error: .*missing"
says 's/x, y;/x, y, z[90];/;s/x = 76;/x = 76; z[3] = 1;/' "turn on the Superchip"
says 's/x = 76;/pf_copy(0);/' "superchip = true"
says 's/^void on_vblank/bank3 void f() { x = 1; }\nvoid on_vblank/;s/^    player_draw(0/    f(); player_draw(0/' "needs 16k"
(cd e && ! "$A26" profile 2>&1 | grep -q "a26 check") && fails "profile"
"$A26" new f --cart 4k --superchip 2>&1 | grep -q "8k or more"
"$A26" new f --cart 4k --template maze 2>&1 | grep -q "8k or more"
"$A26" new f --cart 12k 2>&1 | grep -q "4k, 8k, 16k or 32k"
(cd e && "$A26" kernel eject > /dev/null && "$A26" build > /dev/null && "$A26" playfield new cave --from cave | grep -q "PF_CAVE")
printf 'b on_vblank\nc\nq\n' | (cd e && "$A26" debug) | grep -q "breakpoint 0"
echo "classic: banks, Superchip, saved score and messages: ok"

# the tutorial: its complete game, taken from the page, in 4K; then with the
# table in bank 1 and the sky of the Superchip
T="$ROOT/docs/tutorials/08-classic.md"
rm -rf stars; "$A26" new stars --cart 4k > /dev/null
(cd stars && for a in "sprite ship --as hero" "sprite star --as item" "sprite rock" "sfx coin" "sfx hit" "song happy --as theme"; do "$A26" library add $a --force; done) > /dev/null
echo '{ "type": "text", "name": "title", "text": "STARS" }' > stars/assets/title.json
echo '{ "type": "text", "name": "over", "text": "OVER" }' > stars/assets/over.json
block() { awk -v want="$1" '/^```c/ { n++; if (n == want) { on = 1; next } } /^```/ { on = 0 } on' "$T"; }
for n in 1 7; do
    block $n > stars/src/game.c
    (cd stars && "$A26" check > ../check.log 2>&1) || { cat check.log; fails "tutorial, block $n"; }
done
sed -i 's/"4k"/"8k"/; s/superchip = false/superchip = true/' stars/project.toml
block 7 > game.c
{   sed -n '1,/^unsigned char mode/p' game.c
    block 8; block 9; echo "unsigned char n;"
    sed '1,/^unsigned char mode/d' game.c |
        sed "s/^    x = 76;\$/    INIT/;s/^    player_draw(0, SPR_HERO, x, 78);/    SKY/;s/^            score_add(0x10);/            score_add(0x10); new_sky();/"
} > all.c
block 11 | sed 's/^/ /' > init.txt; block 10 | sed 1,2d > sky.txt
awk '/^    INIT$/ { k++; if (k == 2) { while ((getline l < "init.txt") > 0) print l; print "    music_play(SONG_THEME);" } print "    x = 76;"; next }
     /^    SKY$/ { while ((getline l < "sky.txt") > 0) print l; print "    player_draw(0, SPR_HERO, x, 78);"; next } { print }' all.c > stars/src/game.c
(cd stars && "$A26" check > ../check.log 2>&1) || { cat check.log; fails "tutorial in 8K"; }
grep -q "Superchip      40 of 128" check.log || { cat check.log; fails "tutorial, Superchip"; }
"$TMP/emu_test" stars/build/stars.bin --frames 400 --input 20 24 F -
echo "classic: tutorial: ok"
