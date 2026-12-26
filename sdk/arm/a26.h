/**
 * @file a26.h
 * @brief VCS Studio runtime: the API a game uses on the ARM side of a CDFJ
 *        cartridge.
 *
 * A game is a set of callbacks. The runtime owns main(), talks to the 6507
 * kernel through the a26_comm block (sdk/shared/a26_comm.h) and turns the
 * draw calls of each frame into datastreams for the kernel.
 *
 * @code
 * #include "a26.h"
 * static int x = 76;
 * void on_init(void)   { set_background(0x80); }
 * void on_vblank(void) {
 *     if (joy_left(0)) x--;
 *     if (joy_right(0)) x++;
 *     sprite_draw(SPR_SHIP, x, 160, 0);
 * }
 * @endcode
 *
 * Timing: on_vblank() runs inside the 6507 VBLANK and on_overscan() inside
 * OVERSCAN. The 6507 is stalled while the ARM runs, so the time they take is
 * real screen time. Stella does not enforce it, a Harmony does: use
 * `a26 check` and `a26 profile` to stay within budget (docs/manual.md).
 *
 * Coordinates: x 0..159 (pixels 0..7 are hidden by the HMOVE bar),
 * y 0..A26_ROWS-1 in scanlines from the top of the kernel.
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef A26_H
#define A26_H

#include <stdint.h>
#include "a26_comm.h"
#include "a26_config.h"

/* ------------------------------------------------------------------------ */
/** @name Game callbacks (define the ones you need; the rest are empty)     */
/** @{ */
void on_init(void);       /**< once at power-up, after the runtime init */
void on_vblank(void);     /**< every frame: logic and drawing */
void on_overscan(void);   /**< every frame: light work (no drawing) */
/** @} */

/* ------------------------------------------------------------------------ */
/** @name Frame and state machine                                          */
/** @{ */
/** Frames since power-up. */
extern uint32_t a26_frame;
/** Switches to state s; state_frames() restarts at 0. */
void state_go(int s);
/** Current state (0 after power-up). */
int state_now(void);
/** Frames spent in the current state. */
uint32_t state_frames(void);
/** Common states for the splash -> menu -> game -> game over flow. */
enum { STATE_SPLASH, STATE_MENU, STATE_GAME, STATE_GAME_OVER, STATE_USER };
/** @} */

/* ------------------------------------------------------------------------ */
/** @name Input (p = 0 left port, 1 right port)                             */
/** @{ */
/** Joystick p held to a side. */
int joy_left(int p);
int joy_right(int p);
int joy_up(int p);
int joy_down(int p);
/** Fire button held. */
int fire(int p);
/** Fire button went down this frame. */
int fire_pressed(int p);
/** RESET switch went down this frame. */
int switch_reset(void);
/** SELECT switch went down this frame. */
int switch_select(void);
/** 1 when the TV TYPE switch is on B/W. */
int switch_bw(void);
/** Difficulty switch of player p: 1 = A (pro), 0 = B. */
int difficulty(int p);
/** @} */

/* ------------------------------------------------------------------------ */
/** @name Colors and playfield                                              */
/** @{ */
/** NTSC color: hue 0..15, luminance 0..7. */
#define COLOR(hue, lum) ((uint8_t)(((hue) << 4) | ((lum) << 1)))
/** Color of the background and of the playfield. */
void set_background(uint8_t color);
void set_pf_color(uint8_t color);
/** CTRLPF bits for pf_mode(). */
enum { PF_REPEAT = 0, PF_REFLECT = 1, PF_SCORE = 2, PF_PRIORITY = 4 };
/** Playfield mode: PF_REPEAT/PF_REFLECT, optionally | PF_SCORE | PF_PRIORITY.
 *  ball_size 0..3 (1, 2, 4, 8 pixels). */
void pf_mode(int mode, int ball_size);
/** PF0 for the whole frame (4 columns on each screen edge, bits 4..7). */
void pf0_set(uint8_t bits);
/** Playfield grid: 16 columns (left half; the right half repeats or
 *  mirrors it) by A26_ROWS lines. It stays until it is changed. */
