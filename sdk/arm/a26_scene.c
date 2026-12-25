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

__attribute__((weak)) const int a26_test_scene = -1;      /* a26 build --scene */
__attribute__((weak)) int on_scene_event(int event, a26_actor *a, a26_actor *b)
{
    (void)event; (void)a; (void)b;
    return 0;
}

enum { SC_IDLE, SC_TITLE, SC_PLAY, SC_DYING, SC_WON, SC_OVER, SC_FINISHED };

static const a26_scene *sc;
static int sc_id = -1, sc_state, sc_timer, hero = -1, invuln;
static uint32_t score;
static int lives, seconds, frame60, nact;
static int quiet;                       /* loading takes the frame: draw from the next one */
_Static_assert(sizeof(a26_actor) * A26_MAX_ACTORS + 2 <= A26_ACTORS_SIZE, "a26_actors is too small");
#define live ((a26_actor *)(((uintptr_t)A26_DD + DD_a26_actors + 1) & ~(uintptr_t)1))

/* the block of B_MARCH actors moves as one */
static int8_t march_dx;
static uint8_t march_timer, march_drop;
/* rules: once-only bits and countdowns of WHEN_EVERY */
static uint16_t rule_done, rule_wait[A26_MAX_RULES];
static const char *message;
static uint8_t message_time;

/* shots: 0 = the hero's (missile 0), 1..3 = enemies' (missile 1) */
typedef struct { int16_t x, y; int8_t dx, dy; uint8_t on; } shot_t;
static shot_t shots[4];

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

/* walls on the edge an actor moves into: 3 tests instead of a whole box */
static int blocked_x(const a26_actor *a, int nx)
{
    if (!(def_of(a)->flags & ACTOR_WALLS)) return 0;
    int ex = nx < a->x ? nx : nx + a->w - 1;
    return pf_hit(ex, a->y) || pf_hit(ex, a->y + (a->h >> 1)) || pf_hit(ex, a->y + a->h - 1);
}

static int blocked_y(const a26_actor *a, int ny)
{
    if (!(def_of(a)->flags & ACTOR_WALLS)) return 0;
    int ey = ny < a->y ? ny : ny + a->h - 1;
    return pf_hit(a->x, ey) || pf_hit(a->x + (a->w >> 1), ey) || pf_hit(a->x + a->w - 1, ey);
}

/* random position inside the arena that is not in a wall; falling things
 * go back to the top */
static void place_random(a26_actor *a)
{
    int w = sc->right - sc->left - a->w, h = sc->bottom - sc->top - a->h;
    for (int tries = 0; tries < 8; tries++) {
        a->x = (int16_t)(sc->left + ((rand8() * (w > 0 ? w : 1)) >> 8));
        a->y = (int16_t)(sc->top + ((rand8() * (h > 0 ? h : 1)) >> 8));
        if (a->behavior == B_FALL) { a->y = sc->top; return; }
        if (!pf_hit_box(a->x, a->y, a->w, a->h)) return;
    }
}

static void set_behavior(a26_actor *a, int behavior);
static void init_actor(a26_actor *a, int def, int x, int y)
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
    default: break;
    }
}

/* (re)places every actor of the scene from its definitions */
static void place_all(void)
{
    nact = 0;
    hero = -1;
    for (int d = 0; d < sc->nactors; d++) {
        const a26_actor_def *def = &sc->actors[d];
        int n = def->count ? def->count : 1;
        for (int k = 0; k < n && nact < A26_MAX_ACTORS; k++) {
            init_actor(&live[nact], d, def->x + k * def->sx, def->y + k * def->sy);
            if (def->role == R_HERO && hero < 0) hero = nact;
            nact++;
        }
    }
    for (int i = 0; i < 4; i++) shots[i].on = 0;
    march_dx = 1;
    march_timer = march_drop = 0;
}

/* back to the start positions after losing a life: hero and enemies move
 * back, items and dead enemies stay as they are */
static void reset_positions(void)
{
    int idx = 0;
    for (int d = 0; d < sc->nactors; d++) {
        const a26_actor_def *def = &sc->actors[d];
        int n = def->count ? def->count : 1;
        for (int k = 0; k < n && idx < nact; k++, idx++) {
            a26_actor *a = &live[idx];
            if (a->def != d || !a->alive) continue;
            if (a->role == R_HERO || a->role == R_ENEMY) init_actor(a, d, def->x + k * def->sx, def->y + k * def->sy);
        }
    }
    for (int i = 0; i < 4; i++) shots[i].on = 0;
}

