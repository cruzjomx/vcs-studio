/*
 * game.c - shooter template: a compact take on Space Hive.
 *
 * What it shows:
 *   - a 4 x 6 formation drawn with only 8 sprite draws: each row is two
 *     sprites whose NUSIZ copies (three close copies) stand for three bees;
 *     when bees die the copy pattern and the x offset change (the Space
 *     Hive per-row NUSIZ trick)
 *   - a diving bee that crosses the formation rows: the band allocator
 *     flickers only where it really overlaps a row
 *   - missile 0 as the player shot, the ball as up to three enemy bombs,
 *     moved to each bomb's x between bands
 *   - sound effects, a title song, phrases spoken by the AtariVox or, without
 *     one, as CDFJ digital samples (speak()), and a high score kept in the
 *     AtariVox/SaveKey EEPROM
 *   - the score as a 48-pixel text line and bullets that keep their own x in
 *     every band (missile_draw() several times per frame)
 *
 * (c) 2026 JCV Games
 */
#include "assets.h"

#define ROWS        4
#define ROW_Y0      40
#define ROW_STEP    16
#define GROUP_GAP   56          /* x distance between the P0 and P1 groups */
#define PLAYER_Y    176
#define SAVE_HISCORE 0          /* EEPROM offset inside the game's range */

enum { TITLE = STATE_MENU, PLAY = STATE_GAME, OVER = STATE_GAME_OVER };

static uint8_t alive[ROWS];     /* 6 bits per row, bit 0 = leftmost bee */
static int form_x, form_dx, wave, anim;
static int px, lives, invuln;
static int shot_x, shot_y;      /* shot_y < 0: no shot */
#define BOMBS 3
static int bomb_x[BOMBS], bomb_y[BOMBS];
static int dive_row, dive_col, dive_x, dive_y, dive_dx;   /* dive_row < 0: none */
static int boom_x, boom_y, boom_t;
static uint32_t score, hiscore[1];
static int shown_lives = -1;     /* HUD cache: text is costly to redraw */

/* three close copies (16 px apart): alive pattern -> NUSIZ and x offset */
static const uint8_t copies_nusiz[8] = { 0, 0, 0, 1, 0, 2, 1, 3 };
static const uint8_t copies_off[8]   = { 0, 0, 16, 0, 32, 0, 16, 0 };

static int bee_x(int col) { return form_x + (col < 3 ? col * 16 : GROUP_GAP + (col - 3) * 16); }
static int row_y(int row) { return ROW_Y0 + row * ROW_STEP; }

static void new_wave(void)
{
    for (int r = 0; r < ROWS; r++) alive[r] = 0x3F;
    form_x = 20;
    form_dx = 1;
    dive_row = -1;
    for (int i = 0; i < BOMBS; i++) bomb_y[i] = -1;
    wave++;
    speak(wave % 5 == 0 ? PHRASE_WARNING : PHRASE_READY);
}

static void new_game(void)
{
    score = 0;
    lives = 3;
    shown_lives = -1;
    pf_clear();
    wave = 0;
    px = 76;
    shot_y = -1;
    invuln = 90;
    music_stop();
    new_wave();
    state_go(PLAY);
}

void on_init(void)
{
    set_background(COLOR(0, 0));
    set_pf_color(COLOR(1, 6));
    missile_color(0, COLOR(1, 7));
    pf_mode(PF_REPEAT, 1);
    hiscore_load(SAVE_HISCORE, hiscore, 1);
    state_go(TITLE);
}

static void explode(int x, int y)
{
    boom_x = x;
    boom_y = y;
    boom_t = 16;
    sfx_play(SFX_HIT);
}

static void kill_player(void)
{
    explode(px, PLAYER_Y);
    sfx_play(SFX_DIE);
    invuln = 120;
    if (--lives > 0) return;
    if (hiscore_insert(hiscore, 1, score) == 0) hiscore_save(SAVE_HISCORE, hiscore, 1);
    speak(PHRASE_OVER);
    state_go(OVER);
}

/* ---- per frame ---------------------------------------------------------- */
static void move_formation(void)
{
    int left = 99, right = -1;
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < 6; c++)
            if (alive[r] & (1 << c)) {
                if (c < left) left = c;
                if (c > right) right = c;
            }
    if (right < 0 && dive_row < 0) {
        score += 500;
        speak(PHRASE_CLEAR);
        new_wave();
        return;
    }
    if ((a26_frame & 1) || wave > 3) {
        form_x += form_dx;
        if (right >= 0 && (bee_x(right) > 148 || bee_x(left) < 10)) form_dx = -form_dx;
    }
}

static void start_dive(void)
{
    int r = rand8() & 3, c = (rand8() * 6) >> 8;
    if (!(alive[r] & (1 << c))) return;
    alive[r] &= (uint8_t)~(1 << c);
    dive_row = r;
    dive_col = c;
    dive_x = bee_x(c);
    dive_y = row_y(r);
    dive_dx = dive_x < px ? 1 : -1;
}

static void move_diver(void)
{
    if (dive_row < 0) {
        if (rand8() < 2 + wave) start_dive();
        return;
    }
    dive_y += 2;
    if ((a26_frame & 3) == 0) dive_dx = dive_x < px ? 1 : -1;
    dive_x += dive_dx;
    if (dive_y > 190) {                 /* back to its place in the formation */
        alive[dive_row] |= (uint8_t)(1 << dive_col);
        dive_row = -1;
    }
}

