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
        for g in blank catch shooter duel climber maze bricks; do
            case $g in climber|maze) [ $cart = 4k ] && continue;; bricks) [ $cart = 4k ] && continue;; esac
            rm -rf g
            "$A26" make g --cart $cart $sc --game $g --difficulty hard --music tension > make.log 2>&1 || { cat make.log; fails "$g $cart $sc"; }
            test "$(wc -c < g/build/g.bin)" -eq $((${cart%k} * 1024)) || fails "size of $g $cart"
            (cd g && "$A26" check --frames 400 > ../check.log) || { cat check.log; fails "$g $cart $sc"; }
        done
    done
done
for g in catch shooter duel climber maze bricks; do
    for a in 1 2 3; do
        rm -rf p
        "$A26" make p --cart 8k --superchip --game $g --arena $a --colors lava --save-scores --pal > /dev/null
        (cd p && "$A26" check --frames 300 > ../check.log) || { cat check.log; fails "$g arena $a PAL"; }
        grep -q "312..312" check.log
    done
done
echo "classic: games in 4K, 8K, 16K and 32K: ok"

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