static void load(int id)
{
    sc_id = id;
    sc = a26_scenes[id];
    set_background(sc->bg);
    set_pf_color(sc->pf_color);
    pf_mode(sc->pf_mode, 0);
    pf0_set(sc->pf0);
    pf_clear();
    if (sc->pf) pf_load(sc->pf, sc->pf_rows, sc->pf_row_height, sc->pf_y);
    if (sc->pf40) pf_load40(sc->pf40, sc->pf_rows, sc->pf_row_height, sc->pf_y);
    quiet = 1;
    seconds = sc->time;
    frame60 = 0;
    message_time = 0;
    rule_done = 0;
    for (int i = 0; i < sc->nrules && i < A26_MAX_RULES; i++) rule_wait[i] = sc->rules[i].n;
    place_all();
}

static void run_rules(int when, a26_actor *who);

/* ---- public ------------------------------------------------------------------ */
void scene_start(int id)
{
    static int tested;
    if (!a26_scenes[0]) return;
    if (!tested) {
        int t = *(const volatile int *)&a26_test_scene;
        tested = 1;
        if (t >= 0) { score = 0; lives = a26_scenes[t]->lives ? a26_scenes[t]->lives : 3; scene_play(t); return; }
    }
    load(id);
    score = 0;
    lives = sc->lives ? sc->lives : 3;
    sc_state = SC_TITLE;
    music_stop();
}

void scene_play(int id)
{
    load(id);
    sc_state = SC_PLAY;
    /* a score passed in an earlier scene does not count again */
    for (int i = 0; i < sc->nrules && i < A26_MAX_RULES; i++)
        if (sc->rules[i].when == WHEN_SCORE && score >= sc->rules[i].n) rule_done |= (uint16_t)(1 << i);
    invuln = 60;
    if (sc->music >= 0) music_play(sc->music);
    sound(SND_START);
    if (!event(EV_START, hero >= 0 ? &live[hero] : 0, 0)) run_rules(WHEN_START, 0);
}

int scene_now(void) { return sc_id; }
uint32_t scene_score(void) { return score; }
void scene_add_score(int points) { score += (uint32_t)points; }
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

void scene_win(void)
{
    if (sc_state != SC_PLAY) return;
    if (event(EV_WIN, 0, 0)) return;
    sound(SND_WIN);
    music_stop();
    sc_state = SC_WON;
    sc_timer = 90;
}