void pf_clear(void);
/** Turns one cell of the grid on or off, or reads it. */
void pf_set(int col, int row);
void pf_reset(int col, int row);
int  pf_get(int col, int row);
/** Fills rows [row, row + n) with a 16-bit column mask (bit 15 = column 0). */
void pf_rows(int row, int n, uint16_t mask);
/** Loads a map of 16-bit rows, each repeated row_height lines from row y. */
void pf_load(const uint16_t *map, int rows, int row_height, int y);
/** Scrolls the whole playfield vertically by dy lines (positive = down);
 *  uncovered lines are cleared. */
void pf_scroll(int dy);
/** Asymmetric playfield (`playfield = "asymmetric"`): 40 columns, bits[0]
 *  bit 7 = column 0. Rows are scanlines, stored in pairs. pf_set/pf_get take
 *  columns 0..39; 16-column calls draw the pattern on both halves. */
void pf_rows40(int row, int n, const uint8_t bits[5]);
/** Loads a 40-column map, 5 bytes per row (wide playfield assets). */
void pf_load40(const uint8_t *map, int rows, int row_height, int y);
/** The part of a wider map that begins in column col: rows of `bytes` bytes,
 *  5 for each 40 columns. Drawing it again with another col scrolls sideways,
 *  4 pixels at a time. */
void pf_view40(const uint8_t *map, int bytes, int rows, int row_height, int y, int col);
/** 1 when screen pixel (x 0..159, row y) is a playfield pixel, in the
 *  current mode (PF0, reflected or repeated right half, or 40 columns). */
int pf_hit(int x, int y);
/** 1 when any playfield pixel lies inside the box (checked every 4 pixels
 *  across and at the top, middle and bottom rows). */
int pf_hit_box(int x, int y, int w, int h);
/** Per-line colors (`line_colors = true`). Without the option they set the
 *  whole-screen colors. Header lines between bands keep the last color. */
void line_bg(int row, uint8_t color);
void line_pf_color(int row, uint8_t color);
void line_colors_fill(int row, int n, uint8_t bg, uint8_t pf);
/** @} */

/* ------------------------------------------------------------------------ */
/** @name Sprites
 *  Up to A26_MAX_SPRITES per frame. The runtime packs them into bands of
 *  two hardware players; sprites that do not fit are shown on alternate
 *  frames (flicker) instead of being lost. Sprites closer than 3 lines
 *  vertically share a band.                                               */
/** @{ */
/** Sprite graphics, generated by `a26 assets` from Studio sprites. */
typedef struct {
    uint8_t height;            /**< lines per frame */
    uint8_t frames;            /**< animation frames */
    uint8_t nusiz;             /**< default NUSIZ (copies/stretch) */
    uint8_t width;             /**< width in pixels, for collisions */
    const uint8_t *gfx;        /**< frames * height bytes, top line first */
    const uint8_t *colors;     /**< height bytes (or frames * height) */
    uint8_t color_frames;      /**< 1 or frames */
} a26_gfx;

/** Sprite table generated by the asset compiler (assets.h). */
extern const a26_gfx *const a26_sprites[];

/** Paddle position (`controllers = "paddles"`): 0..A26_ROWS-1, the row
 *  where the capacitor finished charging in the last frame. */
int paddle(int n);
/** Paddle button (left port: paddle 0 SWCHA bit 7, paddle 1 bit 6). */
int paddle_fire(int n);
/** Keyboard controller (`controllers = "keypad"`): key 0..11 in the order
 *  1 2 3 4 5 6 7 8 9 * 0 #. */
int keypad(int key);
/** The key went down this frame. */
int keypad_pressed(int key);
/** First key held, or -1. */
int keypad_get(void);

/** Draws sprite id at (x, y). Returns a handle valid for this frame,
 *  or -1 when the per-frame sprite list is full. */
int sprite_draw(int id, int x, int y, int frame);
/** Same with an explicit graphic. */
int sprite_draw_gfx(const a26_gfx *g, int x, int y, int frame);
/** Mirrors the sprite horizontally. */
void sprite_flip(int handle, int on);
/** Overrides NUSIZ (copies, stretch, missile size). */
void sprite_nusiz(int handle, uint8_t nusiz);
/** Uses one color for every line. */
void sprite_color(int handle, uint8_t color);
/** Missile m (0, 1) or ball (2) on rows [y, y + h) at x. Up to 8 draws per
 *  frame. Draws of one object at different x need a band boundary between
 *  them: the object is moved in a band header (one object per band, like
 *  Space Hive's BAND3 segment), so keep about 5 lines between such draws;
 *  draws that cannot be placed take turns (flicker). */
