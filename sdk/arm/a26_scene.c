/*
 * a26_scene.c - the scene engine (RAD).
 *
 * A scene asset becomes an a26_scene table (assets.c). The engine places
 * the actors, moves them by behavior, resolves touches by role, keeps score,
 * lives and time, draws the HUD and runs the title / play / lose / win /
 * game over cycle. Everything is plain runtime calls (sprite_draw,
 * missile_draw, pf_hit_box, text48_draw), so a game can mix scenes with its
 * own code and replace any default through on_scene_event(). Rules ("when
 * the hero touches a key, open the door") are a table too: see run_rules().
 *
 * Actors live in display data (a26_actors), which leaves the 2 KB of ARM
 * RAM to the stack and the game.
 *
 * Cost: about 40 ARM instructions per actor per frame plus the touch tests
 * (hero against every actor, shots against enemies).
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "a26.h"
#include "a26_internal.h"

#pragma GCC optimize ("O2")            /* the engine runs every frame: speed over size */

#ifdef A26_HAS_SCENES
#define RARE __attribute__((cold, noinline))     /* not in the frame loop: small, not fast */

__attribute__((weak)) const int a26_test_scene = -1;      /* a26 build --scene */
__attribute__((weak)) int on_scene_event(int event, a26_actor *a, a26_actor *b)
{
    (void)event; (void)a; (void)b;
    return 0;
}

enum { SC_IDLE, SC_TITLE, SC_PLAY, SC_DYING, SC_WON, SC_OVER, SC_FINISHED, SC_ENTRY };

static const a26_scene *sc;
static int8_t sc_id = -1, hero[2] = { -1, -1 };
static uint8_t sc_state, invuln[2], two, cur;       /* two: a second player; cur: the one acting */
static int16_t sc_timer;
static uint32_t score[2];
static int lives, seconds, frame60, nact;
static int quiet;                       /* loading takes the frame: draw from the next one */
_Static_assert(sizeof(a26_actor) * A26_MAX_ACTORS + 2 <= A26_ACTORS_SIZE, "a26_actors is too small");
#define live ((a26_actor *)(((uintptr_t)A26_DD + DD_a26_actors + 1) & ~(uintptr_t)1))

/* the block of B_MARCH actors moves as one */
static int8_t march_dx;
static uint8_t march_timer, march_drop;
/* rules: once-only bits and countdowns of WHEN_EVERY */
static uint16_t rule_done, rule_wait[A26_MAX_RULES];
/* the ball: frames to the next serve, and what is left to break */
static uint8_t ball_wait;
static int16_t bricks_left;
static const char *message;
static uint8_t message_time;

/* shots: 0 = the hero's (missile 0), 1..3 = enemies' and 4 = the second
 * player's (missile 1) */
typedef struct { int16_t x, y; int8_t dx, dy; uint8_t on; } shot_t;
#define SHOTS 5
static shot_t shots[SHOTS];

/* Scrolling: actors live in map lines, and line y of the map is on line
 * y - voff of the screen; levels that scroll sideways do the same with x and
 * hoff. Without scrolling both are 0 and everything agrees. */
static int16_t cam, cam_line, cam_max, voff, hoff, wtop, wbot, wleft, wright;
static uint8_t cam_sub, rh_shift, pf_off;

#define VERSUS (sc->players == PLAYERS_VERSUS)
/* What no scene of the project uses is not in the cartridge: A26_VSCROLL,
 * A26_SIDE and A26_BALL come from a26 build. */
#define SCROLL (A26_VSCROLL || A26_SIDE ? sc->scroll : SCROLL_NONE)
#define SIDEWAYS (A26_SIDE && SCROLL >= SCROLL_RIGHT)
#define HOFF (A26_SIDE ? hoff : 0)
#define VOFF (A26_VSCROLL ? voff : 0)
#define AUTO_SCROLL (SCROLL && SCROLL != SCROLL_FOLLOW && SCROLL != SCROLL_SIDE)
static int view_h(void) { return sc->bottom - sc->top; }

/* Pictures cut at the edges of a scrolling level (in display data, like the
 * actors) */
#ifdef A26_SCROLLS
#define A26_CLIPS 5
_Static_assert(sizeof(a26_gfx) * A26_CLIPS + 3 <= A26_CLIPS_SIZE, "a26_clips is too small");
#define clips ((a26_gfx *)(((uintptr_t)A26_DD + DD_a26_clips + 3) & ~(uintptr_t)3))
#else
#define A26_CLIPS 0
#define clips ((a26_gfx *)0)
#endif
#define TITLE_TIME 300                  /* frames before the best scores */

/* A rule or the game may win, lose or load a scene in the middle of a frame:
 * what follows in that frame must not act on the new state. */
static int changed(void) { return sc_state != SC_PLAY || quiet; }

/* ---- small helpers ---------------------------------------------------------- */
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int sgn(int v) { return (v > 0) - (v < 0); }

/* a * b / c for small values, by shifting and subtracting (no divide) */
static int muldiv(int a, int b, int c)
{
    uint32_t n = (uint32_t)(a * b), q = 0, d = (uint32_t)c;
    if (c <= 0) return 0;
    for (int bit = 15; bit >= 0; bit--)
        if (n >= d << bit) { n -= d << bit; q |= 1u << bit; }
    return (int)q;
}

static const a26_actor_def *def_of(const a26_actor *a) { return &sc->actors[a->def]; }

static int event(int ev, a26_actor *a, a26_actor *b) { return on_scene_event(ev, a, b); }

static void sound(int which)
{
    if (sc && sc->sfx[which] >= 0) sfx_play(sc->sfx[which]);
}

/* The two players: index in live[], joystick port and score */
static int is_hero(const a26_actor *a) { return a->role == R_HERO || a->role == R_HERO2; }
static int port(const a26_actor *a) { return a->role == R_HERO2; }
static uint32_t *score_of(int p) { return &score[VERSUS ? p : 0]; }

static const a26_actor *nearest_hero(const a26_actor *a)
{
    const a26_actor *best = 0;
    int dist = 0x7FFF;
    for (int p = 0; p < 2; p++) {
        if (hero[p] < 0 || !live[hero[p]].alive) continue;
        const a26_actor *h = &live[hero[p]];
        int dx = h->x - a->x, dy = h->y - a->y;
        int d = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
        if (d < dist) { dist = d; best = h; }
    }
    return best;
}

/* Is there a wall at map position (x, y)? On screen the playfield itself
 * answers; what is just outside comes from the map. */
static int solid(int x, int y)
{
    if (SIDEWAYS) {                     /* the map is wider than the screen: it knows everything, and faster */
        y -= sc->pf_y;
        if (pf_off || x < 0 || x >= sc->pf_bytes << 5 || y < 0 || y >> rh_shift >= sc->pf_rows) return 0;
        return sc->pf40[(y >> rh_shift) * sc->pf_bytes + (x >> 5)] >> (7 - ((x >> 2) & 7)) & 1;
    }
    int s = y - VOFF;
    if (!SCROLL || (s >= sc->top && s < sc->bottom)) return pf_hit(x, s);
    if (pf_off || (unsigned)x > 159 || y < 0 || y >= wbot) return 0;
    int r = y >> rh_shift;
    if (sc->pf40) return sc->pf40[r * 5 + (x >> 5)] >> (7 - ((x >> 2) & 7)) & 1;
    if (x >= 80) x = sc->pf_mode ? 159 - x : x - 80;
    if (x < 16) return (sc->pf0 >> (4 + (x >> 2))) & 1;
    return sc->pf[r] >> (15 - ((x - 16) >> 2)) & 1;
}

/* walls on the edge an actor moves into: 3 tests instead of a whole box */
static int blocked_x(const a26_actor *a, int nx)
{
    if (!(def_of(a)->flags & ACTOR_WALLS)) return 0;
    int ex = nx < a->x ? nx : nx + a->w - 1;
    return solid(ex, a->y) || solid(ex, a->y + (a->h >> 1)) || solid(ex, a->y + a->h - 1);
}

static int blocked_y(const a26_actor *a, int ny)
{
    if (!(def_of(a)->flags & ACTOR_WALLS)) return 0;
    int ey = ny < a->y ? ny : ny + a->h - 1;
    return solid(a->x, ey) || solid(a->x + (a->w >> 1), ey) || solid(a->x + a->w - 1, ey);
}

static void run_rules(int when, a26_actor *who);

/* ---- the ball --------------------------------------------------------------- */
/* Its dx and dy are quarters of a pixel, and the low bits of timer the quarters
 * that are still to come: 0 and 1 of x, 2 and 3 of y. */
__attribute__((unused)) static int is_level(const a26_actor *a) { return a->behavior == B_PADDLE || a->behavior == B_PLAYER_H; }

