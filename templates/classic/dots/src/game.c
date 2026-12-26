/*
 * game.c - dots: seven corridors, 42 dots and the ghosts. The treasure of the
 * middle calms the ghosts down for a while.
 *
 * Each corridor is one lane of the picture, and a lane has one drawing with up
 * to three copies. Six dots per corridor are two halves, one in even frames
 * and the other one in odd frames; the ghost of a corridor takes a turn too.
 *
 * (c) 2026 JCV Games
 */
#include "assets.h"
#include "options.h"

#define TITLE 0
#define PLAY  1
#define OVER  2

#define FLOOR (12 - SPR_HERO_HEIGHT)            /* y of the hero in the first corridor */

unsigned char mode, x, y, going, lane, wait;
/* the lanes take 21 bytes, so what is not used all the time is in the Superchip */
superchip unsigned char dots[7];                /* bits 0 to 2, even dots; 3 to 5, odd ones */
superchip unsigned char foe_x[3], foe_lane[3], foe_left[3];
superchip unsigned char part, step, left, calm, prize;

const unsigned char dot_bit[6]   = { 1, 8, 2, 16, 4, 32 };
const unsigned char row_of[8]    = { 0, 12, 24, 36, 48, 60, 72, 84 };
/* three bits: where the first dot is and which copies there are */
const unsigned char first[8]     = { 0, 0, 32, 0, 64, 0, 32, 0 };
const unsigned char copies[8]    = { 0, 0, 0, SIZE_TWO, 0, SIZE_TWO_WIDE, SIZE_TWO, SIZE_THREE };

void show_dots(unsigned char n, unsigned char odd)
{
    unsigned char v, at;
    X = n;
    v = dots[X];
    at = 36;
    if (odd) { v = v >> 3; at = 52; }
    v = v & 7;
    if (v == 0) { lane_id[X] = SPR_NOTHING; return; }
    lane_id[X] = SPR_DOT;
    Y = v;
    lane_size[X] = copies[Y];
    lane_x[X] = at + first[Y];
}

void to_places()
{
    x = 76;
    y = 72 + FLOOR;
    going = 0;
    wait = 60;
    foe_x[0] = 20;  foe_lane[0] = 0; foe_left[0] = 0;
    foe_x[1] = 130; foe_lane[1] = 2; foe_left[1] = 1;
    foe_x[2] = 80;  foe_lane[2] = 1; foe_left[2] = 0;
}

void new_level()
{
    for (X = 0; X != 7; X++) dots[X] = 63;
    left = 42;
    prize = 0;
    calm = 0;
    to_places();
}

void start()
{
    mode = PLAY;
    text_hide();
    score_reset();
    set_lives(LIVES);
    step = ENEMY_SPEED;
    new_level();
    sfx_play(SFX_START);
}

/* Nobody plays: the title, or the end and the score by turns. */
void idle()
{
    if (mode == TITLE) SHOW_TITLE();
    else if (frame_count & 64) text_show(TEXT_OVER);
    else text_hide();
    if (fire_pressed(0)) start();
}

void on_init()
{
    GAME_INIT();
    set_background(BACKGROUND);
    score_color = COLOR(0, 7);
    pf_load(PF_LEVEL);
    new_level();
    mode = TITLE;
}

void lose_life()
{
    sfx_play(SFX_HIT);
    lives--;
    to_places();
    if (lives == 0) {
        mode = OVER;
        GAME_OVER();
        sfx_play(SFX_DIE);
    }
}

/* A dot is 16 pixels from the next one; four pixels away is near enough. */
void eat()
{
    unsigned char k;
    k = x - 32;
    if (k >= 96 || (k & 15) >= 8) return;
    k = k >> 4;
    Y = k;
    k = dot_bit[Y];
    X = lane;
    if (dots[X] & k) {
        dots[X] = dots[X] ^ k;
        left--;
        score_add(0x10);
        sfx_play(SFX_STEP);
        if (left == 28 || left == 14) prize = 1;
        if (left == 0) {
            sfx_play(SFX_WIN);
            if (step < 22) step = step + 3;
            new_level();
        }
    }
}