void missile_draw(int m, int x, int y, int h);
/** Color of missile m (0, 1) and of player m on lines without a sprite.
 *  The ball uses the playfield color. */
void missile_color(int m, uint8_t color);
/** @} */

/* ------------------------------------------------------------------------ */
/** @name Text and score (3x5 font drawn in the playfield, 4 columns/char)  */
/** @{ */
/** Prints up to 4 characters (0-9, A-Z, space, - : ! .) at playfield
 *  column col, row y; each font row is `scale` lines tall. */
void text_print(int col, int y, const char *s, int scale);
/** Prints value as `digits` digits (1..4) with leading zeros. */
void score_print(int col, int y, uint32_t value, int digits, int scale);
/** 48-pixel text line (Space Hive TEXT segment): up to 6 characters across
 *  the middle of the screen, using both players with three copies each.
 *  5 * scale lines tall; costs 4 more lines (header and trailer) and takes
 *  the band: sprites on those lines are not shown. Three per frame. */
int text48_draw(int y, const char *s, uint8_t color, int scale);
/** The same with a number: `digits` digits (1..6) with leading zeros,
 *  centered. */
int number48_draw(int y, uint32_t value, int digits, uint8_t color, int scale);
/** 48-pixel image with a color per line (LOGO segment), from a logo asset. */
typedef struct {
    uint8_t height;            /**< lines */
    const uint8_t *gfx;        /**< 6 bytes per line, left to right */
    const uint8_t *colors;     /**< one color per line */
} a26_logo;
/** Logo table generated by the asset compiler (assets.h). */
extern const a26_logo *const a26_logos[];
/** Draws a logo at row y, centered. Text and logos share 336 bytes per
 *  frame (a text line takes 6 bytes per scanline, a logo 7). */
int logo_draw(const a26_logo *logo, int y);
/** @} */

/* ------------------------------------------------------------------------ */
/** @name Sound (TIA). Channel 0 plays music, channel 1 sound effects; music
 *  uses channel 1 for its bass line while no effect is playing.          */
/** @{ */
/** One frame of a sound effect. A frame with c == 0xFF ends it. */
typedef struct { uint8_t c, f, v; } a26_sfx_frame;
/** Song: two sequences of (note, frames) pairs; note 0 = rest,
 *  0xFF = loop to start, 0xFE = end. Notes index a26_notes. */
typedef struct {
    const uint8_t *melody;
    const uint8_t *bass;
    uint8_t volume;            /**< 0..15 */
    const uint8_t *envelope;   /**< per-frame volume scale 0..15, 0xFF end */
} a26_song;
/** Tuning table: note -> (AUDC, AUDF). Generated by `a26 assets`. */
extern const uint8_t a26_notes[][2];
extern const a26_sfx_frame *const a26_sfx[];
extern const a26_song *const a26_songs[];

/** Plays a sound effect: by id (SFX_NAME), or from a table of your own. */
void sfx_play(int id);
void sfx_play_data(const a26_sfx_frame *s);
/** 1 while an effect plays. */
int  sfx_busy(void);
/** Plays a song: by id (SONG_NAME), or from data of your own. */
void music_play(int song);
void music_play_data(const a26_song *s);
void music_stop(void);
/** Direct register access for custom sound code (applied next VBLANK). */
void audio_set(int ch, uint8_t c, uint8_t f, uint8_t v);
/** @} */

/* ------------------------------------------------------------------------ */
/** @name AtariVox speech (SpeakJet). One byte reaches the SpeakJet per
 *  frame, which is well above its speaking rate.                         */
/** @{ */
/** Phrase table generated from Studio phonemes; each ends with 0xFF. */
extern const uint8_t *const a26_phrases[];
/** 1 when the SpeakJet READY line has been seen high. */
int  avox_present(void);
/** Queues phrase id. */
void avox_say(int id);
/** Queues raw SpeakJet codes, terminated by 0xFF. */
void avox_phonemes(const uint8_t *codes);
/** 1 while queued bytes are still being sent. */
int  avox_busy(void);
/** Drops the queue and resets the SpeakJet. */
void avox_stop(void);
/** SpeakJet controls, applied to the following phonemes. */
void avox_volume(int v);   /**< 0..127 */
void avox_speed(int v);    /**< 0..127 */
void avox_pitch(int v);    /**< 0..255 */
/** @} */