RARE static void serve(a26_actor *a)
{
    const a26_actor_def *d = def_of(a);
    int s = a->speed * 2 + 2, side = rand8() & 1;
    a->x = (int16_t)(d->x + HOFF);
    a->y = d->y;
    a->timer = 0;
    a->dx = (int8_t)(VERSUS ? (side ? s : -s) : (side ? 3 : -3));
    a->dy = (int8_t)(VERSUS ? ((rand8() & 7) - 4) | 1 : s);
    ball_wait = 50;
}

/* The brick at x, y of the screen: gone. */
static void break_brick(int x, int y)
{
    int n = sc->bricks, h = sc->pf_row_height, col = x >> 2, row = sc->pf_y;
    if (!A26_ASYM) { if (x >= 80) x = sc->pf_mode ? 159 - x : x - 80; col = (x - 16) >> 2; if (col < 0) return; }
    while (row + h <= y) row += h;
    col -= col & (n - 1);
    for (int r = row; r < row + h; r += A26_ASYM ? 2 : 1)
        for (int k = 0; k < n; k++) pf_reset(col + k, r);
    bricks_left--;
}

RARE __attribute__((unused)) static void count_bricks(void)
{
    int n = sc->bricks, cols = sc->pf40 ? 40 : 16;
    bricks_left = 0;
    if (!n) return;
    for (int r = 0; r < sc->pf_rows; r++)
        for (int k = 0; k < cols; k += n) {
            int on = 0;
            for (int j = k; j < k + n; j++) on |= sc->pf40 ? sc->pf40[r * 5 + (j >> 3)] >> (7 - (j & 7)) & 1 : sc->pf[r] >> (15 - j) & 1;
            bricks_left = (int16_t)(bricks_left + on);
        }
}

/* One pixel further; returns 0 where something is in the way. */
static int ball_step(a26_actor *a, int dx, int dy)
{
    int nx = a->x + dx, ny = a->y + dy, x = nx + (dx > 0 ? a->w - 1 : 0), y = ny + (dy > 0 ? a->h - 1 : 0);
    if (dx) y = ny + (a->h >> 1); else x = nx + (a->w >> 1);
    if (dx && !VERSUS && (nx < wleft || nx + a->w > wright)) return 0;
    if (dy && (ny < wtop || (ny + a->h > wbot && (VERSUS || !is_level(&live[hero[0]]))))) return 0;
    if ((def_of(a)->flags & ACTOR_WALLS) && solid(x, y)) {
        if (sc->bricks) {
            break_brick(x - HOFF, y - VOFF);
            *score_of(cur) += def_of(a)->points;
            sound(SND_HIT);
        }
        return 0;
    }
    a->x = (int16_t)nx;
    a->y = (int16_t)ny;
    return 1;
}

/* Off a bat: the further from its middle, the wider the angle. */
static void bat_hits(a26_actor *b, const a26_actor *h, int p)
{
    int s = b->speed * 2 + 2, flat = is_level(h);
    int off = flat ? (b->x + (b->w >> 1)) - (h->x + (h->w >> 1)) : (b->y + (b->h >> 1)) - (h->y + (h->h >> 1));
    int half = ((flat ? h->w : h->h) >> 1) + 1, turn = off < 0 ? -muldiv(-off * (s + 1), 1, half) : muldiv(off * (s + 1), 1, half);
    if (flat) {
        if (b->dy < 0) return;
        b->dy = (int8_t)-s;
        b->dx = (int8_t)(turn ? turn : b->dx < 0 ? -1 : 1);
    } else {
        int left = h->x < 80;
        if (left ? b->dx > 0 : b->dx < 0) return;
        b->dx = (int8_t)(left ? s : -s);
        b->dy = (int8_t)(turn ? turn : rand8() & 1 ? 1 : -1);          /* never quite flat */
        if (++b->hits > 3 && b->speed < 5) { b->hits = 0; b->speed++; }       /* a long rally gets faster */
    }
    cur = (uint8_t)p;
    sound(SND_SHOOT);
}

__attribute__((unused)) static void ball_move(a26_actor *a)
{
    if (ball_wait) { ball_wait--; return; }
    int qx = (a->timer & 3) + a->dx, qy = (a->timer >> 2 & 3) + a->dy, nx = qx >> 2, ny = qy >> 2;
    a->timer = (uint8_t)((qx & 3) | (qy & 3) << 2);
    for (int n = nx < 0 ? -nx : nx; n; n--) if (!ball_step(a, sgn(nx), 0)) { a->dx = (int8_t)-a->dx; break; }
    for (int n = ny < 0 ? -ny : ny; n; n--) if (!ball_step(a, 0, sgn(ny))) { a->dy = (int8_t)-a->dy; break; }
    for (int p = 0; p < 2; p++) {
        if (hero[p] < 0 || !live[hero[p]].alive) continue;
        const a26_actor *h = &live[hero[p]];
        if (collide(a->x, a->y, a->w, a->h, h->x, h->y, h->w, h->h)) bat_hits(a, h, p);
    }
    for (int i = 0; i < nact; i++) {                    /* enemies break too */
        a26_actor *e = &live[i];
        if (!e->alive || e->role != R_ENEMY || !collide(a->x, a->y, a->w, a->h, e->x, e->y, e->w, e->h)) continue;
        a->dy = (int8_t)-a->dy;
        if (e->hits > 1) { e->hits--; sound(SND_HIT); break; }
        *score_of(cur) += def_of(e)->points;
        run_rules(WHEN_SHOT, e);
        if (changed()) return;
        sound(SND_HIT);
        e->alive = 0;
        break;
    }
    if (VERSUS && (a->x < sc->left || a->x + a->w > sc->right)) {
        int p = a->x < sc->left;                        /* the point is for the other side */
        score[p] += def_of(a)->points ? def_of(a)->points : 1;
        sound(SND_PICKUP);
        a->speed = def_of(a)->speed ? def_of(a)->speed : 1;
        a->hits = 1;
        serve(a);
    } else if (!VERSUS && a->y >= wbot - 1) {
        cur = 0;
        serve(a);
        scene_lose();
    }
}

__attribute__((unused)) static const a26_actor *the_ball(void)
{
    for (int i = 0; i < nact; i++) if (live[i].alive && live[i].behavior == B_BALL) return &live[i];
    return 0;
}

/* random position inside the arena that is not in a wall; falling things
 * go back to the top */
RARE static void place_random(a26_actor *a)
{
    int w = sc->right - sc->left - a->w, h = view_h() - a->h, top = sc->top + VOFF;
    for (int tries = 0; tries < 8; tries++) {
        a->x = (int16_t)(sc->left + HOFF + ((rand8() * (w > 0 ? w : 1)) >> 8));
        a->y = (int16_t)(top + ((rand8() * (h > 0 ? h : 1)) >> 8));
        if (a->behavior == B_FALL) { a->y = (int16_t)top; return; }
        if (!pf_hit_box(a->x - HOFF, a->y - VOFF, a->w, a->h)) return;
    }
}

static void set_behavior(a26_actor *a, int behavior);
RARE static void init_actor(a26_actor *a, int def, int x, int y)
{
    const a26_actor_def *d = &sc->actors[def];
    const a26_gfx *g = a26_sprites[d->sprite];
    a->def = (uint8_t)def;
    a->x = (int16_t)x;
    a->y = (int16_t)y;
    a->alive = 1;
    a->frame = 0;
    a->timer = 0;
    a->w = g->width ? g->width : 8;
    a->h = g->height;
    a->sprite = d->sprite;
    a->behavior = d->behavior;
    a->role = d->role;
    a->speed = d->speed ? d->speed : 1;
    a->hits = d->hits ? d->hits : 1;
    a->touching = 0;
    set_behavior(a, d->behavior);
    if (d->sx < 0 || d->sy < 0) a->dx = (int8_t)-a->dx;
}

static void set_behavior(a26_actor *a, int behavior)
{
    int s = a->speed;
    a->behavior = (uint8_t)behavior;
    a->dx = a->dy = 0;
    a->timer = 0;
    switch (behavior) {
    case B_PATROL_H: a->dx = (int8_t)s; break;
    case B_PATROL_V: a->dy = (int8_t)s; break;
    case B_BOUNCE: a->dx = (int8_t)s; a->dy = (int8_t)s; break;
    case B_FALL: a->dy = (int8_t)s; break;
    case B_BALL: if (A26_BALL) serve(a); break;
    default: break;
    }
}

/* (re)places every actor of the scene from its definitions */
RARE static void place_all(void)
{
    nact = 0;
    hero[0] = hero[1] = -1;
    for (int d = 0; d < sc->nactors; d++) {
        const a26_actor_def *def = &sc->actors[d];
        int n = def->count ? def->count : 1;
        for (int k = 0; k < n && nact < A26_MAX_ACTORS; k++) {
            init_actor(&live[nact], d, def->x + k * def->sx, def->y + k * def->sy);
            if (def->role == R_HERO && hero[0] < 0) hero[0] = (int8_t)nact;
            if (def->role == R_HERO2) {
                if (two && hero[1] < 0) hero[1] = (int8_t)nact;
                else live[nact].alive = 0;             /* nobody plays it */
            }
            nact++;
        }
    }
    for (int i = 0; i < SHOTS; i++) shots[i].on = 0;
    march_dx = 1;
    march_timer = march_drop = 0;
}

