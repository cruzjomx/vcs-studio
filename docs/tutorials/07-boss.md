# A boss with three phases

Scenes know how to move an enemy and how many shots it takes. What they do not
know is to *change its mind*: that is a good reason to write twenty lines of C.

We will put a boss after a game made with clicks. It walks from side to side; when
it has lost a third of its strength it starts to bounce; near the end it goes
faster and calls for help.

## 1. The game before the boss

In the game maker choose *Hunt*, one level, and make it. Or:

```
a26 make siege --game hunt --levels 1
cd siege
```

## 2. The scene of the boss

*New asset*, type `boss`, press *Scene*. In the new scene:

1. *Library...*: a hero, a skull and a bat. Drag the hero to the bottom, the
   skull to the top.
2. Select the hero: *Shoots: up*, *Speed* 2.
3. Select the skull and change its name to `boss`. *Moves: patrol_h*, *Shoots:
   aimed*, *Hits needed* 12, *Points* 500.
4. Select the bat and change its name to `bat`. *Moves: chase*.
5. *Win when: destroy_all*.

In `level1`, *Next scene: boss*.

*Play from this scene* already gives you a boss, a simple one, with a bat from the
first moment.

## 3. The phases

*Add C code* (under *Code*) and replace what it writes with this:

```c
#include "assets.h"

static int phase;

static void next_phase(a26_actor *boss)
{
    phase++;
    sfx_play(SFX_START);
    if (phase == 1) {                       /* it bounces around */
        boss->behavior = B_BOUNCE;
        boss->dx = 1;
        boss->dy = 1;
    } else {                                /* faster, and with help */
        boss->dx = 2;
        boss->dy = 2;
        actor_spawn(ACTOR_BOSS_BAT, 8, 20);
        actor_spawn(ACTOR_BOSS_BAT, 144, 20);
    }
}

int on_scene_event(int event, a26_actor *a, a26_actor *b)
{
    if (scene_now() != SCENE_BOSS) return 0;
    if (event == EV_START || event == EV_DIE) phase = 0;
    if (event == EV_START) actor_kill(actor_of(ACTOR_BOSS_BAT));    /* it comes later */
    if (event == EV_TICK) {
        a26_actor *boss = actor_of(ACTOR_BOSS_BOSS);
        if (boss && phase < 2 && boss->hits <= 8 - 4 * phase) next_phase(boss);
    }
    return 0;
}
```

## 4. How it works

- `on_scene_event()` is called when something happens in any scene; the first line
  leaves the others alone.
- `EV_START` comes when the scene begins. The bat has to be in the scene so that it
  can be called later, so it is removed here.
- `EV_TICK` comes once per frame. `boss->hits` is what is left of *Hits needed*:
  12 at the start, then 8 opens the second phase and 4 the third.
- An actor is a set of variables: changing `behavior`, `dx` and `dy` changes how it
  moves from the next frame on. `dx` and `dy` are the pixels per frame.
- `actor_spawn()` puts one more actor of a kind in play. It returns `NULL` when the
  24 places are taken.
- `return 0` lets the engine do its part: points, sounds, winning. The scene ends
  when the boss and the bats are gone, because it says *destroy_all*.

- After losing a life the engine puts the boss back at its place and gives it all its
  strength again. `EV_DIE` is where the phases start again with it.

## 5. Ideas

- A bigger boss: *NUSIZ* 5 in the sprite editor doubles its width.
- Its strength on the screen: `number48_draw(180, boss->hits, 2, 0x44, 1)` in the
  `EV_TICK` part.
- A sentence when it falls: a rule, *when a shot destroys boss, say*...

`a26 check --scene boss` tells you whether the console keeps up with all of it.

---
(c) 2026 JCV Games