/* ------------------------------------------------------------------------ */
/** @name Digital speech (CDFJ sample mode). Phrases with a "wav" in their
 *  asset carry a 4-bit sample; speak() uses the AtariVox when one is
 *  present and the sample otherwise. While a sample plays, channel 0 is
 *  taken from the music.                                                  */
/** @{ */
/** 4-bit sample, two per byte, high nibble first. */
typedef struct { const uint8_t *data; uint32_t len; uint32_t freq; } a26_sample;
/** Sample of each phrase (NULL when the phrase has no "wav"). */
extern const a26_sample *const a26_phrase_samples[];
/** Plays phrase id: AtariVox if present, else its sample, else nothing. */
void speak(int id);
/** Plays a sample now, replacing the one playing. */
void voice_play(const a26_sample *s);
/** 1 while a sample plays; stops it. */
int  voice_busy(void);
void voice_stop(void);
/** @} */

/* ------------------------------------------------------------------------ */
/** @name AtariVox / SaveKey EEPROM. Offsets are relative to A26_SAVE_BASE
 *  (project.toml, use the range allocated to your game). Each transfer of
 *  up to 16 bytes takes one blank frame.                                  */
/** @{ */
/** Starts writing len bytes (copied now). Returns 0, or -1 when busy. */
int  save_write(int offset, const void *src, int len);
/** Starts reading len bytes into dst (filled when save_busy() drops). */
int  save_read(int offset, void *dst, int len);
/** 1 while a transfer is under way. */
int  save_busy(void);
/** 1 if the last transfer was acknowledged by an EEPROM. */
int  save_ok(void);
/** High score table helper: n entries of 4 bytes stored at offset. */
int  hiscore_load(int offset, uint32_t *table, int n);
int  hiscore_save(int offset, const uint32_t *table, int n);
/** Inserts score into a descending table; returns its rank or -1. */
int  hiscore_insert(uint32_t *table, int n, uint32_t score);
/** @} */

/* ------------------------------------------------------------------------ */
/** @name Utilities (no division inside the frame)                          */
/** @{ */
/** Random numbers: 0..255 and 0..65535. */
uint8_t  rand8(void);
uint16_t rand16(void);
/** 16.16 fixed point. */
typedef int32_t fx;
#define FX(v)      ((fx)((v) * 65536))
#define FX_INT(v)  ((int)((v) >> 16))
/** a * b. */
fx fx_mul(fx a, fx b);
/** a / b for b in 1..255 through a reciprocal table. */
fx fx_div8(fx a, int b);
/** Axis-aligned box overlap. */
int collide(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh);
/** Word-wide fill (value repeated in each byte for unaligned edges) and
 *  copy; n in bytes, any alignment. */
void mem_set32(void *dst, uint32_t value, int n);
void mem_copy32(void *dst, const void *src, int n);
/** Points datastream ds (0..31) at display data offset dd (a DD_* value of
 *  cart_cdfj_layout.h), for streams added in an ejected kernel. Streams
 *  0..9 are reset by the runtime every frame. */
void ds_point(int ds, int dd);
/** Display data RAM left for the game (A26_USER_DISPLAY bytes). */
uint8_t *a26_user_ram(void);

/** CDFJ driver in the ROM: 0 for the original driver, the Open CDFJ
 *  version otherwise (0x0102 for 1.0.2). */
int a26_driver_version(void);
/** Free ARM RAM left by Open CDFJ (524 bytes in 1.0.2), or NULL with the
 *  original driver or when the project does not select driver = "open".
 *  A game that relies on it runs only on hardware with Open CDFJ and in the
 *  built-in emulator, not in Stella. */
void *a26_extra_ram(int *size);
/** @} */

/** @name Scenes (RAD)
 *  A scene asset describes a screen of a game: playfield, colors, actors
 *  with a behavior and a role, rules to win and lose, sounds and music. The
 *  engine runs it: title screen, play, losing a life, next scene, game over.
 *  A project with scenes needs no C at all: without an on_vblank() of its
 *  own the runtime calls scene_run(). With code, call scene_run() from
 *  on_vblank(); on_scene_event() changes what happens.
 *  @{ */