static void move_shots(void)
{
    if (fire_pressed(0) && shot_y < 0) {
        shot_x = px + 3;
        shot_y = PLAYER_Y - 4;
        sfx_play(SFX_SHOT);
    }
    if (shot_y >= 0) {
        shot_y -= 4;
        if (shot_y < 24) shot_y = -1;
    }
    for (int i = 0; i < BOMBS; i++) {
        if (bomb_y[i] < 0 && rand8() < 4 + wave) {
            int r = rand8() & 3, c = (rand8() * 6) >> 8;
            if (alive[r] & (1 << c)) { bomb_x[i] = bee_x(c) + 4; bomb_y[i] = row_y(r) + 8; }
        } else if (bomb_y[i] >= 0) {
            bomb_y[i] += 3;
            if (bomb_y[i] > 188) bomb_y[i] = -1;
        }
    }
}

static void collisions(void)
{
    if (shot_y >= 0) {
        for (int r = 0; r < ROWS && shot_y >= 0; r++) {
            if (shot_y > row_y(r) + 7 || shot_y + 4 < row_y(r)) continue;
            for (int c = 0; c < 6; c++)
                if ((alive[r] & (1 << c)) && shot_x >= bee_x(c) && shot_x < bee_x(c) + 8) {
                    alive[r] &= (uint8_t)~(1 << c);
                    score += 10 * (ROWS - r);
                    explode(bee_x(c), row_y(r));
                    shot_y = -1;
                    break;
                }
        }
        if (shot_y >= 0 && dive_row >= 0 && collide(shot_x, shot_y, 1, 4, dive_x, dive_y, 8, 7)) {
            score += 100;
            explode(dive_x, dive_y);
            dive_row = -1;
            shot_y = -1;
        }
    }
    if (invuln) { invuln--; return; }
    for (int i = 0; i < BOMBS; i++)
        if (bomb_y[i] >= 0 && collide(bomb_x[i], bomb_y[i], 1, 4, px, PLAYER_Y, 8, 8)) { bomb_y[i] = -1; kill_player(); return; }
    if (dive_row >= 0 && collide(dive_x, dive_y, 8, 7, px, PLAYER_Y, 8, 8)) { dive_row = -1; kill_player(); }
}

/* ---- drawing ------------------------------------------------------------ */
static void draw_formation(void)
{
    for (int r = 0; r < ROWS; r++)
        for (int g = 0; g < 2; g++) {
            int m = (alive[r] >> (g * 3)) & 7;
            if (!m) continue;
            int h = sprite_draw(SPR_BEE, form_x + g * GROUP_GAP + copies_off[m], row_y(r), anim);
            sprite_nusiz(h, copies_nusiz[m]);
        }
}

static void draw_hud(void)
{
    char s[7];
    uint32_t v = score > 999999 ? 999999 : score;
    static const uint32_t pow10[6] = { 100000, 10000, 1000, 100, 10, 1 };
    for (int i = 0; i < 6; i++) {                /* digits by subtraction */
        s[i] = '0';
        while (v >= pow10[i]) { v -= pow10[i]; s[i]++; }
    }
    s[6] = 0;
    text48_draw(4, s, COLOR(1, 7), 2);           /* 48-pixel score line */
    if (lives == shown_lives) return;
    shown_lives = lives;
    pf_clear();
    for (int i = 0; i < lives - 1 && i < 4; i++) pf_rows(186 - i * 3, 2, (uint16_t)(0x8000 >> (i * 2)));
}

static void play(void)
{
    if (joy_left(0) && px > 10) px -= 2;
    if (joy_right(0) && px < 150) px += 2;
    anim = (a26_frame >> 4) & 1;
    move_formation();
    move_diver();
    move_shots();
    collisions();

    draw_hud();
    draw_formation();
    if (dive_row >= 0) sprite_draw(SPR_BEE, dive_x, dive_y, anim);
    if (!(invuln & 4)) sprite_draw(SPR_SHIP, px, PLAYER_Y, 0);
    if (shot_y >= 0) missile_draw(0, shot_x, shot_y, 4);
    for (int i = 0; i < BOMBS; i++)
        if (bomb_y[i] >= 0) missile_draw(2, bomb_x[i], bomb_y[i], 4);
    if (boom_t) { sprite_draw(SPR_BOOM, boom_x, boom_y, boom_t > 8 ? 0 : 1); boom_t--; }
}

static void title(void)
{
    if (state_frames() == 1) {
        music_play(SONG_THEME);
        pf_clear();
        text_print(0, 40, "HIVE", 4);
    }
    if (state_frames() == 30)          /* the high score has been read by now */
        score_print(0, 120, hiscore[0] > 9999 ? 9999 : hiscore[0], 4, 2);
    anim = (a26_frame >> 4) & 1;
    sprite_draw(SPR_BEE, 60 + (a26_frame & 31), 90, anim);
    sprite_draw(SPR_SHIP, 76, 160, 0);
    if (fire_pressed(0) || switch_reset()) new_game();
}

static void over(void)
{
    if (state_frames() == 1) {
        pf_clear();
        text_print(0, 60, "GAME", 3);
        text_print(0, 90, "OVER", 3);
    }
    if (state_frames() > 180 || (state_frames() > 30 && fire_pressed(0))) state_go(TITLE);
}

void on_vblank(void)
{
    if (switch_reset() && state_now() != TITLE) new_game();
    switch (state_now()) {
    case TITLE: title(); break;
    case PLAY:  play();  break;
    case OVER:  over();  break;
    }
}