/* A free place for a hero in a level that scrolls by itself: its starting
 * place on the screen, or the nearest one without walls. */
RARE static void restart_here(a26_actor *a, const a26_actor_def *def)
{
    if (SIDEWAYS) {
        int y = def->y;
        for (int k = 0; k < 40; k++) {
            int x = clampi(def->x + cam + 8 * ((k + 1) >> 1), wleft + cam, cam + sc->right - a->w);
            if (k & 1) continue;
            a->x = (int16_t)x;
            a->y = (int16_t)y;
            if (!pf_hit_box(x - HOFF, y, a->w, a->h)) return;
        }
        return;
    }
    if (!A26_VSCROLL) return;
    int start = SCROLL == SCROLL_UP ? cam_max : 0;
    a->y = (int16_t)clampi(cam + def->y - start, cam, cam + view_h() - a->h);
    for (int k = 0; k < 40; k++) {
        int dx = (k & 1 ? -1 : 1) * 8 * ((k + 1) >> 1);
        int x = clampi(def->x + dx, sc->left, sc->right - a->w);
        if (!pf_hit_box(x, a->y - VOFF, a->w, a->h)) { a->x = (int16_t)x; return; }
    }
}

/* A runner who follows a long level goes on from the last ground before the
 * place where it was lost, not from the beginning. */
RARE static int ground_before(a26_actor *a, const a26_actor_def *def)
{
    for (int x = a->x - 16; x > def->x; x -= 8)
        for (int fy = sc->pf_y + ((sc->pf_rows - 1) << rh_shift); fy > wtop + a->h; fy -= 1 << rh_shift)
            if (solid(x, fy) && solid(x + 7, fy) && !solid(x, fy - 1) && !solid(x + 7, fy - 1) && !solid(x, fy - a->h) && !solid(x + 7, fy - a->h)) {
                a->x = (int16_t)x;
                a->y = (int16_t)(fy - a->h);
                return 1;
            }
    return 0;
}

/* back to the start positions after losing a life: hero and enemies move
 * back, items and dead enemies stay as they are. A level that scrolls by
 * itself goes on from where it was. */
RARE static void reset_positions(void)
{
    int idx = 0;
    for (int d = 0; d < sc->nactors; d++) {
        const a26_actor_def *def = &sc->actors[d];
        int n = def->count ? def->count : 1;
        for (int k = 0; k < n && idx < nact; k++, idx++) {
            a26_actor *a = &live[idx];
            if (a->def != d || !a->alive) continue;
            if (AUTO_SCROLL) {
                if (is_hero(a)) { init_actor(a, d, def->x, def->y); restart_here(a, def); }
                continue;
            }
            if (SIDEWAYS && a->behavior == B_PLATFORM && is_hero(a) && ground_before(a, def)) { a->dx = a->dy = 0; a->timer = 0; continue; }
            if (is_hero(a) || a->role == R_ENEMY) init_actor(a, d, def->x + k * def->sx, def->y + k * def->sy);
        }
    }
    for (int i = 0; i < SHOTS; i++) shots[i].on = 0;
}

/* ---- the camera ------------------------------------------------------------- */
/* Shows the part of the map that starts at line cam between top and bottom. */
static void draw_map(void)
{
    if (pf_off) return;
    if (SIDEWAYS) {
        pf_view40(sc->pf40, sc->pf_bytes, sc->pf_rows, sc->pf_row_height, sc->pf_y, cam >> 2);
        return;
    }
    if (!A26_VSCROLL) return;
    int h = 1 << rh_shift, r = cam >> rh_shift, y = sc->top - (cam & (h - 1));
    for (; y < sc->bottom && r < sc->pf_rows; r++, y += h) {
        int y0 = y < sc->top ? sc->top : y, y1 = y + h > sc->bottom ? sc->bottom : y + h;
        if (sc->pf40) pf_rows40(y0, y1 - y0, sc->pf40 + r * 5);
        else pf_rows(y0, y1 - y0, sc->pf[r]);
    }
}

/* Moves the camera; the 40-column playfield has a row every two lines. */
static int camera_to(int line)
{
    int was = cam;
    cam_line = (int16_t)clampi(line, 0, cam_max);
    if (SIDEWAYS) {                     /* a column at a time, with everything on it */
        cam = hoff = (int16_t)(cam_line & ~3);
        if (cam != was) draw_map();
        return cam - was;
    }
    if (!A26_VSCROLL) return 0;
    cam = (int16_t)(sc->pf40 ? cam_line & ~1 : cam_line);
    voff = (int16_t)(cam - sc->top);
    if (cam != was) draw_map();
    return cam - was;
}

/* Sideways, the camera goes with whoever is further; the other one, when it is
 * left out of the screen, comes back beside the first. */
static void follow_side(void)
{
    a26_actor *a = 0, *b = 0;
    for (int p = 0; p < 2; p++)
        if (hero[p] >= 0 && live[hero[p]].alive) { if (!a) a = &live[hero[p]]; else b = &live[hero[p]]; }
    if (!a) return;
    if (b && b->x > a->x) { a26_actor *t = a; a = b; b = t; }
    int line = cam_line;
    if (a->x > line + 80) line = a->x - 80;
    else if (a->x < line + 40 && !b) line = a->x - 40;
    camera_to(line);
    if (b && b->x < cam + sc->left) { b->x = a->x; b->y = a->y; b->dy = 0; invuln[port(b)] = 60; }
}

static void follow_hero(void)
{
    if (SIDEWAYS) { follow_side(); return; }
    if (!A26_VSCROLL) return;
    int y = 0, n = 0;
    for (int p = 0; p < 2; p++)
        if (hero[p] >= 0 && live[hero[p]].alive) { y += live[hero[p]].y; n++; }
    if (!n) return;
    if (n == 2) y >>= 1;
    /* the hero moves freely in the middle third */
    int third = muldiv(view_h(), 1, 3), line = cam_line;
    if (y < line + third) line = y - third;
    else if (y > line + 2 * third) line = y - 2 * third;
    camera_to(line);
}

RARE static void scroll_init(void)
{
    wtop = sc->top;
    wbot = sc->bottom;
    wleft = sc->left;
    wright = sc->right;
    cam = cam_line = voff = hoff = 0;
    cam_sub = pf_off = 0;
    if (!SCROLL) return;
    for (rh_shift = 0; 1 << rh_shift < sc->pf_row_height; rh_shift++) {}
    if (SIDEWAYS) {
        cam_max = (int16_t)((sc->pf_bytes << 5) - 160);
        wright = (int16_t)(sc->right + cam_max);
        cam = -1;
        camera_to(0);
        return;
    }
    wtop = 0;
    wbot = (int16_t)(sc->pf_rows << rh_shift);
    cam_max = (int16_t)(wbot > view_h() ? wbot - view_h() : 0);
    cam = -1;
    camera_to(SCROLL == SCROLL_UP ? cam_max : 0);
}

RARE static void load(int id)
{
    static uint8_t colored;
    if (!colored) {                     /* once: a game may choose others with missile_color() */
        colored = 1;
        missile_color(0, 0x1E);
        missile_color(1, 0x0E);
    }
    sc_id = (int8_t)id;
    sc = a26_scenes[id];
    if (sc->players == PLAYERS_VERSUS) two = 1;
    set_background(sc->bg);
    set_pf_color(sc->pf_color);
    pf_mode(sc->pf_mode, 0);
    pf0_set(sc->pf0);
    pf_clear();
    if (sc->pf && !SCROLL) pf_load(sc->pf, sc->pf_rows, sc->pf_row_height, sc->pf_y);
    if (sc->pf40 && !SCROLL) pf_load40(sc->pf40, sc->pf_rows, sc->pf_row_height, sc->pf_y);
    quiet = 1;
    seconds = sc->time;
    frame60 = 0;
    message_time = 0;
    rule_done = 0;
    for (int i = 0; i < sc->nrules && i < A26_MAX_RULES; i++) rule_wait[i] = sc->rules[i].n;
    scroll_init();
    if (A26_BALL) count_bricks();
    place_all();
    if (SCROLL && !AUTO_SCROLL) follow_hero();
}

static void table_open(void);
static uint32_t top_score(void) { return VERSUS && score[1] > score[0] ? score[1] : score[0]; }

