/*
 * game.c - shooter: three invaders at a time, one shot each side.
 *
 * The three invaders are one single player object: the console draws up to
 * three copies of it. `alive` has a bit for each one, and two small tables say
 * which copies, and from which position, draw every combination.
 *
 * (c) 2026 JCV Games
 */
#include "assets.h"
#include "options.h"

#define TITLE 0
#define PLAY  1
#define OVER  2

#define HERO_Y (87 - SPR_HERO_HEIGHT)

unsigned char mode, alive, wave_x, wave_y, step, part, left, wave;

/* alive:                     none  1         2         1+2       3         1+3            2+3       all */
const unsigned char size[8]   = { 0, SIZE_ONE, SIZE_ONE, SIZE_TWO, SIZE_ONE, SIZE_TWO_WIDE, SIZE_TWO, SIZE_THREE };
const unsigned char offset[8] = { 0, 0,        32,       0,        64,       0,             32,       0 };

void new_wave()
{
    alive = 7;
    wave_x = 8;
    wave_y = 4;
    left = 0;
    if (step < 40) step = step + 3;
    wave++;
}

void start()
{
    mode = PLAY;
    text_hide();
    score_reset();
    set_lives(LIVES);
    step = ENEMY_SPEED;
    wave = 0;
    new_wave();
    missile_hide(0);
    missile_hide(1);
    player_draw(0, SPR_HERO, 76, HERO_Y);
    sfx_play(SFX_START);
}

void game_over()
{
    mode = OVER;
    GAME_OVER();
    missile_hide(0);
    missile_hide(1);
    sfx_play(SFX_DIE);
}

void lose_life()
{
    sfx_play(SFX_HIT);
    missile_hide(1);
    lives--;
    if (lives == 0) game_over();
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
    score_color = COLOR(1, 6);
    pf_load(PF_LEVEL);
    missile_color(0, COLOR(1, 7));
    missile_color(1, COLOR(4, 5));
    player_draw(0, SPR_HERO, 76, HERO_Y);
    player_draw(1, SPR_ENEMY, 44, 30);
    player_size(1, SIZE_THREE);
    mode = TITLE;
}

void move_wave()
{
    part = part + step;
    if (part < 16) return;
    part = part - 16;
    if (left) {
        wave_x--;
        if (wave_x < 4) { left = 0; wave_y = wave_y + 4; }
    } else {
        wave_x++;
        if (wave_x > 84) { left = 1; wave_y = wave_y + 4; }
    }
    if (wave_y > 48) game_over();                     /* they landed */
}

/* The shot touched the wave: which one of the three was it? */
void hit_wave()
{
    unsigned char d, which;
    d = obj_x[2] - wave_x;
    which = 1;
    if (d > 20) which = 2;
    if (d > 52) which = 4;
    alive = alive & (which ^ 7);
    missile_hide(0);
    score_add(0x10);
    sfx_play(SFX_EXPLOSION);
    if (alive == 0) new_wave();
}

void on_vblank()
{
    if (mode != PLAY) { idle(); return; }
    if (joy_left(0) && obj_x[0] > 4) obj_x[0]--;
    if (joy_right(0) && obj_x[0] < 148) obj_x[0]++;

    /* the shot of the player */
    if (obj_y[2] < 88) {
        if (hit_missile0_player1()) hit_wave();
        else if (hit_missile0_pf()) missile_hide(0);
        else if (obj_y[2] > 2) obj_y[2] = obj_y[2] - 2;
        else missile_hide(0);
    } else if (fire_pressed(0)) {
        missile_draw(0, obj_x[0] + 4, HERO_Y - 4, 4);
        sfx_play(SFX_SHOOT);
    }

    /* the shot of the wave. A missile has the copies of its player, so every
     * living invader shoots at the same time */
    if (obj_y[3] < 88) {
        if (hit_missile1_player0()) lose_life();
        else if (hit_missile1_pf()) missile_hide(1);
        else obj_y[3]++;
    } else if ((rand8() & 31) == 0) {
        missile_draw(1, obj_x[1] + 4, wave_y + 8, 3);
    }

    if (mode == PLAY) move_wave();
    X = alive;
    player_size(1, size[X]);
    player_draw(1, SPR_ENEMY + ((frame_count >> 4) & (SPR_ENEMY_FRAMES - 1)), wave_x + offset[X], wave_y);
}