/* Along a corridor, or from one to the next through a gap of the wall. Once
 * in the gap the hero goes on to the other side, so turning is easy. */
void move_hero()
{
    unsigned char at;
    lane = lane_at(y + SPR_HERO_HEIGHT - 1);
    X = lane;
    at = row_of[X] + FLOOR;
    if (y != at) {
        if (joy_up(0)) going = 1;
        if (joy_down(0)) going = 2;
        if (going == 1) y--; else y++;
        return;
    }
    eat();
    if (joy_left(0)) {
        player_flip(0, 1);
        if (!pf_hit(x - 1, y + 3)) x--;
        if (x < 9) x = 150;
    } else if (joy_right(0)) {
        player_flip(0, 0);
        if (!pf_hit(x + 8, y + 3)) x++;
        if (x > 150) x = 9;
    } else if (joy_up(0)) {
        at = row_of[X] + 1;
        if (!pf_hit(x + 1, at) && !pf_hit(x + 6, at)) { going = 1; y--; }
    } else if (joy_down(0)) {
        at = y + SPR_HERO_HEIGHT;
        if (!pf_hit(x + 1, at) && !pf_hit(x + 6, at)) { going = 2; y++; }
    }
}

/* A ghost leaves by one side and comes back by the other, one corridor nearer
 * to the hero. */
void change_lane(unsigned char i)
{
    unsigned char n;
    X = i;
    n = foe_lane[X];
    if (n < lane) n++;
    else if (n > lane) n--;
    foe_lane[X] = n;
}

void move_foes()
{
    unsigned char i, d;
    part = part + step;
    if (part >= 16) {
        part = part - 16;
        for (i = 0; i != ENEMIES; i++) {
            X = i;
            if (foe_left[X]) {
                foe_x[X]--;
                if (foe_x[X] == 0) { foe_x[X] = 152; change_lane(i); }
            } else {
                foe_x[X]++;
                if (foe_x[X] == 152) { foe_x[X] = 0; change_lane(i); }
            }
        }
    }
    for (i = 0; i != ENEMIES; i++) {
        X = i;
        d = foe_x[X] + 5 - x;
        if (d < 11) {
            Y = foe_lane[X];
            d = row_of[Y] + FLOOR + 6 - y;
            if (d < 13) { lose_life(); return; }
        }
    }
}

/* The dots of the next picture: its frame_count is one more than now. */
void on_overscan()
{
    unsigned char i, odd;
    odd = (frame_count & 1) ^ 1;
    for (i = 0; i != LANES; i++) show_dots(i, odd);
}

/* What takes the turn of the dots in its corridor. */
void show_foes()
{
    unsigned char i, odd;
    odd = frame_count & 1;
    if (prize) {
        if (odd) { lane_draw(3, SPR_ITEM, 76); lane_size_set(3, SIZE_ONE); }
        else show_dots(3, frame_count & 2);
    }
    for (i = 0; i != ENEMIES; i++) {
        X = i;
        Y = foe_lane[X];
        if (odd) {
            if (calm == 0 || frame_count & 8) {
                lane_id[Y] = SPR_ENEMY;
                lane_x[Y] = foe_x[X];
                lane_size[Y] = SIZE_ONE;
                if (foe_left[X]) lane_size[Y] = LANE_LEFT;
            }
        } else {
            odd = Y;                            /* a name for a moment */
            show_dots(odd, frame_count & 2);
            odd = 0;
        }
    }
}

void on_vblank()
{
    if (mode == PLAY) {
        if (wait) wait--;
        else {
            move_hero();
            if (calm) calm--;
            else move_foes();
            if (prize && lane == 3 && x > 68 && x < 84) {
                prize = 0;
                calm = 250;
                score_add_hundreds(0x01);
                sfx_play(SFX_COIN);
            }
        }
    } else idle();
    show_foes();
    player_draw(0, SPR_HERO + (((x + y) >> 2) & (SPR_HERO_FRAMES - 1)), x, y);
}