/* ---- public ------------------------------------------------------------------ */
RARE void scene_start(int id)
{
    static int tested;
    if (!a26_scenes[0]) return;
    if (!tested) {
        int t = *(const volatile int *)&a26_test_scene;
        tested = 1;
        if (t >= 0) { score[0] = score[1] = 0; two = a26_scenes[t]->players != PLAYERS_ONE; lives = a26_scenes[t]->lives ? a26_scenes[t]->lives : 3; scene_play(t); return; }
    }
    two = a26_scenes[id]->players == PLAYERS_VERSUS;
    load(id);
    score[0] = score[1] = 0;
    lives = sc->lives ? sc->lives : 3;
    sc_state = SC_TITLE;
    sc_timer = 0;
    table_open();
    music_stop();
}

RARE void scene_play(int id)
{
    load(id);
    sc_state = SC_PLAY;
    /* a score passed in an earlier scene does not count again */
    for (int i = 0; i < sc->nrules && i < A26_MAX_RULES; i++)
        if (sc->rules[i].when == WHEN_SCORE && top_score() >= sc->rules[i].n) rule_done |= (uint16_t)(1 << i);
    invuln[0] = invuln[1] = 60;
    cur = 0;
    if (sc->music >= 0) music_play(sc->music);
    sound(SND_START);
    if (!event(EV_START, hero[0] >= 0 ? &live[hero[0]] : 0, 0)) run_rules(WHEN_START, 0);
}

int scene_now(void) { return sc_id; }
uint32_t scene_score(void) { return score[0]; }
uint32_t scene_score_of(int player) { return score[player & 1]; }
void scene_add_score(int points) { score[0] += (uint32_t)points; }
int scene_players(void) { return two ? 2 : 1; }
int scene_camera(void) { return cam; }
int scene_lives(void) { return lives; }
void scene_set_lives(int n) { lives = n; }
int scene_time(void) { return seconds; }
int actor_count(void) { return nact; }
a26_actor *actor_get(int i) { return (unsigned)i < (unsigned)nact ? &live[i] : 0; }

a26_actor *actor_of(int def)
{
    for (int i = 0; i < nact; i++) if (live[i].def == def && live[i].alive) return &live[i];
    return 0;
}

a26_actor *actor_spawn(int def, int x, int y)
{
    if (!sc || def >= sc->nactors) return 0;
    for (int i = 0; i < nact; i++)
        if (!live[i].alive) { init_actor(&live[i], def, x, y); return &live[i]; }
    if (nact >= A26_MAX_ACTORS) return 0;
    init_actor(&live[nact], def, x, y);
    return &live[nact++];
}

void actor_kill(a26_actor *a) { if (a) a->alive = 0; }

RARE void scene_win(void)
{
    if (sc_state != SC_PLAY) return;
    if (event(EV_WIN, 0, 0)) return;
    sound(SND_WIN);
    music_stop();
    sc_state = SC_WON;
    sc_timer = 90;
}

RARE void scene_lose(void)
{
    if (sc_state != SC_PLAY) return;
    if (event(EV_DIE, hero[cur] >= 0 ? &live[hero[cur]] : 0, 0)) return;
    run_rules(WHEN_DIE, 0);
    if (changed()) return;
    sound(SND_DIE);
    if (VERSUS) {
        /* no lives: the rival gets the points and the game goes on */
        a26_actor *h = &live[hero[cur]];
        const a26_actor_def *d = def_of(h);
        score[!cur] += d->points ? d->points : 1;
        init_actor(h, h->def, d->x, d->y);
        if (AUTO_SCROLL) restart_here(h, d);
        invuln[cur] = 90;
        return;
    }
    sc_state = SC_DYING;
    sc_timer = 60;
}

/* ---- rules --------------------------------------------------------------- */
static int alive_of(int def)
{
    int n = 0;
    for (int i = 0; i < nact; i++) n += live[i].alive && live[i].def == def;
    return n;
}

RARE static void do_rule(const a26_rule *r, a26_actor *who)
{
    int v = r->value;
    switch (r->act) {
    case DO_SCORE: {
        uint32_t *s = score_of(cur);
        *s = v < 0 && *s < (uint32_t)-v ? 0 : *s + (uint32_t)v;
        return;
    }
    case DO_LIVES: lives = clampi(lives + v, 1, 9); return;
    case DO_TIME: seconds = clampi(seconds + v, 1, 999); return;
    case DO_WIN: scene_win(); return;
    case DO_LOSE: if (!invuln[cur]) scene_lose(); return;
    case DO_GOTO: scene_play(v); return;
    case DO_SPAWN: {
        const a26_actor_def *d = &sc->actors[r->target];
        a26_actor *a = actor_spawn(r->target, d->x, d->y);
        if (a && v) place_random(a);
        return;
    }
    case DO_SOUND: sfx_play(v); return;
    case DO_SAY: speak(v); return;
    case DO_MUSIC: if (v < 0) music_stop(); else music_play(v); return;
    case DO_BACKGROUND: set_background((uint8_t)v); return;
    case DO_WALLS: if (v < 0) { pf_clear(); pf_off = 1; } else set_pf_color((uint8_t)v); return;
    case DO_MESSAGE: message = r->text; message_time = 90; return;
    default: break;
    }
    /* these act on every actor of the target; destroying the kind that
     * fired the rule takes only that one */
    for (int i = 0; i < nact; i++) {
        a26_actor *a = &live[i];
        if (!a->alive || a->def != r->target) continue;
        if (r->act == DO_DESTROY && who && who->def == a->def && who != a) continue;
        switch (r->act) {
        case DO_DESTROY: if (!is_hero(a)) a->alive = 0; break;
        case DO_SPEED: {
            int s = clampi(a->speed + v, 1, 8);
            a->speed = (uint8_t)s;
            if (a->behavior != B_PLATFORM) { a->dx = (int8_t)(sgn(a->dx) * s); a->dy = (int8_t)(sgn(a->dy) * s); }
            break;
        }
        case DO_MOVE: set_behavior(a, v); break;
        case DO_SPRITE: a->sprite = (uint8_t)v; a->frame = 0; a->h = a26_sprites[v]->height; break;
        default: break;
        }
    }
}

/* Runs the rules for something that just happened to who (or to nobody). */
static void run_rules(int when, a26_actor *who)
{
    const a26_scene *s = sc;
    for (int i = 0; i < s->nrules && i < A26_MAX_RULES; i++) {
        const a26_rule *r = &s->rules[i];
        if (r->when != when || (who && r->who != 0xFF && r->who != who->def)) continue;
        do_rule(r, who);
        if (when == WHEN_START ? sc != s : changed()) return;
    }
}

/* Rules that depend on a value: checked every frame; second: once a second. */
static void watch_rules(int second)
{
    const a26_scene *s = sc;
    for (int i = 0; i < s->nrules && i < A26_MAX_RULES; i++) {
        const a26_rule *r = &s->rules[i];
        int hit = 0, once = 1 << i;
        switch (r->when) {
        case WHEN_EVERY:
            if (second && --rule_wait[i] == 0) { rule_wait[i] = r->n ? r->n : 1; hit = 1; }
            break;
        case WHEN_SCORE: hit = !(rule_done & once) && top_score() >= r->n; break;
        case WHEN_TIME_LEFT: hit = second && seconds == r->n; break;
        case WHEN_LEFT: hit = !(rule_done & once) && alive_of(r->who) <= r->n; break;
        default: break;
        }
        if (!hit) continue;
        if (r->when != WHEN_EVERY) rule_done |= (uint16_t)once;
        do_rule(r, 0);
        if (changed()) return;
    }
}

/* ---- movement ------------------------------------------------------------------ */
/* Lines an actor may use: a hero stays on screen when the camera is not
 * its own, everything else has the whole map. */
static int on_view(const a26_actor *a) { return SCROLL && is_hero(a) && (AUTO_SCROLL || two); }
static int lowest(const a26_actor *a) { return on_view(a) && !SIDEWAYS ? cam : wtop; }
static int highest(const a26_actor *a) { return on_view(a) && !SIDEWAYS ? cam + view_h() : wbot; }
/* and the pixels, from side to side */
static int leftmost(const a26_actor *a) { return !A26_SIDE ? sc->left : SIDEWAYS && on_view(a) ? sc->left + cam : wleft; }
static int rightmost(const a26_actor *a) { return !A26_SIDE ? sc->right : SIDEWAYS && on_view(a) ? sc->right + cam : wright; }

static void try_move(a26_actor *a, int dx, int dy, int bounce)
{
    int nx = clampi(a->x + dx, leftmost(a), rightmost(a) - a->w);
    int ny = clampi(a->y + dy, lowest(a), highest(a) - a->h);
    if (nx != a->x + dx && bounce) a->dx = (int8_t)-a->dx;
    if (ny != a->y + dy && bounce) a->dy = (int8_t)-a->dy;
    if (nx != a->x && blocked_x(a, nx)) { if (bounce) a->dx = (int8_t)-a->dx; nx = a->x; }
    a->x = (int16_t)nx;
    if (ny != a->y && blocked_y(a, ny)) { if (bounce) a->dy = (int8_t)-a->dy; ny = a->y; }
    a->y = (int16_t)ny;
}

