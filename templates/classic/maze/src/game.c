/*
 * game.c - maze: four rooms, a treasure in each one and a ghost that goes
 * through the walls. Leaving by one side enters the next room.
 *
 * Rooms are 0 1 over 2 3. The world closes on itself, so every door works.
 * Walls cost nothing: the console says that the hero touched the playfield
 * and the game puts him back where he was.
 *
 * (c) 2026 JCV Games
 */
#include "assets.h"
#include "options.h"

#define TITLE 0
#define PLAY  1
#define OVER  2

unsigned char mode, room, x, y, safe_x, safe_y, wait;
unsigned char foe_x, foe_y, part, step, taken;         /* taken: a bit per room */

const unsigned char bit[4]    = { 1, 2, 4, 8 };
const unsigned char item_y[4] = { ITEM_Y_1, ITEM_Y_2, ITEM_Y_3, ITEM_Y_4 };
const unsigned char paint[4]  = { ROOM_COLOR_1, ROOM_COLOR_2, ROOM_COLOR_3, ROOM_COLOR_4 };

void enter(unsigned char r)
{
    room = r;
    X = room;
    set_background(paint[X]);
    pf_load(PF_ROOM1 + r);
    safe_x = x;
    safe_y = y;
    foe_x = 76;                                       /* it comes from the middle */
    foe_y = 40;
    wait = 45;
}

void new_level()
{
    taken = 0;
    x = 20;
    y = 40;
    enter(0);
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
    x = 20;
    y = 40;
    enter(0);
    player_draw(0, SPR_HERO, x, y);
    mode = TITLE;
}

void lose_life()
{
    sfx_play(SFX_HIT);
    lives--;
    x = 20;
    y = 40;
    enter(room);
    if (lives == 0) {
        mode = OVER;
        GAME_OVER();
        player_hide(1);
        sfx_play(SFX_DIE);
    }
}

void take_item()
{
    X = room;
    taken = taken | bit[X];
    score_add(0x50);
    sfx_play(SFX_COIN);
    if (taken == 15) {
        sfx_play(SFX_WIN);
        if (step < 24) step = step + 3;
        new_level();
    }
}

void move_hero()
{
    if (hit_player0_pf()) { x = safe_x; y = safe_y; return; }
    safe_x = x;
    safe_y = y;
    if (joy_left(0)) { x--; player_flip(0, 1); }
    else if (joy_right(0)) { x++; player_flip(0, 0); }
    else if (joy_up(0)) y--;
    else if (joy_down(0)) y++;
    if (x > 200) { x = 151; enter(room ^ 1); }
    else if (x > 152) { x = 1; enter(room ^ 1); }
    if (y > 200) { y = 87 - SPR_HERO_HEIGHT; enter(room ^ 2); }
    else if (y > 88 - SPR_HERO_HEIGHT) { y = 1; enter(room ^ 2); }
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
    /* the treasure in even frames, the ghost in odd ones */
    if (hit_players()) {
        if (frame_count & 1) take_item();
        else if (wait == 0) lose_life();
        if (mode != PLAY) return;
    }
    move_hero();
    player_draw(0, SPR_HERO + (((x + y) >> 2) & (SPR_HERO_FRAMES - 1)), x, y);
    if (frame_count & 1) {
        move_foe();
        player_draw(1, SPR_ENEMY, foe_x, foe_y);
    } else {
        X = room;
        if (taken & bit[X]) player_hide(1);
        else player_draw(1, SPR_ITEM, 76, item_y[X]);
    }
}
