/*
 * game.c - quest: nine rooms, two closed gates, a key for each one and the
 * treasure behind them. Something goes after the hero in the quiet rooms.
 *
 * Rooms are 0 1 2 over 3 4 5 over 6 7 8, and their playfields have 32 columns,
 * so the two halves of a room are different. a26 make draws the map: what is
 * in each room is in options.h.
 *
 * (c) 2026 JCV Games
 */
#include "assets.h"
#include "options.h"

#define TITLE 0
#define PLAY  1
#define OVER  2

unsigned char mode, room, x, y, safe_x, safe_y, wait;
unsigned char foe_x, foe_y, part, step;
unsigned char keys, taken, opened;              /* taken: a bit per thing; opened: a bit per gate */
unsigned char thing, gate;                      /* of this room, as a bit; 0: there is none */

const unsigned char things[9]  = THINGS;        /* 1 and 2: the keys, 4: the treasure */
const unsigned char thing_x[9] = THING_X;
const unsigned char thing_y[9] = THING_Y;
const unsigned char gates[9]   = GATES;         /* 1 and 2: which one it is */
const unsigned char gate_x[9]  = GATE_X;
const unsigned char paint[9]   = ROOM_COLORS;

void enter(unsigned char r)
{
    room = r;
    X = room;
    set_background(paint[X]);
    pf_load(PF_ROOM1 + r);
    X = room;
    thing = things[X];
    if (taken & thing) thing = 0;
    gate = gates[X];
    if (opened & gate) gate = 0;
    if (gate) ball_draw(gate_x[X], 36, 16); else ball_hide();
    safe_x = x;
    safe_y = y;
    if (x < 76) foe_x = 120; else foe_x = 32;   /* it comes from the other corner */
    if (y < 44) foe_y = 66; else foe_y = 12;
    wait = 60;
}

void new_level()
{
    keys = 0;
    taken = 0;
    opened = 0;
    x = 76;
    y = 40;
    enter(FIRST_ROOM);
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
    score_color = COLOR(0, 7);
    pf_mode(PF_NORMAL, BALL_8);
    player_color(0, HERO_COLOR);
    player_size(0, SIZE_ONE + MISSILE_4);
    x = 76;
    y = 40;
    enter(FIRST_ROOM);
    player_draw(0, SPR_HERO, x, y);
    mode = TITLE;
}

void lose_life()
{
    sfx_play(SFX_HIT);
    lives--;
    x = 76;
    y = 40;
    enter(room);
    if (lives == 0) {
        mode = OVER;
        GAME_OVER();
        player_hide(1);
        sfx_play(SFX_DIE);
    }
}

void take_thing()
{
    taken = taken | thing;
    if (thing == 4) {                           /* the treasure: again, with more hurry */
        score_add_hundreds(0x05);
        sfx_play(SFX_WIN);
        if (step < 20) step = step + 3;
        new_level();
        return;
    }
    thing = 0;
    keys++;
    score_add(0x50);
    sfx_play(SFX_COIN);
}

/* The console says what the hero touched in the last picture: a wall, and he
 * goes back to where he was, or a gate, which a key opens. */
void move_hero()
{
    if (hit_player0_ball() && gate) {
        if (keys) {
            keys--;
            opened = opened | gate;
            gate = 0;
            ball_hide();
            score_add(0x50);
            sfx_play(SFX_ALARM);
        } else { x = safe_x; y = safe_y; return; }
    }
    if (hit_player0_pf()) { x = safe_x; y = safe_y; return; }
    safe_x = x;
    safe_y = y;
    if (joy_left(0)) { x--; player_flip(0, 1); }
    else if (joy_right(0)) { x++; player_flip(0, 0); }
    else if (joy_up(0)) y--;
    else if (joy_down(0)) y++;
    if (x < 9) { x = 150; enter(room - 1); }
    else if (x > 151) { x = 10; enter(room + 1); }
    if (y == 0) { y = 87 - SPR_HERO_HEIGHT; enter(room - 3); }
    else if (y > 87 - SPR_HERO_HEIGHT) { y = 1; enter(room + 3); }
}

void move_foe()
{
    if (wait) { wait--; return; }
    part = part + step;
    if (part < 16) return;
    part = part - 16;
    if (foe_x < x) foe_x++;
    if (foe_x > x) foe_x--;
    if (foe_y < y) foe_y++;
    if (foe_y > y) foe_y--;
}

void on_vblank()
{
    if (mode != PLAY) { idle(); return; }
    if (hit_players()) {
        if (thing) take_thing();
        else if (wait == 0 && room != FIRST_ROOM) lose_life();
        if (mode != PLAY) return;
    }
    move_hero();
    player_draw(0, SPR_HERO + (((x + y) >> 2) & (SPR_HERO_FRAMES - 1)), x, y);
    if (keys) missile_draw(0, x + 9, y + 4, 2); else missile_hide(0);

    X = room;
    if (thing) {
        if (thing == 4) { player_draw(1, SPR_ITEM, thing_x[X], thing_y[X]); player_color(1, 0x1E); }
        else { player_draw(1, SPR_KEY, thing_x[X], thing_y[X]); player_color(1, 0x1C); }
    } else if (room != FIRST_ROOM) {
        move_foe();
        player_draw(1, SPR_ENEMY + ((frame_count >> 4) & (SPR_ENEMY_FRAMES - 1)), foe_x, foe_y);
        player_color(1, ENEMY_COLOR);
    } else player_hide(1);
}