/* Run and jump: left/right, jump with up (or with fire when it does not
 * shoot). dy is the vertical speed in quarters of a pixel, timer the
 * fraction. Ledges are solid from above only, so the hero jumps up through
 * them; the floor of the arena is solid too. */
#define JUMP_SPEED 17                   /* 17 * 17 / 8 = 36 lines high */

static int on_ground(const a26_actor *a)
{
    int fy = a->y + a->h;
    if (fy >= (AUTO_SCROLL ? wbot : highest(a))) return !sc->pits;
    int x0 = a->x + 1, x1 = a->x + a->w - 2;
    return (solid(x0, fy) && !solid(x0, fy - 1)) || (solid(x1, fy) && !solid(x1, fy - 1));
}

static void platform_move(a26_actor *a, int s, int shoots)
{
    int p = port(a), dx = (joy_right(p) - joy_left(p)) * s;
    if (dx) {
        a->dx = (int8_t)sgn(dx);
        a->x = (int16_t)clampi(a->x + dx, leftmost(a), rightmost(a) - a->w);
    }
    if (a->dy >= 0 && on_ground(a)) {
        a->dy = 0;
        a->timer = 0;
        if (joy_up(p) || (!shoots && fire_pressed(p))) a->dy = -JUMP_SPEED;
    } else if (a->dy < 14)
        a->dy++;
    int q = a->timer + a->dy, step = q >> 2;
    a->timer = (uint8_t)(q & 3);
    for (; step > 0 && !on_ground(a); step--) a->y++;
    if (sc->pits && a->y + a->h >= wbot) {                      /* into a pit */
        a->y = (int16_t)(wbot - a->h);
        if (invuln[p]) { a->dy = -JUMP_SPEED; return; }
        cur = (uint8_t)p;
        scene_lose();
        return;
    }
    if (step < 0) {
        a->y = (int16_t)(a->y + step);
        if (a->y < lowest(a)) { a->y = (int16_t)lowest(a); a->dy = 0; }
    }
}

/* The formation: every actor with B_MARCH steps sideways together, turns
 * at the edges and comes down; fewer of them, faster. */
static void march(void)
{
    int n = 0, lo = 0x7FFF, hi = 0, low = 0, s = 1;
    if (march_timer) { march_timer--; return; }
    for (int i = 0; i < nact; i++) {
        const a26_actor *a = &live[i];
        if (!a->alive || a->behavior != B_MARCH) continue;
        n++;
        if (a->x < lo) lo = a->x;
        if (a->x + a->w > hi) hi = a->x + a->w;
        if (a->y + a->h > low) low = a->y + a->h;
        s = a->speed;
    }
    if (!n) { march_timer = 30; return; }        /* nobody marches: look again later */
    march_timer = (uint8_t)clampi((n >> 1) + 2 - s, 0, 12);
    int dx = march_dx * (1 + (s > 2)), dy = 0;
    if (lo + dx < wleft || hi + dx > wright) { march_dx = (int8_t)-march_dx; dx = 0; dy = 4; }
    march_drop ^= 1;                    /* walking frame */
    int walker = -1, walks = 0;
    for (int i = 0; i < nact; i++) {
        a26_actor *a = &live[i];
        if (!a->alive || a->behavior != B_MARCH) continue;
        a->x = (int16_t)(a->x + dx);
        a->y = (int16_t)(a->y + dy);
        if (a->sprite != walker) { walker = a->sprite; walks = a26_sprites[walker]->frames > 1; }
        if (walks) a->frame = march_drop;
    }
    if (hero[0] >= 0 && low + dy > live[hero[0]].y) { cur = 0; scene_lose(); }      /* they landed */
}

static void move(a26_actor *a)
{
    const a26_actor_def *d = def_of(a);
    int s = a->speed, p = port(a);
    switch (a->behavior) {
    case B_PLAYER: case B_PLAYER_H: case B_PLAYER_V: {
        int dx = 0, dy = 0;
        if (a->behavior != B_PLAYER_V) dx = (joy_right(p) - joy_left(p)) * s;
        if (a->behavior != B_PLAYER_H) dy = (joy_down(p) - joy_up(p)) * s;
        if (dx || dy) { a->dx = (int8_t)sgn(dx); a->dy = (int8_t)sgn(dy); }
        try_move(a, dx, 0, 0);
        try_move(a, 0, dy, 0);
        break;
    }
    case B_PADDLE:
        a->x = (int16_t)(HOFF + sc->right - a->w - muldiv(paddle(p), sc->right - sc->left - a->w, A26_ROWS - 1));
        break;
    case B_PADDLE_V:
        if (!A26_BALL) break;
        a->y = (int16_t)(sc->bottom - a->h - muldiv(paddle(p), view_h() - a->h, A26_ROWS - 1));
        break;
    case B_BALL:
        if (A26_BALL) ball_move(a);
        break;
    case B_FOLLOW_BALL: {
        const a26_actor *b = A26_BALL ? the_ball() : 0;
        if (!b || (a->x < 80 ? b->dx > 0 : b->dx < 0) || !(rand8() & 3)) break;
        int off = b->y + (b->h >> 1) - (a->y + (a->h >> 1));
        if (off > 3) try_move(a, 0, s, 0); else if (off < -3) try_move(a, 0, -s, 0);
        break;
    }
    case B_PATROL_H: {
        /* on a ledge: turn where it ends */
        int fy = a->y + a->h, front = a->dx > 0 ? a->x + a->w : a->x - 1;
        if ((d->flags & ACTOR_WALLS) && solid(a->x + (a->w >> 1), fy) && !solid(front, fy)) a->dx = (int8_t)-a->dx;
        try_move(a, a->dx, 0, 1);
        break;
    }
    case B_PATROL_V: case B_BOUNCE:
        try_move(a, a->dx, a->dy, 1);
        break;
    case B_CHASE:
        if (a->timer++ & 1) {
            const a26_actor *h = nearest_hero(a);
            if (!h) break;
            int ddx = h->x - a->x, ddy = h->y - a->y;
            int ax = ddx < 0 ? -ddx : ddx, ay = ddy < 0 ? -ddy : ddy;
            int ox = a->x, oy = a->y;
            if (ax > ay) try_move(a, sgn(ddx) * s, 0, 0); else try_move(a, 0, sgn(ddy) * s, 0);
            if (a->x == ox && a->y == oy) {        /* blocked: try the other axis */
                if (ax > ay) try_move(a, 0, sgn(ddy) * s, 0); else try_move(a, sgn(ddx) * s, 0, 0);
            }
        }
        break;
    case B_RANDOM: {
        static const int8_t dirs[8][2] = { {1,0},{1,1},{0,1},{-1,1},{-1,0},{-1,-1},{0,-1},{1,-1} };
        if (!(a->timer++ & 31)) { int k = rand8() & 7; a->dx = (int8_t)(dirs[k][0] * s); a->dy = (int8_t)(dirs[k][1] * s); }
        try_move(a, a->dx, a->dy, 1);
        break;
    }
    case B_PLATFORM:
        platform_move(a, s, d->shoot != 0);
        break;
    case B_FALL:
        a->y = (int16_t)(a->y + a->dy);
        if (a->y > sc->bottom + VOFF - a->h) {
            if (d->flags & ACTOR_RESPAWN) place_random(a);
            else a->alive = 0;
        }
        break;
    default:
        break;
    }
    if (d->flags & ACTOR_ANIMATE) {
        const a26_gfx *g = a26_sprites[a->sprite];
        if (g->frames > 1 && !(state_frames() & 7) && ++a->frame >= g->frames) a->frame = 0;
    }
}

/* ---- shots ------------------------------------------------------------------- */
RARE static void shoot(int slot, const a26_actor *from, int kind)
{
    shot_t *s = &shots[slot];
    if (s->on) return;
    s->on = 1;
    s->x = (int16_t)(from->x + (from->w >> 1));
    s->y = (int16_t)(from->y + (from->h >> 1));
    s->dx = 0;
    s->dy = 0;
    switch (kind) {
    case SHOT_UP: s->dy = -4; s->y = from->y; break;
    case SHOT_DOWN: s->dy = 4; s->y = (int16_t)(from->y + from->h); break;
    case SHOT_RIGHT: s->dx = 4; s->x = (int16_t)(from->x + from->w); break;
    case SHOT_LEFT: s->dx = -4; s->x = from->x; break;
    case SHOT_FACING:
        s->dx = (int8_t)(from->dx * 4);
        s->dy = (int8_t)(from->dy * 4);
        if (!s->dx && !s->dy) s->dy = -4;
        break;
    case SHOT_AIMED:
        {
            const a26_actor *h = nearest_hero(from);
            if (h) { s->dx = (int8_t)(sgn(h->x - from->x) * 2); s->dy = (int8_t)(sgn(h->y - from->y) * 2); }
        }
        if (!s->dx && !s->dy) s->dy = 2;
        break;
    }
}