/** Behaviors: how an actor moves. */
enum {
    B_STATIC, B_PLAYER, B_PLAYER_H, B_PLAYER_V, B_PADDLE, B_PATROL_H, B_PATROL_V,
    B_BOUNCE, B_CHASE, B_RANDOM, B_FALL, B_PLATFORM, B_MARCH,
    B_BALL,                    /**< bounces off walls and off the bats, which are the heroes */
    B_FOLLOW_BALL,             /**< a bat of the computer: up and down after the ball */
    B_PADDLE_V,                /**< the paddle of its player, up and down */
    B_BEHAVIORS
};
/** Roles: what touching an actor does. R_HERO2 is the second player: right
 *  port, only there in a game for two. */
enum { R_HERO, R_ENEMY, R_ITEM, R_GOAL, R_DECOR, R_HERO2, R_ROLES };
/** Players of a scene: one; one or two together, chosen on the title
 *  screen; two against each other. */
enum { PLAYERS_ONE, PLAYERS_COOP, PLAYERS_VERSUS };
/** Scrolling of a playfield taller than the arena: the camera climbs or
 *  goes down by itself, or follows the hero. */
enum { SCROLL_NONE, SCROLL_UP, SCROLL_DOWN, SCROLL_FOLLOW, SCROLL_RIGHT, SCROLL_SIDE };
/** Win rules. */
enum { WIN_NONE, WIN_COLLECT_ALL, WIN_DESTROY_ALL, WIN_SCORE, WIN_TIME, WIN_GOAL, WIN_END, WIN_BRICKS };
/** Shots. */
enum { SHOT_NONE, SHOT_UP, SHOT_DOWN, SHOT_FACING, SHOT_AIMED, SHOT_RIGHT, SHOT_LEFT };
/** Scene sounds (indexes of a26_scene.sfx). */
enum { SND_SHOOT, SND_PICKUP, SND_HIT, SND_DIE, SND_WIN, SND_START, SND_COUNT };
/** Events passed to on_scene_event(). */
enum { EV_START, EV_PICKUP, EV_HIT, EV_DIE, EV_WIN, EV_GAME_OVER, EV_GOAL, EV_SHOOT, EV_TOUCH, EV_TICK };

typedef struct {
    uint8_t sprite;            /**< sprite id */
    uint8_t behavior, role;    /**< B_*, R_* */
    uint8_t count;             /**< copies placed from (x, y) by (sx, sy) */
    int16_t x, y;
    int8_t sx, sy;
    uint8_t speed;             /**< pixels per frame, 1..4 (chase: every other frame) */
    uint8_t shoot;             /**< SHOT_* */
    uint8_t fire_rate;         /**< enemies: chance per frame out of 256 */
    uint8_t color;             /**< 0 = sprite colors */
    uint16_t points;
    uint8_t flags;             /**< ACTOR_RESPAWN, ACTOR_ANIMATE, ACTOR_WALLS */
    uint8_t hits;              /**< shots an enemy takes, 1 = one */
} a26_actor_def;
enum { ACTOR_RESPAWN = 1, ACTOR_ANIMATE = 2, ACTOR_WALLS = 4 };

/** Rules: "when this happens, do that". The runtime runs them after
 *  on_scene_event(). */
enum {
    WHEN_START, WHEN_TOUCH, WHEN_SHOT, WHEN_FIRE, WHEN_DIE,   /**< who: actor definition */
    WHEN_EVERY,                /**< every n seconds */
    WHEN_SCORE,                /**< once, when the score reaches n */
    WHEN_TIME_LEFT,            /**< when n seconds are left */
    WHEN_LEFT                  /**< once, when n of who are left */
};
enum {
    DO_SCORE, DO_LIVES, DO_TIME, DO_WIN, DO_LOSE, DO_GOTO, DO_SPAWN, DO_DESTROY, DO_SPEED,
    DO_MOVE, DO_SPRITE, DO_SOUND, DO_SAY, DO_MUSIC, DO_BACKGROUND, DO_WALLS, DO_MESSAGE
};
typedef struct {
    uint8_t when, who;         /**< WHEN_*, actor definition (0xFF: any) */
    uint16_t n;
    uint8_t act, target;       /**< DO_*, actor definition */
    int16_t value;
    const char *text;          /**< DO_MESSAGE, up to 6 characters */
} a26_rule;
#define A26_MAX_RULES 16

