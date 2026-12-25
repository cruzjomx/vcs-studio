/*
 * a26_scene.c - the scene engine (RAD).
 *
 * A scene asset becomes an a26_scene table (assets.c). The engine places
 * the actors, moves them by behavior, resolves touches by role, keeps score,
 * lives and time, draws the HUD and runs the title / play / lose / win /
 * game over cycle. Everything is plain runtime calls (sprite_draw,
 * missile_draw, pf_hit_box, text48_draw), so a game can mix scenes with its
 * own code and replace any default through on_scene_event().
 *
 * Cost: about 40 ARM instructions per actor per frame plus the touch tests
 * (hero against every actor, shots against enemies).
 *
 * (c) 2026 JCV Games
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "a26.h"

__attribute__((weak)) const a26_scene *const a26_scenes[] = { 0 };
__attribute__((weak)) const int a26_test_scene = -1;      /* a26 build --scene */
__attribute__((weak)) int on_scene_event(int event, a26_actor *a, a26_actor *b)
{
    (void)event; (void)a; (void)b;
    return 0;
}

enum { SC_IDLE, SC_TITLE, SC_PLAY, SC_DYING, SC_WON, SC_OVER };

static const a26_scene *sc;
static int sc_id = -1, sc_state, sc_timer, hero = -1, invuln;
static uint32_t score;
static int lives, seconds, frame60, nact;
static a26_actor act[A26_MAX_ACTORS];

/* shots: 0 = the hero's (missile 0), 1..3 = enemies' (missile 1) */
typedef struct { int16_t x, y; int8_t dx, dy; uint8_t on; } shot_t;
static shot_t shots[4];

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

/* random position inside the arena that is not in a wall */
static void place_random(a26_actor *a)
{
    int w = sc->right - sc->left - a->w, h = sc->bottom - sc->top - a->h;
    for (int tries = 0; tries < 8; tries++) {
        a->x = (int16_t)(sc->left + ((rand8() * (w > 0 ? w : 1)) >> 8));
        a->y = (int16_t)(sc->top + ((rand8() * (h > 0 ? h : 1)) >> 8));
        if (!pf_hit_box(a->x, a->y, a->w, a->h)) return;
    }
}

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
    int s = d->speed ? d->speed : 1;
    a->dx = a->dy = 0;
    switch (d->behavior) {
    case B_PATROL_H: a->dx = (int8_t)s; break;
    case B_PATROL_V: a->dy = (int8_t)s; break;
    case B_BOUNCE: a->dx = (int8_t)s; a->dy = (int8_t)s; break;
    case B_FALL: a->dy = (int8_t)s; break;
    default: break;
    }
    if (d->sx < 0 || d->sy < 0) { a->dx = (int8_t)-a->dx; }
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
            init_actor(&act[nact], d, def->x + k * def->sx, def->y + k * def->sy);
            if (def->role == R_HERO && hero < 0) hero = nact;
            nact++;
        }
    }
    for (int i = 0; i < 4; i++) shots[i].on = 0;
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
            a26_actor *a = &act[idx];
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
    seconds = sc->time;
    frame60 = 0;
    place_all();
}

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
    invuln = 60;
    if (sc->music >= 0) music_play(sc->music);
    sound(SND_START);
    event(EV_START, hero >= 0 ? &act[hero] : 0, 0);
}

int scene_now(void) { return sc_id; }
uint32_t scene_score(void) { return score; }
void scene_add_score(int points) { score += (uint32_t)points; }
int scene_lives(void) { return lives; }
void scene_set_lives(int n) { lives = n; }
int scene_time(void) { return seconds; }
int actor_count(void) { return nact; }
a26_actor *actor_get(int i) { return (unsigned)i < (unsigned)nact ? &act[i] : 0; }

a26_actor *actor_of(int def)
{
    for (int i = 0; i < nact; i++) if (act[i].def == def && act[i].alive) return &act[i];
    return 0;
}