static void move_shots(void)
{
    int top = sc->top + VOFF, bottom = sc->bottom + VOFF;
    for (int i = 0; i < SHOTS; i++) {
        shot_t *s = &shots[i];
        if (!s->on) continue;
        s->x = (int16_t)(s->x + s->dx);
        s->y = (int16_t)(s->y + s->dy);
        if (s->x < sc->left + HOFF || s->x > sc->right + HOFF || s->y < top || s->y > bottom || solid(s->x, s->y)) s->on = 0;
    }
}

/* Actors far from the screen wait for it (heroes never are). */
static int16_t awake_top, awake_bottom, awake_left, awake_right;
static void wake(void)
{
    awake_left = (int16_t)(SIDEWAYS ? cam - 24 : -0x7000);
    awake_right = (int16_t)(SIDEWAYS ? cam + 176 : 0x7000);
    if (SIDEWAYS) { awake_top = -0x7000; awake_bottom = 0x7000; return; }
    awake_top = (int16_t)(SCROLL ? cam - 24 : -0x7000);
    awake_bottom = (int16_t)(SCROLL ? cam + view_h() + 8 : 0x7000);
}
static inline int asleep(const a26_actor *a) { return a->y < awake_top || a->y > awake_bottom || (A26_SIDE && (a->x < awake_left || a->x > awake_right)); }

/* ---- touches ----------------------------------------------------------------- */
static inline int shot_hits(int k, const a26_actor *a)
{
    return shots[k].on && shots[k].y < a->y + a->h && shots[k].y + 4 > a->y && collide(shots[k].x, shots[k].y, 1, 4, a->x, a->y, a->w, a->h);
}

/* Player p (h) against actor a; returns 1 when the scene changed. */
static int touch(int p, a26_actor *h, a26_actor *a)
{
    uint8_t bit = (uint8_t)(1 << p);
    if (!collide(h->x, h->y, h->w, h->h, a->x, a->y, a->w, a->h)) { a->touching &= (uint8_t)~bit; return 0; }
    cur = (uint8_t)p;
    if (event(EV_TOUCH, h, a)) return changed();
    if (!(a->touching & bit)) {
        a->touching |= bit;
        run_rules(WHEN_TOUCH, a);
        if (changed()) return 1;
        if (!a->alive) { if (a->role == R_ITEM) sound(SND_PICKUP); return 0; }
    }
    switch (a->role) {
    case R_ENEMY:
        if (!invuln[p]) scene_lose();
        break;
    case R_ITEM:
        if (!event(EV_PICKUP, h, a)) {
            *score_of(p) += def_of(a)->points;
            sound(SND_PICKUP);
            if (def_of(a)->flags & ACTOR_RESPAWN) place_random(a); else a->alive = 0;
        }
        break;
    case R_GOAL:
        if (!event(EV_GOAL, h, a)) scene_win();
        break;
    default:
        break;
    }
    return changed();
}

static void touches(void)
{
    a26_actor *h[2];
    for (int p = 0; p < 2; p++) h[p] = hero[p] >= 0 && live[hero[p]].alive ? &live[hero[p]] : 0;
    for (int i = 0; i < nact; i++) {
        a26_actor *a = &live[i];
        if (!a->alive || asleep(a) || is_hero(a)) continue;
        if (a->role == R_ENEMY && (shots[0].on || shots[4].on)) {
            int k = shot_hits(0, a) ? 0 : shot_hits(4, a) ? 4 : -1;
            if (k >= 0) {
                shots[k].on = 0;
                cur = k == 4;
                if (a->hits > 1) { a->hits--; sound(SND_HIT); continue; }
                if (!event(EV_HIT, a, h[cur])) {
                    *score_of(cur) += def_of(a)->points;
                    run_rules(WHEN_SHOT, a);
                    if (changed()) return;
                    sound(SND_HIT);
                    if (def_of(a)->flags & ACTOR_RESPAWN) place_random(a); else a->alive = 0;
                }
                continue;
            }
        }
        for (int p = 0; p < 2; p++) {
            if (!h[p] || !a->alive) continue;
            if (!a->touching && (a->y >= h[p]->y + h[p]->h || a->y + a->h <= h[p]->y)) continue;     /* most of them */
            if (touch(p, h[p], a)) return;
        }
    }
    int flying = 0;
    for (int k = 0; k < SHOTS; k++) flying |= shots[k].on;
    for (int p = 0; flying && p < 2; p++) {
        if (!h[p] || invuln[p]) continue;
        cur = (uint8_t)p;
        int hit = 0;
        for (int k = 1; k < 4; k++) if (shot_hits(k, h[p])) { shots[k].on = 0; hit = 1; }
        int other = p ? 0 : 4;
        if (VERSUS && shot_hits(other, h[p])) { shots[other].on = 0; hit = 1; }
        if (hit) { scene_lose(); if (changed()) return; }
    }
}

static void rules(void)
{
    int items = 0, enemies = 0;
    for (int i = 0; i < nact && (sc->win == WIN_COLLECT_ALL || sc->win == WIN_DESTROY_ALL); i++) {
        if (!live[i].alive) continue;
        items += live[i].role == R_ITEM;
        enemies += live[i].role == R_ENEMY;
    }
    int second = 0;
    if (++frame60 >= (A26_PAL ? 50 : 60)) { frame60 = 0; second = 1; }
    watch_rules(second);
    if (changed()) return;
    if (sc->time && second) {
        if (seconds > 0 && --seconds == 0) {
            if (sc->win == WIN_TIME) { scene_win(); return; }
            if (VERSUS) { scene_win(); return; }
            seconds = sc->time;
            scene_lose();
            return;
        }
    }
    switch (sc->win) {
    case WIN_COLLECT_ALL: if (!items) scene_win(); break;
    case WIN_DESTROY_ALL: if (!enemies) scene_win(); break;
    case WIN_SCORE: if (top_score() >= sc->win_score) scene_win(); break;
    case WIN_BRICKS: if (sc->bricks && bricks_left <= 0) scene_win(); break;
    case WIN_END: if (cam == (SCROLL == SCROLL_UP ? 0 : cam_max)) scene_win(); break;
    default: break;
    }
}

/* ---- scrolling -------------------------------------------------------------- */
/* The same to the right, a column at a time. */
static void auto_side(int step)
{
    int d = step ? camera_to(cam_line + step) : 0;
    for (int p = 0; p < 2; p++) {
        if (hero[p] < 0 || !live[hero[p]].alive) continue;
        a26_actor *a = &live[hero[p]];
        if (d && !blocked_x(a, a->x + d)) a->x = (int16_t)(a->x + d);
        else for (int n = d; n && !blocked_x(a, a->x + 1); n--) a->x++;
        if (a->x < cam + sc->left) {                            /* a wall held it */
            cur = (uint8_t)p;
            if (!invuln[p]) { scene_lose(); if (changed()) return; }
            restart_here(a, def_of(a));
        }
    }
    if (!d) return;
    for (int i = 0; i < nact; i++) {
        a26_actor *a = &live[i];
        if (a->alive && !is_hero(a) && a->x + a->w < cam) a->alive = 0;
    }
}

/* The camera moves by itself: heroes go along, and the one that a wall
 * pushes out of the screen (or that falls behind) loses a life. What was
 * left behind is gone. */
static void auto_scroll(void)
{
    cam_sub = (uint8_t)(cam_sub + sc->scroll_speed);
    int step = cam_sub >> 4;
    cam_sub &= 15;
    if (SIDEWAYS) { auto_side(step); return; }
    if (!A26_VSCROLL) return;
    int up = SCROLL == SCROLL_UP;
    if (sc->loop && (up ? cam_line - step < 0 : cam_line + step > cam_max)) {
        /* the end is like the beginning: everything goes there at once */
        int by = up ? cam_max : -cam_max;
        for (int i = 0; i < nact; i++) live[i].y = (int16_t)(live[i].y + by);
        for (int i = 0; i < SHOTS; i++) shots[i].y = (int16_t)(shots[i].y + by);
        camera_to(cam_line + by);
    }
    int d = step ? camera_to(cam_line + (up ? -step : step)) : 0;
    int end = cam + view_h();
    for (int p = 0; p < 2; p++) {
        if (hero[p] < 0 || !live[hero[p]].alive) continue;
        a26_actor *a = &live[hero[p]];
        if (a->behavior != B_PLATFORM)
            for (int n = d < 0 ? -d : d; n && !blocked_y(a, a->y + sgn(d)); n--) a->y = (int16_t)(a->y + sgn(d));
        if (a->y + a->h > end || a->y < cam) {
            cur = (uint8_t)p;
            if (!invuln[p]) { scene_lose(); if (changed()) return; }
            restart_here(a, def_of(a));
        }
    }
    if (!d) return;
    for (int i = 0; i < nact; i++) {
        a26_actor *a = &live[i];
        if (a->alive && !is_hero(a) && (up ? a->y > end : a->y + a->h < cam)) a->alive = 0;
    }
}

