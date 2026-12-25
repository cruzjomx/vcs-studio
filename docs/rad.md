# Scenes: making a game without writing the logic

A **scene** is one screen of a game: a playfield, colors, a set of actors
and the rules to win and lose. You describe it in the scene editor of VCS
Studio (or in a JSON file) and the scene engine of the runtime plays it:

- the title screen (title text, press fire),
- moving every actor by its *behavior*,
- what happens when the hero touches another actor, by its *role*,
- shots, score, lives, time limit, the score line and the lives left,
- losing a life, winning (next scene), game over and starting again.

A complete game is two lines of C:

```c
#include "assets.h"
void on_init(void)   { scene_start(SCENE_LEVEL1); }
void on_vblank(void) { scene_run(); }
```

and your own rules go in one function, `on_scene_event()` (see below).

## The scene editor

![Scene editor](img/scene-editor.png)

- **The screen** (left) shows the background, the playfield, the arena
  (thin box: actors stay inside it) and every actor with its copies. Click
  an actor to select it, drag it to move it. The box at the top is where
  the score goes.
- **Scene** (right): title, colors, playfield, how to win, time limit,
  next scene, music, sounds, arena.
- **Actor**: the sprite, how it moves, what it is, position, copies and
  the step between them, speed, points, shots.
- **Play from this scene** builds the game starting at this scene (the
  same as `a26 build --scene level2`), **Play the game** from the start.

## Behaviors: how an actor moves

| Behavior | Moves | Notes |
|---|---|---|
| `static` | does not move | items, goals, decoration |
| `player` | joystick, 8 directions | the hero |
| `player_h` | joystick left/right | shooters, bats |
| `player_v` | joystick up/down | |
| `paddle` | follows paddle 0 across the arena | set `controllers = "paddles"` |
| `patrol_h` | left/right, turns at walls and arena edges | guards |
| `patrol_v` | up/down, turns at walls and arena edges | |
| `bounce` | diagonal, bounces | balls, asteroids |
| `chase` | walks toward the hero, one axis at a time | gets stuck behind long walls: that is the fun |
| `random` | wanders, new direction every half second | good in mazes |
| `fall` | falls; with *respawn* it starts again at the top | rain of objects |

*Speed* is pixels per frame (1-8); `chase` moves every other frame.
*Stops at walls* makes the playfield solid for that actor (on by default
when the scene's *Walls block actors* is on; `fall` and `paddle` ignore
walls).

## Roles: what touching an actor does

| Role | When the hero touches it | When the hero's shot touches it |
|---|---|---|
| `hero` | (the player) | |
| `enemy` | the hero loses a life | it is destroyed, points |
| `item` | points; it disappears (or moves elsewhere with *respawn*) | |
| `goal` | the scene is won | |
| `decor` | nothing | |

After losing a life the hero and the enemies go back to where they
started and the hero blinks for a second and a half (no harm).

## Rules

| Field | Meaning |
|---|---|
| *Win when* | `collect_all` (no items left), `destroy_all` (no enemies left), `score` (reach *win score*), `time` (survive until the time runs out), `goal` (touch a goal actor), `none` |
| *Time* | seconds; with a win rule other than `time`, running out costs a life |
| *Lives* | at the start of the game |
| *Next scene* | after winning; none = back to the title |
| *Music* | song that plays during the scene |
| *Sounds* | sound effects for shoot, pickup, hit, die, win, start |

## Shots

An actor with *Shoots* fires missiles: the hero with the fire button (one
shot at a time, missile 0), enemies at random (*fire rate*: chance per
frame out of 256, up to three shots, missile 1). `up`, `down`, `facing`
(the way the actor last moved) or `aimed` (toward the hero, enemies only).
Shots stop at walls.

## Your own rules: on_scene_event()

```c
int on_scene_event(int event, a26_actor *a, a26_actor *b)
{
    if (event == EV_PICKUP && scene_score() >= 500) scene_win();
    return 0;      /* 0: the engine does its part too; 1: skip it */
}
```

| Event | a | b | Default action (skipped when you return 1) |
|---|---|---|---|
| `EV_START` | hero | | music, start sound |
| `EV_TOUCH` | hero | the other actor | everything below |
| `EV_PICKUP` | hero | item | points, sound, item disappears |
| `EV_HIT` | enemy | hero | points, sound, enemy destroyed |
| `EV_GOAL` | hero | goal | scene won |
| `EV_SHOOT` | hero | | shot and sound |
| `EV_DIE` | hero | | lose-a-life sequence |
| `EV_WIN` | | | win sequence, next scene |
| `EV_GAME_OVER` | | | game over screen |
| `EV_TICK` | | | every frame of play, after the engine moved everything |

Useful calls: `scene_score()`, `scene_add_score(n)`, `scene_lives()`,
`scene_set_lives(n)`, `scene_time()`, `scene_win()`, `scene_lose()`,
`actor_count()`, `actor_get(i)`, `actor_of(ACTOR_LEVEL1_GUARDS)`,
`actor_spawn(def, x, y)`, `actor_kill(a)`. An `a26_actor` has `x`, `y`,
`dx`, `dy`, `alive`, `frame`, `w`, `h`, `sprite`, `behavior` and `role`,
all of them yours to change. Named actors get a constant:
`ACTOR_<SCENE>_<NAME>`.

You can also draw more things in `on_vblank()` after `scene_run()`
(`sprite_draw`, `text48_draw`...), or not use `scene_run()` for some
screens and write them by hand.

## The scene file

The editor writes `assets/<name>.json`; you can write it by hand too:

```json
{
  "type": "scene", "name": "level1", "title": "GEMS",
  "background": "0x00", "pf_color": "0x84",
  "playfield": "maze", "pf_y": 16, "pf_mode": "reflect", "walls": true,
  "top": 20, "bottom": 176, "left": 20, "right": 140,
  "lives": 3, "win": "collect_all", "next": "level2", "time": 0,
  "music": "tune",
  "sfx": { "pickup": "pickup", "die": "die", "win": "win" },
  "actors": [
    { "name": "hero", "sprite": "hero", "behavior": "player", "x": 22, "y": 22 },
    { "name": "gems", "sprite": "gem", "role": "item", "x": 38, "y": 55,
      "count": 3, "sx": 32, "sy": 32, "points": 10, "animate": true },
    { "name": "guards", "sprite": "guard", "behavior": "random", "role": "enemy",
      "x": 70, "y": 150, "count": 2, "sx": 24 }
  ]
}
```

Mistakes are reported by name when you build, for instance
`scene level1, actor 3 (guards): no sprite named "ghost" (sprites: gem, guard, hero)`.

## Limits

- 24 actors alive at once (copies count), 24 kinds per scene, 32 scenes.
- More than `max_sprites` sprites on screen flicker (project settings).
- The score line takes one of the three 48-pixel text bands; the title
  and game over screens use the other two.
- Typical cost: 60-70% of the ARM time with ten actors in a maze. `a26
  check` tells you where you are.

---
(c) 2026 JCV Games