void scene_lose(void)
{
    if (sc_state != SC_PLAY) return;
    if (event(EV_DIE, hero >= 0 ? &live[hero] : 0, 0)) return;
    run_rules(WHEN_DIE, 0);
    if (changed()) return;
    sound(SND_DIE);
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

static void do_rule(const a26_rule *r, a26_actor *who)
{
    int v = r->value;
    switch (r->act) {
    case DO_SCORE: score = v < 0 && score < (uint32_t)-v ? 0 : score + (uint32_t)v; return;
    case DO_LIVES: lives = clampi(lives + v, 1, 9); return;
    case DO_TIME: seconds = clampi(seconds + v, 1, 999); return;
    case DO_WIN: scene_win(); return;
    case DO_LOSE: if (!invuln) scene_lose(); return;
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
    case DO_WALLS: if (v < 0) pf_clear(); else set_pf_color((uint8_t)v); return;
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
        case DO_DESTROY: if (i != hero) a->alive = 0; break;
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
        case WHEN_SCORE: hit = !(rule_done & once) && score >= r->n; break;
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
static void try_move(a26_actor *a, int dx, int dy, int bounce)
{
    int nx = clampi(a->x + dx, sc->left, sc->right - a->w);
    int ny = clampi(a->y + dy, sc->top, sc->bottom - a->h);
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
    if (fy >= sc->bottom) return 1;
    int x0 = a->x + 1, x1 = a->x + a->w - 2;
    return (pf_hit(x0, fy) && !pf_hit(x0, fy - 1)) || (pf_hit(x1, fy) && !pf_hit(x1, fy - 1));
}

static void platform_move(a26_actor *a, int s, int shoots)
{
    int dx = (joy_right(0) - joy_left(0)) * s;
    if (dx) {
        a->dx = (int8_t)sgn(dx);
        a->x = (int16_t)clampi(a->x + dx, sc->left, sc->right - a->w);
    }
    if (a->dy >= 0 && on_ground(a)) {
        a->dy = 0;
        a->timer = 0;
        if (joy_up(0) || (!shoots && fire_pressed(0))) a->dy = -JUMP_SPEED;
    } else if (a->dy < 14)
        a->dy++;
    int q = a->timer + a->dy, step = q >> 2;
    a->timer = (uint8_t)(q & 3);
    for (; step > 0 && !on_ground(a); step--) a->y++;
    if (step < 0) {
        a->y = (int16_t)(a->y + step);
        if (a->y < sc->top) { a->y = sc->top; a->dy = 0; }
    }
}

/* The formation: every actor with B_MARCH steps sideways together, turns
 * at the edges and comes down; fewer of them, faster. */
static void march(void)
{
    int n = 0, lo = 255, hi = 0, low = 0, s = 1;
    for (int i = 0; i < nact; i++) {
        const a26_actor *a = &live[i];
        if (!a->alive || a->behavior != B_MARCH) continue;
        n++;
        if (a->x < lo) lo = a->x;
        if (a->x + a->w > hi) hi = a->x + a->w;
        if (a->y + a->h > low) low = a->y + a->h;
        s = a->speed;
    }
    if (!n) return;
    if (march_timer) { march_timer--; return; }
    march_timer = (uint8_t)clampi((n >> 1) + 2 - s, 0, 12);
    int dx = march_dx * (1 + (s > 2)), dy = 0;
    if (lo + dx < sc->left || hi + dx > sc->right) { march_dx = (int8_t)-march_dx; dx = 0; dy = 4; }
    march_drop ^= 1;                    /* walking frame */
    for (int i = 0; i < nact; i++) {
        a26_actor *a = &live[i];
        if (!a->alive || a->behavior != B_MARCH) continue;
        a->x = (int16_t)(a->x + dx);
        a->y = (int16_t)(a->y + dy);
        if (a26_sprites[a->sprite]->frames > 1) a->frame = march_drop;
    }
    if (hero >= 0 && low + dy > live[hero].y) scene_lose();      /* they landed */
}

static void move(a26_actor *a)
{
    const a26_actor_def *d = def_of(a);
    int s = a->speed;
    switch (a->behavior) {
    case B_PLAYER: case B_PLAYER_H: case B_PLAYER_V: {
        int dx = 0, dy = 0;
        if (a->behavior != B_PLAYER_V) dx = (joy_right(0) - joy_left(0)) * s;
        if (a->behavior != B_PLAYER_H) dy = (joy_down(0) - joy_up(0)) * s;
        if (dx || dy) { a->dx = (int8_t)sgn(dx); a->dy = (int8_t)sgn(dy); }
        try_move(a, dx, 0, 0);
        try_move(a, 0, dy, 0);
        break;
    }
    case B_PADDLE:
        a->x = (int16_t)(sc->right - a->w - muldiv(paddle(0), sc->right - sc->left - a->w, A26_ROWS - 1));
        break;
    case B_PATROL_H: {
        /* on a ledge: turn where it ends */
        int fy = a->y + a->h, front = a->dx > 0 ? a->x + a->w : a->x - 1;
        if (pf_hit(a->x + (a->w >> 1), fy) && !pf_hit(front, fy)) a->dx = (int8_t)-a->dx;
        try_move(a, a->dx, 0, 1);
        break;
    }
    case B_PATROL_V: case B_BOUNCE:
        try_move(a, a->dx, a->dy, 1);
        break;
    case B_CHASE:
        if (hero >= 0 && (a->timer++ & 1)) {
            const a26_actor *h = &live[hero];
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
        if (a->y > sc->bottom - a->h) {
            if (d->flags & ACTOR_RESPAWN) place_random(a);
            else a->alive = 0;
        }
        break;
    default:
        break;
    }
    if ((d->flags & ACTOR_ANIMATE) && a->behavior != B_MARCH) {
        const a26_gfx *g = a26_sprites[a->sprite];
        if (g->frames > 1 && !(state_frames() & 7) && ++a->frame >= g->frames) a->frame = 0;
    }
}

/* ---- shots ------------------------------------------------------------------- */
static void shoot(int slot, const a26_actor *from, int kind)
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
    case SHOT_FACING:
        s->dx = (int8_t)(from->dx * 4);
        s->dy = (int8_t)(from->dy * 4);
        if (!s->dx && !s->dy) s->dy = -4;
        break;
    case SHOT_AIMED:
        if (hero >= 0) { s->dx = (int8_t)(sgn(live[hero].x - from->x) * 2); s->dy = (int8_t)(sgn(live[hero].y - from->y) * 2); }
        if (!s->dx && !s->dy) s->dy = 2;
        break;
    }
}

static void move_shots(void)
{
    for (int i = 0; i < 4; i++) {
        shot_t *s = &shots[i];
        if (!s->on) continue;
        s->x = (int16_t)(s->x + s->dx);
        s->y = (int16_t)(s->y + s->dy);
        if (s->x < sc->left || s->x > sc->right || s->y < sc->top || s->y > sc->bottom || pf_hit(s->x, s->y)) s->on = 0;
    }
}

/* ---- touches ----------------------------------------------------------------- */
static void touches(void)
{
    a26_actor *h = hero >= 0 && live[hero].alive ? &live[hero] : 0;
    for (int i = 0; i < nact; i++) {
        a26_actor *a = &live[i];
        if (!a->alive || a == h) continue;
        if (a->role == R_ENEMY && shots[0].on && collide(shots[0].x, shots[0].y, 1, 4, a->x, a->y, a->w, a->h)) {
            shots[0].on = 0;
            if (a->hits > 1) { a->hits--; sound(SND_HIT); continue; }
            if (!event(EV_HIT, a, h)) {
                score += def_of(a)->points;
                run_rules(WHEN_SHOT, a);
                if (changed()) return;
                sound(SND_HIT);
                if (def_of(a)->flags & ACTOR_RESPAWN) place_random(a); else a->alive = 0;
            }
            continue;
        }
        if (!h || !collide(h->x, h->y, h->w, h->h, a->x, a->y, a->w, a->h)) { a->touching = 0; continue; }
        if (event(EV_TOUCH, h, a)) continue;
        if (!a->touching) {
            a->touching = 1;
            run_rules(WHEN_TOUCH, a);
            if (changed()) return;
            if (!a->alive) { if (a->role == R_ITEM) sound(SND_PICKUP); continue; }
        }
        switch (a->role) {
        case R_ENEMY:
            if (!invuln) scene_lose();
            break;
        case R_ITEM:
            if (!event(EV_PICKUP, h, a)) {
                score += def_of(a)->points;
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
    }
    for (int i = 1; h && !invuln && i < 4; i++)
        if (shots[i].on && collide(shots[i].x, shots[i].y, 1, 4, h->x, h->y, h->w, h->h)) {
            shots[i].on = 0;
            scene_lose();
        }
}

static void rules(void)
{
    int items = 0, enemies = 0;
    for (int i = 0; i < nact; i++) {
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
            seconds = sc->time;
            scene_lose();
            return;
        }
    }
    switch (sc->win) {
    case WIN_COLLECT_ALL: if (!items) scene_win(); break;
    case WIN_DESTROY_ALL: if (!enemies) scene_win(); break;
    case WIN_SCORE: if (score >= sc->win_score) scene_win(); break;
    default: break;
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
        if (!b->alive || (*drawn >> j & 1) || b->y != a->y || b->sprite != a->sprite || b->frame != a->frame || def_of(b)->color != def_of(a)->color || j == hero) continue;
        int d = b->x - a->x;
        if (d == 16) at[0] = j; else if (d == 32) at[1] = j; else if (d == 64) at[2] = j;
    }
    int n = at[0] >= 0 && at[1] >= 0 ? 3 : at[1] >= 0 && at[2] >= 0 ? 6 : at[0] >= 0 ? 1 : at[1] >= 0 ? 2 : at[2] >= 0 ? 4 : 0;
    if (n == 1 || n == 3) *drawn |= 1u << at[0];
    if (n == 2 || n == 3 || n == 6) *drawn |= 1u << at[1];
    if (n == 4 || n == 6) *drawn |= 1u << at[2];
    return n;
}

static void draw_actors(int blink_hero)
{
    if (quiet) return;
    uint32_t drawn = 0;
    for (int i = 0; i < nact; i++) {
        a26_actor *a = &live[i];
        if (!a->alive || (drawn >> i & 1)) continue;
        if (i == hero && blink_hero && (state_frames() & 4)) continue;
        int hnd = sprite_draw(a->sprite, a->x, a->y, a->frame);
        if (hnd < 0) continue;
        if (i != hero && !a26_sprites[a->sprite]->nusiz) {
            int nusiz = copies(i, &drawn);
            if (nusiz) sprite_nusiz(hnd, (uint8_t)nusiz);
        }
        if (def_of(a)->color) sprite_color(hnd, def_of(a)->color);
        if (a->dx < 0 && (a->behavior == B_PLAYER || a->behavior == B_PLAYER_H || a->behavior == B_CHASE || a->behavior == B_PLATFORM || a->behavior == B_PATROL_H)) sprite_flip(hnd, 1);
    }
    for (int i = 0; i < 4; i++)
        if (shots[i].on) missile_draw(i ? 1 : 0, shots[i].x, shots[i].y, 4);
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
    if (sc->time) {
        /* lives, two-digit time, three-digit score would not fit: time and score */
        digits(buf, (uint32_t)seconds, 2);
        buf[2] = ' ';
        digits(buf + 3, score, 3);
    } else
        digits(buf, score, 6);
    text48_draw(1, buf, 0x0E, 1);
    if (message_time) { message_time--; text48_draw((A26_ROWS >> 1) - 5, message, 0x1E, 2); }
    if (hero >= 0 && lives > 1) {
        /* lives left as copies of the hero: NUSIZ 0 = 1, 1 = 2 close, 3 = 3 close */
        static const uint8_t copies[] = { 0, 0, 1, 3 };
        int n = lives - 1 > 3 ? 3 : lives - 1;
        int hnd = sprite_draw(live[hero].sprite, 8, A26_ROWS - a26_sprites[live[hero].sprite]->height - 1, 0);
        if (hnd >= 0) sprite_nusiz(hnd, copies[n]);
    }
}

void scene_run(void)
{
    quiet = 0;
    if (!sc) scene_start(a26_first_scene);
    if (!sc) return;
    switch (sc_state) {
    case SC_TITLE:
        draw_actors(0);
        text48_draw(40, sc->title ? sc->title : "PLAY", 0x0E, 2);
        if ((state_frames() & 32)) text48_draw(A26_ROWS - 40, "FIRE", 0x0A, 1);
        if (fire_pressed(0) || switch_reset() || paddle_fire(0)) scene_play(sc_id);
        return;
    case SC_OVER:
        draw_actors(0);
        text48_draw(50, "GAME", 0x0E, 2);
        text48_draw(80, "OVER", 0x0E, 2);
        hud();
        if (++sc_timer > 60 && (fire_pressed(0) || switch_reset() || paddle_fire(0))) scene_start(a26_first_scene);
        return;
    case SC_FINISHED:                               /* the last scene was won */
        draw_actors(0);
        text48_draw(50, " YOU", 0x1E, 2);
        text48_draw(80, " WIN!", 0x1E, 2);
        hud();
        if (++sc_timer > 60 && (fire_pressed(0) || switch_reset() || paddle_fire(0))) scene_start(a26_first_scene);
        return;
    case SC_DYING:
        draw_actors(1);
        hud();
        if (--sc_timer <= 0) {
            if (--lives <= 0) {
                if (!event(EV_GAME_OVER, 0, 0)) { music_stop(); sc_state = SC_OVER; sc_timer = 0; }
            } else {
                reset_positions();
                invuln = 90;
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
        if (sc_state == SC_PLAY && fire_pressed(0)) run_rules(WHEN_FIRE, 0);
        if (changed()) return;
        if (invuln) invuln--;
        for (int i = 0; i < nact; i++) {
            a26_actor *a = &live[i];
            if (!a->alive) continue;
            move(a);
            const a26_actor_def *d = def_of(a);
            if (a->role == R_HERO && d->shoot && (fire_pressed(0) || paddle_fire(0)) && !shots[0].on) {
                if (!event(EV_SHOOT, a, 0)) { shoot(0, a, d->shoot); sound(SND_SHOOT); }
            } else if (a->role == R_ENEMY && d->shoot && rand8() < d->fire_rate) {
                for (int k = 1; k < 4; k++) if (!shots[k].on) { shoot(k, a, d->shoot); break; }
            }
        }
        move_shots();
        touches();
        if (!changed()) rules();
        event(EV_TICK, 0, 0);
        draw_actors(invuln > 0);
        hud();
        return;
    default:
        return;
    }
}
#endif /* A26_HAS_SCENES */