/* ---- drawing ----------------------------------------------------------------- */
/* A row of equal actors 16, 32 or 64 pixels apart is drawn as copies of one
 * sprite (NUSIZ): twelve enemies in two rows take four sprites, without
 * flicker. Marks the actors covered and returns the NUSIZ value. */
static int copies(int i, uint32_t *drawn)
{
    const a26_actor *a = &live[i];
    int at[3] = { -1, -1, -1 };         /* +16, +32, +64 */
    for (int j = i + 1; j < nact; j++) {
        const a26_actor *b = &live[j];
        if (b->y != a->y || b->sprite != a->sprite || !b->alive || b->frame != a->frame || (*drawn >> j & 1) || is_hero(b)) continue;
        if (b->def != a->def && def_of(b)->color != def_of(a)->color) continue;
        int d = b->x - a->x;
        if (d == 16) at[0] = j; else if (d == 32) at[1] = j; else if (d == 64) at[2] = j;
    }
    int n = at[0] >= 0 && at[1] >= 0 ? 3 : at[1] >= 0 && at[2] >= 0 ? 6 : at[0] >= 0 ? 1 : at[1] >= 0 ? 2 : at[2] >= 0 ? 4 : 0;
    if (n == 1 || n == 3) *drawn |= 1u << at[0];
    if (n == 2 || n == 3 || n == 6) *drawn |= 1u << at[1];
    if (n == 4 || n == 6) *drawn |= 1u << at[2];
    return n;
}

/* The part of a sprite between lines top and bottom of the screen: a
 * shorter picture that starts further down. */
static a26_gfx *clip(a26_gfx *c, const a26_gfx *g, int frame, int *y)
{
    int h = g->height, skip = *y < sc->top ? sc->top - *y : 0, off = 0;
    for (; frame > 0; frame--) off += h;
    int n = h - skip;
    if (*y + h > sc->bottom) n -= *y + h - sc->bottom;
    if (n < 1) return 0;
    *c = *g;
    c->height = (uint8_t)n;
    c->frames = 1;
    c->gfx = g->gfx + off + skip;
    c->colors = g->colors + (g->color_frames > 1 ? off : 0) + skip;
    c->color_frames = 1;
    *y += skip;
    return c;
}

#if !A26_MISSILES
static const uint8_t dash_rows[2] = { 0xE0, 0xE0 }, dash_colors[2] = { 0x0E, 0x0E };
static const a26_gfx dash = { 2, 1, 0, 3, dash_rows, dash_colors, 1 };
#endif

static void draw_actors(int blink_hero)
{
    if (quiet) return;
    wake();
    uint32_t drawn = 0;
    int nclip = 0;
    for (int i = 0; i < nact; i++) {
        a26_actor *a = &live[i];
        if (!a->alive || asleep(a) || (drawn >> i & 1)) continue;
        if (is_hero(a) && blink_hero && (sc_state == SC_DYING || invuln[port(a)]) && (state_frames() & 4)) continue;
        const a26_gfx *g = a26_sprites[a->sprite];
        int y = a->y - VOFF, x = a->x - HOFF, whole = 1, hnd;
        if (SIDEWAYS && (unsigned)x > 159) continue;    /* what passes the right edge is under the bar of the left one */
        if (SCROLL && (y < sc->top || y + g->height > sc->bottom)) {
            if (y + g->height <= sc->top || y >= sc->bottom || nclip == A26_CLIPS) continue;
            const a26_gfx *part = clip(&clips[nclip], g, a->frame, &y);
            if (!part) continue;
            nclip++;
            whole = 0;
            hnd = sprite_draw_gfx(part, x, y, 0);
        } else
            hnd = sprite_draw(a->sprite, x, y, a->frame);
        if (hnd < 0) continue;
        if (whole && !SIDEWAYS && !is_hero(a) && !g->nusiz) {      /* on the way to an edge copies would appear on the other one */
            int nusiz = copies(i, &drawn);
            if (nusiz) sprite_nusiz(hnd, (uint8_t)nusiz);
        }
        if (def_of(a)->color) sprite_color(hnd, def_of(a)->color);
        if (a->dx < 0 && (a->behavior == B_PLAYER || a->behavior == B_PLAYER_H || a->behavior == B_CHASE || a->behavior == B_PLATFORM || a->behavior == B_PATROL_H)) sprite_flip(hnd, 1);
    }
    for (int i = 0; i < SHOTS; i++) {
        if (!shots[i].on) continue;
#if A26_MISSILES
        missile_draw(i ? 1 : 0, shots[i].x - HOFF, shots[i].y - VOFF, 4);
#else
        int hnd = sprite_draw_gfx(&dash, shots[i].x - HOFF, shots[i].y - VOFF, 0);      /* 40 columns leave no missiles */
        if (hnd >= 0) sprite_color(hnd, i ? 0x0E : 0x1E);
#endif
    }
}

static void digits(char *out, uint32_t v, int n)
{
    static const uint32_t pow10[] = { 100000, 10000, 1000, 100, 10, 1 };
    for (int k = 6 - n; k < 6; k++) {
        char c = '0';
        while (v >= pow10[k]) { v -= pow10[k]; c++; }
        *out++ = c;
    }
    *out = 0;
}

static void hud(void)
{
    char buf[8];
    if (!sc->hud || quiet) return;
    if (VERSUS) {
        /* player 1 on the left, player 2 on the right; the time below */
        digits(buf, score[0] > 99 ? 99 : score[0], 2);
        buf[2] = buf[3] = ' ';
        digits(buf + 4, score[1] > 99 ? 99 : score[1], 2);
        if (sc->time) {
            char t[8] = "  ";
            digits(t + 2, (uint32_t)(seconds > 99 ? 99 : seconds), 2);
            text48_draw(A26_ROWS - 11, t, 0x0A, 1);
        }
    } else if (sc->time) {
        /* lives, two-digit time, three-digit score would not fit: time and score */
        digits(buf, (uint32_t)seconds, 2);
        buf[2] = ' ';
        digits(buf + 3, score[0], 3);
    } else
        digits(buf, score[0], 6);
    text48_draw(1, buf, 0x0E, 1);
    if (message_time) { message_time--; text48_draw((A26_ROWS >> 1) - 5, message, 0x1E, 2); }
    if (hero[0] >= 0 && lives > 1 && !VERSUS) {
        /* lives left as copies of the hero: NUSIZ 0 = 1, 1 = 2 close, 3 = 3 close */
        static const uint8_t copies[] = { 0, 0, 1, 3 };
        int n = lives - 1 > 3 ? 3 : lives - 1;
        int hnd = sprite_draw(live[hero[0]].sprite, 8, A26_ROWS - a26_sprites[live[hero[0]].sprite]->height - 1, 0);
        if (hnd >= 0) sprite_nusiz(hnd, copies[n]);
    }
}

/* ---- best scores --------------------------------------------------------------- */
/* Five scores with three initials, kept in an AtariVox or a SaveKey when the
 * scene says "save_scores". Without one of them the table lasts until
 * the console is turned off. */
#ifdef A26_SAVES_SCORES
#define RANKS 5
typedef struct { uint8_t score[3]; char name[3]; } best_t;      /* score: low byte first */
typedef struct { uint8_t magic, sum; best_t e[RANKS]; } table_t;
#define TABLE_MAGIC 0xA5
_Static_assert(sizeof(table_t) == 32, "the table takes half a page of the EEPROM");
static table_t table;
static uint8_t table_state;             /* 0 not read, 1 reading, 2 ready, 3 to be written */
static uint8_t entry_rank, entry_pos, entry_wait;

static uint32_t entry_score(int i) { const uint8_t *b = table.e[i].score; return b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16; }

static uint8_t table_sum(void)
{
    const uint8_t *b = (const uint8_t *)table.e;
    uint8_t s = 0x5A;
    for (unsigned i = 0; i < sizeof table.e; i++) s = (uint8_t)((s << 1 | s >> 7) ^ b[i]);
    return s;
}

RARE static void table_clear(void)
{
    for (int i = 0; i < RANKS; i++)
        for (int k = 0; k < 3; k++) { table.e[i].score[k] = 0; table.e[i].name[k] = '-'; }
}

static void table_open(void)
{
    if (!table_state) { table_clear(); table_state = save_read(0, &table, sizeof table) ? 0 : 1; }
}

