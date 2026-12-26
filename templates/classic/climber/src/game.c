/*
 * game.c - climber: jump from ledge to ledge, take the treasure and keep
 * away from the enemy.
 *
 * The console has two players and the game needs three things. The treasure
 * and the enemy take turns: player 1 is the treasure in even frames and the
 * enemy in odd ones. They flicker a little, like in many games of the time.
 *
 * (c) 2026 JCV Games
 */
#include "assets.h"
#include "options.h"

#define TITLE 0
#define PLAY  1
#define OVER  2

#define HEIGHT SPR_HERO_HEIGHT

unsigned char mode, x, y, up, wait;                   /* up: units left of the jump */
unsigned char item_x, item_y, foe_x, foe_y, foe_left, part, taken, step;

/* The treasure falls from a random spot, just below one of the ledges, to the
 * next one. */
const unsigned char spot_x[8] = { 40, 112, 72, 24, 128, 72, 40, 112 };
const unsigned char spot_y[4] = { 0, 28 - SPR_ITEM_HEIGHT, 48 - SPR_ITEM_HEIGHT, 68 - SPR_ITEM_HEIGHT };

void new_item()
{
    X = rand8() & 7;
    item_x = spot_x[X];
    X = rand8() & 3;
    item_y = spot_y[X];
}

void place_all()
{
    x = 76;
    y = 88 - 4 - HEIGHT;
    up = 0;
    foe_x = 8;
    foe_y = 12;
    foe_left = 0;
}

void start()
{
    mode = PLAY;
    text_hide();
    score_reset();
    set_lives(LIVES);
    taken = 0;
    step = ENEMY_SPEED;
    place_all();
    new_item();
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
    place_all();
    player_draw(0, SPR_HERO, x, y);
    mode = TITLE;
}

void lose_life()
{
    sfx_play(SFX_HIT);
    lives--;
    place_all();
    wait = 60;
    if (lives == 0) {
        mode = OVER;
        GAME_OVER();
        player_hide(1);
        sfx_play(SFX_DIE);
    }
}

/* Is there floor under someone at px, py? */
unsigned char floor_at(unsigned char px, unsigned char py)
{
    if (py > 87) return 1;
    if (pf_hit(px + 2, py)) return 1;
    return pf_hit(px + 5, py);
}

void move_hero()
{
    if (joy_left(0) && x > 2) { x--; player_flip(0, 1); }
    if (joy_right(0) && x < 150) { x++; player_flip(0, 0); }
    if (up) {
        up--;
        if (y > 1) y--;
        if (up > 12 && y > 1) y--;                    /* fast first, slow at the top */
    } else if (floor_at(x, y + HEIGHT)) {
        if (floor_at(x, y + HEIGHT - 1)) y--;         /* out of the ledge, to its top */
        if (fire_pressed(0)) { up = JUMP; sfx_play(SFX_JUMP); }
    } else y++;
}

void move_foe()
{
    part = part + step;
    if (part < 16) return;
    part = part - 16;
    if (foe_left) { foe_x--; if (foe_x < 4) foe_left = 0; }
    else { foe_x++; if (foe_x > 148) foe_left = 1; }
    if (foe_y < y) foe_y++;
    if (foe_y > y) foe_y--;
}

void on_vblank()
{
    if (mode != PLAY) { idle(); return; }
    if (wait) wait--;
    /* what touched the hero depends on who was on the screen */
    if (hit_players()) {
        if (frame_count & 1) {
            score_add(0x25);
            sfx_play(SFX_COIN);
            new_item();
            taken++;
            if ((taken & 3) == 0 && step < 24) step = step + 2;
        } else if (wait == 0) lose_life();
    }
    if (mode != PLAY) return;
    move_hero();
    player_draw(0, SPR_HERO + ((x >> 2) & (SPR_HERO_FRAMES - 1)), x, y);
    if (frame_count & 1) {
        move_foe();
        player_draw(1, SPR_ENEMY, foe_x, foe_y);
    } else {
        if (!floor_at(item_x, item_y + SPR_ITEM_HEIGHT)) item_y++;
        player_draw(1, SPR_ITEM, item_x, item_y);
    }
}