typedef struct {
    const a26_actor_def *actors;
    uint8_t nactors;
    uint8_t bg, pf_color, pf_mode;     /**< colors, PF_REFLECT or PF_REPEAT */
    uint8_t pf0;                       /**< PF0 bits (screen edges) */
    const uint16_t *pf;                /**< 16-column map or NULL */
    const uint8_t *pf40;               /**< 40-column map or NULL */
    uint8_t pf_rows, pf_row_height;
    int16_t pf_y;
    uint8_t top, bottom, left, right;  /**< arena: actors stay inside */
    uint8_t lives, win, hud;           /**< hud: 0 none, 1 score and lives */
    int8_t next;                       /**< next scene, -1 = back to the first */
    int8_t music;                      /**< song, -1 none */
    uint16_t time;                     /**< seconds, 0 = no limit */
    uint16_t win_score;
    int8_t sfx[SND_COUNT];             /**< -1 = silent */
    const char *title;                 /**< up to 6 characters, title screen */
    const a26_rule *rules;
    uint8_t nrules;
    uint8_t players;                   /**< PLAYERS_* */
    uint8_t scroll, scroll_speed;      /**< SCROLL_*, lines (or pixels) per 16 frames */
    uint8_t pf_bytes;                  /**< bytes per row of pf40: 5 per screen side by side */
    uint8_t bricks;                    /**< columns of a brick that the ball breaks; 0: walls do not break */
    uint8_t loop;                      /**< 1: a level that scrolls by itself starts again at its end */
    uint8_t pits;                      /**< 1: whoever runs and jumps loses a life at the bottom of the arena */
} a26_scene;
extern const a26_scene *const a26_scenes[];
/** The scene the game starts with ("start": true, or the first one). */
extern const int a26_first_scene;

/** A live actor (up to A26_MAX_ACTORS). */
typedef struct {
    int16_t x, y;
    int8_t dx, dy;
    uint8_t def;               /**< index in the scene's actors */
    uint8_t alive;
    uint8_t frame, timer;
    uint8_t w, h;
    uint8_t sprite, behavior, role;
    uint8_t speed, hits;
    uint8_t touching;          /**< players touching it in the last frame (bits) */
} a26_actor;
#define A26_MAX_ACTORS 24

/** Loads scene id and shows its title screen (fire starts). */
void scene_start(int id);
/** Loads scene id and plays it at once, keeping score and lives. */
void scene_play(int id);
/** Runs the current scene one frame: call it from on_vblank(). Starts the
 *  first scene if none was started. */
void scene_run(void);
/** Scene being played (SCENE_NAME), -1 before the first one. */
int scene_now(void);
/** Score and lives of the game in progress. */
uint32_t scene_score(void);
/** Score of player 0 or 1 (the second one counts apart in versus games). */
uint32_t scene_score_of(int player);
/** Players in the game: 1 or 2. */
int scene_players(void);
/** First line of the map on screen; an actor is drawn at y - scene_camera()
 *  + top. 0 in scenes that do not scroll. */
int scene_camera(void);
/** Best scores (rank 0..4): initials receives 3 letters and a zero. */
uint32_t scene_best(int rank, char *initials);
void scene_add_score(int points);
int scene_lives(void);
void scene_set_lives(int n);
/** Seconds left (scenes with a time limit). */
int scene_time(void);
/** Ends the scene as won (next scene) or lost (one life). */
void scene_win(void);
void scene_lose(void);
/** Places of the actor list in use; the dead ones count too. */
int actor_count(void);
/** Actor i, 0 to actor_count() - 1; it may be dead (alive == 0). */
a26_actor *actor_get(int i);
/** First live actor placed from definition def (ACTOR_<SCENE>_<NAME>), or NULL. */
a26_actor *actor_of(int def);
/** Adds an actor of definition def at (x, y); returns it or NULL. */
a26_actor *actor_spawn(int def, int x, int y);
/** Removes an actor. */
void actor_kill(a26_actor *a);
/** Called on every scene event; return nonzero to skip what the engine
 *  would do (score, sound, losing a life...). a and b may be NULL. */
int on_scene_event(int event, a26_actor *a, a26_actor *b);
/** @} */

#endif