/* once per frame: the answer of the EEPROM, pending writes */
RARE static void table_run(void)
{
    if (save_busy()) return;
    if (table_state == 1) {
        /* nothing connected, never written or damaged: an empty table */
        if (!save_ok() || table.magic != TABLE_MAGIC || table.sum != table_sum()) table_clear();
        table_state = 2;
    } else if (table_state == 3) {
        table.magic = TABLE_MAGIC;
        table.sum = table_sum();
        if (!save_write(0, &table, sizeof table)) table_state = 2;
    }
}

static int table_ready(void) { return table_state >= 2; }

/* After the game: a place in the table opens the initials screen. */
RARE static int table_enter(void)
{
    uint32_t s = score[0];
    int i;
    if (!table_ready() || VERSUS || !s) return 0;
    if (s > 999999) s = 999999;
    for (i = 0; i < RANKS && entry_score(i) >= s; i++) {}
    if (i == RANKS) return 0;
    for (int j = RANKS - 1; j > i; j--) table.e[j] = table.e[j - 1];
    for (int k = 0; k < 3; k++) { table.e[i].score[k] = (uint8_t)(s >> (8 * k)); table.e[i].name[k] = 'A'; }
    entry_rank = (uint8_t)i;
    entry_pos = 0;
    entry_wait = 0;
    pf_clear();
    sc_state = SC_ENTRY;
    return 1;
}

RARE static void table_page(int rank)
{
    char buf[8] = "BEST  ", name[8] = "      ";
    buf[5] = (char)('1' + rank);
    for (int k = 0; k < 3; k++) name[k + 1] = table.e[rank].name[k];
    text48_draw(50, buf, 0x1E, 2);
    text48_draw(76, name, 0x0E, 2);
    digits(buf, entry_score(rank), 6);
    text48_draw(96, buf, 0x0E, 2);
}

RARE static void enter_initials(void)
{
    static const char letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ";
    char name[8] = "      ", buf[8];
    char *c = &table.e[entry_rank].name[entry_pos];
    int n = 0, count = (int)sizeof letters - 1;
    while (n < count - 1 && letters[n] != *c) n++;
    int d = (joy_down(0) || joy_right(0)) - (joy_up(0) || joy_left(0));
    if (!d) entry_wait = 0;
    else if (entry_wait) entry_wait--;
    else {
        entry_wait = 8;
        n += d;
        *c = letters[n < 0 ? count - 1 : n >= count ? 0 : n];
    }
    for (int k = 0; k < 3; k++) name[k + 1] = k == entry_pos && (state_frames() & 16) ? ' ' : table.e[entry_rank].name[k];
    text48_draw(40, "GREAT!", 0x1E, 2);
    text48_draw(70, name, 0x0E, 2);
    digits(buf, score[0], 6);
    text48_draw(96, buf, 0x0A, 2);
    if (!fire_pressed(0)) return;
    sound(SND_PICKUP);
    if (++entry_pos < 3) return;
    entry_pos = 2;
    table_state = 3;
    scene_start(a26_first_scene);
    sc_timer = TITLE_TIME;              /* shows the table first */
}

uint32_t scene_best(int rank, char *initials)
{
    int ok = table_ready() && (unsigned)rank < RANKS;
    for (int k = 0; initials && k < 3; k++) initials[k] = ok ? table.e[rank].name[k] : '-';
    if (initials) initials[3] = 0;
    return ok ? entry_score(rank) : 0;
}
#else
static void table_open(void) {}
static void table_run(void) {}
static int table_ready(void) { return 0; }
static int table_enter(void) { return 0; }
static void table_page(int rank) { (void)rank; }
static uint32_t entry_score(int i) { (void)i; return 0; }
static void enter_initials(void) {}
uint32_t scene_best(int rank, char *initials)
{
    (void)rank;
    for (int k = 0; initials && k < 3; k++) initials[k] = '-';
    if (initials) initials[3] = 0;
    return 0;
}
#endif

/* ---- the frame ----------------------------------------------------------------- */
static int start_pressed(void) { return fire_pressed(0) || switch_reset() || paddle_fire(0); }

RARE static void title(void)
{
    static uint8_t held;
    if (!quiet && sc_timer < 0x7000) sc_timer++;
    /* after a while, the best scores, one every two seconds */
    if (sc_timer >= TITLE_TIME && table_ready() && entry_score(0)) {
        int rank = (sc_timer - TITLE_TIME) >> 7;
        if (rank < 5 && entry_score(rank)) table_page(rank);
        else sc_timer = 0;
    } else {
        draw_actors(0);
        text48_draw(40, sc->title ? sc->title : "PLAY", 0x0E, 2);
        if (sc->players == PLAYERS_COOP) text48_draw(A26_ROWS - 54, two ? "2 PLAY" : "1 PLAY", 0x1E, 2);
        if (state_frames() & 32) text48_draw(SIDEWAYS ? 66 : A26_ROWS - 40, "FIRE", 0x0A, 1);    /* above the ground */
    }
    if (sc->players == PLAYERS_COOP) {
        /* SELECT, or the joystick to a side */
        int now = switch_select() || joy_left(0) || joy_right(0);
        if (now && !held) { two ^= 1; sc_timer = 0; }
        held = (uint8_t)now;
        if (fire_pressed(1)) { two = 1; scene_play(sc_id); return; }
    }
    if (start_pressed() || (VERSUS && fire_pressed(1))) scene_play(sc_id);
}

RARE static void end_of_versus(void)
{
    int w = score[1] > score[0];
    if (score[0] == score[1]) { text48_draw(60, " DRAW", 0x1E, 2); return; }
    text48_draw(50, w ? "PLAY 2" : "PLAY 1", 0x1E, 2);
    text48_draw(80, "WINS !", 0x1E, 2);
}

void scene_run(void)
{
    quiet = 0;
    if (!sc) scene_start(a26_first_scene);
    if (!sc) return;
    table_run();
    switch (sc_state) {
    case SC_TITLE:
        title();
        return;
    case SC_ENTRY:
        enter_initials();
        return;
    case SC_OVER:
        draw_actors(0);
        text48_draw(50, "GAME", 0x0E, 2);
        text48_draw(80, "OVER", 0x0E, 2);
        hud();
        if (++sc_timer > 60 && !table_enter() && start_pressed()) scene_start(a26_first_scene);
        return;
    case SC_FINISHED:                               /* the last scene was won */
        draw_actors(0);
        if (VERSUS) end_of_versus();
        else { text48_draw(50, " YOU", 0x1E, 2); text48_draw(80, " WIN!", 0x1E, 2); }
        hud();
        if (++sc_timer > 60 && !table_enter() && start_pressed()) scene_start(a26_first_scene);
        return;
    case SC_DYING:
        draw_actors(1);
        hud();
        if (--sc_timer <= 0) {
            if (--lives <= 0) {
                if (!event(EV_GAME_OVER, 0, 0)) { music_stop(); sc_state = SC_OVER; sc_timer = 0; }
            } else {
                reset_positions();
                invuln[0] = invuln[1] = 90;
                sc_state = SC_PLAY;
            }
        }
        return;
    case SC_WON:
        draw_actors(0);
        hud();
        if (--sc_timer <= 0) {
            if (sc->next >= 0) scene_play(sc->next);
            else { sc_state = SC_FINISHED; sc_timer = 0; }
        }
        return;
    case SC_PLAY:
        if (switch_reset()) { scene_start(a26_first_scene); return; }
        march();
        for (int p = 0; p <= two && !changed(); p++)
            if (fire_pressed(p)) { cur = (uint8_t)p; run_rules(WHEN_FIRE, 0); }
        if (changed()) return;
        for (int p = 0; p < 2; p++) if (invuln[p]) invuln[p]--;
        if (AUTO_SCROLL) { auto_scroll(); if (changed()) return; }
        wake();
        for (int i = 0; i < nact; i++) {
            a26_actor *a = &live[i];
            if (!a->alive || asleep(a)) continue;
            if (a->behavior != B_MARCH) move(a);
            const a26_actor_def *d = def_of(a);
            int p = port(a), slot = p ? 4 : 0;
            if (is_hero(a) && d->shoot && (fire_pressed(p) || paddle_fire(p)) && !shots[slot].on) {
                if (!event(EV_SHOOT, a, 0)) { shoot(slot, a, d->shoot); sound(SND_SHOOT); }
            } else if (a->role == R_ENEMY && d->shoot && rand8() < d->fire_rate) {
                for (int k = 1; k < 4; k++) if (!shots[k].on) { shoot(k, a, d->shoot); break; }
            }
        }
        if (SCROLL && !AUTO_SCROLL) follow_hero();
        move_shots();
        touches();
        if (!changed()) rules();
        if (!changed()) event(EV_TICK, 0, 0);
        draw_actors(1);
        hud();
        return;
    default:
        return;
    }
}
#endif /* A26_HAS_SCENES */