a26_actor *actor_spawn(int def, int x, int y)
{
    if (!sc || def >= sc->nactors) return 0;
    for (int i = 0; i < nact; i++)
        if (!act[i].alive) { init_actor(&act[i], def, x, y); return &act[i]; }
    if (nact >= A26_MAX_ACTORS) return 0;
    init_actor(&act[nact], def, x, y);
    return &act[nact++];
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
    if (event(EV_DIE, hero >= 0 ? &act[hero] : 0, 0)) return;
    sound(SND_DIE);
    sc_state = SC_DYING;
    sc_timer = 60;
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

static void move(a26_actor *a)
{
    const a26_actor_def *d = def_of(a);
    int s = d->speed ? d->speed : 1;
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
    case B_PATROL_H: case B_PATROL_V: case B_BOUNCE:
        try_move(a, a->dx, a->dy, 1);
        break;
    case B_CHASE:
        if (hero >= 0 && (a->timer++ & 1)) {
            const a26_actor *h = &act[hero];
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
    case B_FALL:
        a->y = (int16_t)(a->y + a->dy);
        if (a->y > sc->bottom - a->h) {
            if (d->flags & ACTOR_RESPAWN) { a->y = sc->top; place_random(a); a->y = sc->top; }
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
        if (hero >= 0) { s->dx = (int8_t)(sgn(act[hero].x - from->x) * 2); s->dy = (int8_t)(sgn(act[hero].y - from->y) * 2); }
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
    a26_actor *h = hero >= 0 && act[hero].alive ? &act[hero] : 0;
    for (int i = 0; i < nact; i++) {
        a26_actor *a = &act[i];
        if (!a->alive || a == h) continue;
        if (a->role == R_ENEMY && shots[0].on && collide(shots[0].x, shots[0].y, 1, 4, a->x, a->y, a->w, a->h)) {
            shots[0].on = 0;
            if (!event(EV_HIT, a, h)) {
                score += def_of(a)->points;
                sound(SND_HIT);
                if (def_of(a)->flags & ACTOR_RESPAWN) place_random(a); else a->alive = 0;
            }
            continue;
        }
        if (!h || !collide(h->x, h->y, h->w, h->h, a->x, a->y, a->w, a->h)) continue;
        if (event(EV_TOUCH, h, a)) continue;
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
        if (!act[i].alive) continue;
        items += act[i].role == R_ITEM;
        enemies += act[i].role == R_ENEMY;
    }
    if (sc->time && ++frame60 >= (A26_PAL ? 50 : 60)) {
        frame60 = 0;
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
static void draw_actors(int blink_hero)
{
    for (int i = 0; i < nact; i++) {
        a26_actor *a = &act[i];
        if (!a->alive) continue;
        if (i == hero && blink_hero && (state_frames() & 4)) continue;
        int hnd = sprite_draw(a->sprite, a->x, a->y, a->frame);
        if (hnd < 0) continue;
        if (def_of(a)->color) sprite_color(hnd, def_of(a)->color);
        if (a->dx < 0 && (a->behavior == B_PLAYER || a->behavior == B_PLAYER_H || a->behavior == B_CHASE)) sprite_flip(hnd, 1);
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
    if (!sc->hud) return;
    if (sc->time) {
        /* lives, two-digit time, three-digit score would not fit: time and score */
        digits(buf, (uint32_t)seconds, 2);
        buf[2] = ' ';
        digits(buf + 3, score, 3);
    } else
        digits(buf, score, 6);
    text48_draw(1, buf, 0x0E, 1);
    if (hero >= 0 && lives > 1) {
        /* lives left as copies of the hero: NUSIZ 0 = 1, 1 = 2 close, 3 = 3 close */
        static const uint8_t copies[] = { 0, 0, 1, 3 };
        int n = lives - 1 > 3 ? 3 : lives - 1;
        int hnd = sprite_draw(act[hero].sprite, 8, A26_ROWS - a26_sprites[act[hero].sprite]->height - 1, 0);
        if (hnd >= 0) sprite_nusiz(hnd, copies[n]);
    }
}

void scene_run(void)
{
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
        if (++sc_timer > 60 && (fire_pressed(0) || switch_reset())) scene_start(0);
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
            int next = sc->next >= 0 ? sc->next : 0;
            if (sc->next < 0) scene_start(0); else scene_play(next);
        }
        return;
    case SC_PLAY:
        if (switch_reset()) { scene_start(0); return; }
        if (invuln) invuln--;
        for (int i = 0; i < nact; i++) {
            a26_actor *a = &act[i];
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
        if (sc_state == SC_PLAY) rules();
        event(EV_TICK, 0, 0);
        draw_actors(invuln > 0);
        hud();
        return;
    default:
        return;
    }
}
