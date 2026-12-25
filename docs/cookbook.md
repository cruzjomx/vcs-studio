# Cookbook

Short recipes for the things every game needs. Each one goes in
`src/game.c`; `on_init()` runs once, `on_vblank()` every frame.

## Move a sprite with the joystick

```c
static int x = 76, y = 100;

void on_vblank(void)
{
    if (joy_left(0)  && x > 8)   x--;
    if (joy_right(0) && x < 144) x++;
    if (joy_up(0)    && y > 10)  y--;
    if (joy_down(0)  && y < 170) y++;
    sprite_draw(SPR_HERO, x, y, 0);
}
```

Draw everything every frame: the runtime starts each frame empty.

## Stop at walls

```c
int nx = x + (joy_right(0) - joy_left(0));
if (!pf_hit_box(nx, y, 8, 8)) x = nx;
int ny = y + (joy_down(0) - joy_up(0));
if (!pf_hit_box(x, ny, 8, 8)) y = ny;
```

Moving x and y separately lets the sprite slide along a wall.

## Shoot

```c
static int sx, sy, shooting;

if (fire_pressed(0) && !shooting) { shooting = 1; sx = x + 4; sy = y; sfx_play(SFX_SHOT); }
if (shooting) {
    sy -= 4;
    if (sy < 10) shooting = 0;
    else missile_draw(0, sx, sy, 4);      /* missile 0, 4 lines tall */
}
```

## Touch: sprite against sprite

```c
if (collide(x, y, 8, 8, ex, ey, 8, 8)) { /* touching */ }
```

## Score and lives on screen

```c
static uint32_t score;
score_print(0, 2, score, 5, 1);            /* playfield digits, top left */
/* or the 48-pixel line, six characters, centered: */
text48_draw(2, "SCORE", 0x0E, 1);
number48_draw(10, score, 6, 0x0E, 1);
```

## Random numbers without dividing

```c
int x = 8 + ((rand8() * 136) >> 8);        /* 8..143 */
```

`rand8()` is 0..255; multiplying and shifting by 8 scales it to any
range. Dividing (`/`, `%`) by a variable is slow on the ARM; `a26 build`
tells you when the game does it.

## Fractions: fixed point

```c
static fx vy;                               /* 16.16 fixed point */
vy += FX(0.25);                             /* gravity */
y += FX_INT(vy);
```

`float` works but every operation is a library call of hundreds of
instructions.

## Sound effect and music

```c
sfx_play(SFX_JUMP);         /* channel 0 */
music_play(SONG_THEME);     /* both channels; sound effects borrow channel 0 */
music_stop();
```

Draw sound effects and songs in VCS Studio; their names become `SFX_...`
and `SONG_...`.

## Title screen, game, game over

```c
void on_vblank(void)
{
    switch (state_now()) {
    case STATE_MENU:
        text48_draw(60, "PRESS", 0x0E, 1);
        if (fire_pressed(0)) { new_game(); state_go(STATE_GAME); }
        break;
    case STATE_GAME:
        play();
        if (lives == 0) state_go(STATE_GAME_OVER);
        break;
    case STATE_GAME_OVER:
        text48_draw(80, "  OVER", 0x0E, 2);
        if (state_frames() > 120 && fire_pressed(0)) state_go(STATE_MENU);
        break;
    }
}
```

## Levels from playfields

```c
static const uint16_t *const levels[] = { pf_level1, pf_level2, pf_level3 };
pf_clear();
pf_load(levels[n], PF_LEVEL1_ROWS, PF_LEVEL1_HEIGHT, 16);
```

## Save the high score (AtariVox / SaveKey)

```c
static uint32_t table[5];
void on_init(void) { hiscore_load(0, table, 5); }
/* at game over: */
if (hiscore_insert(table, 5, score) >= 0) hiscore_save(0, table, 5);
```

In a game made of scenes, *Keep the best scores* does all this, with initials and
a table on the title screen ([scenes](rad.md#best-scores)).

## Talk

```c
speak(PHRASE_GO);    /* AtariVox if plugged in, else the phrase's recorded sample */
```

## Paddles

Set `controllers = "paddles"` in the project settings, then:

```c
int x = 8 + ((paddle(0) * 136 * (65536 / (A26_ROWS - 1))) >> 16);
if (paddle_fire(0)) { /* button */ }
```

## Spread heavy work over frames

If `a26 check` shows a peak over 100%, do the work in pieces: update half
of the enemies on even frames and half on odd ones
(`state_frames() & 1`), or draw a big level over several frames.

---
(c) 2026 JCV Games
