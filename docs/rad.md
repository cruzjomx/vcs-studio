# Scenes: making a game without writing the logic

A **scene** is one screen of a game: a playfield, colors, a set of actors
and the rules to win and lose. You describe it in the scene editor of VCS
Studio (or in a JSON file) and the scene engine of the runtime plays it:

- the title screen (title text, press fire),
- moving every actor by its *behavior*,
- what happens when the hero touches another actor, by its *role*,
- shots, score, lives, time limit, the score line and the lives left,
- losing a life, winning (next scene), game over and starting again.

A project with scenes needs no C at all: the runtime plays the first scene
(the one with *The game starts here*). With code of your own, a complete
game is two lines:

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
| `chase` | walks toward the nearest hero, one axis at a time | gets stuck behind long walls: that is the fun |
| `random` | wanders, new direction every half second | good in mazes |
| `fall` | falls; with *respawn* it starts again at the top | rain of objects |
| `platform` | runs left/right and jumps (up, or fire if it does not shoot), about 36 lines high | the playfield is solid from above: it jumps up through ledges |
| `march` | all of them in formation: sideways, down at the edges, faster as they fall | if one reaches the hero's line, a life is lost |

*Speed* is pixels per frame (1-8); `chase` moves every other frame.
*Stops at walls* makes the playfield solid for that actor (on by default
when the scene's *Walls block actors* is on; `fall` and `paddle` ignore
walls). `patrol_h` on a ledge turns where the ledge ends.

*Hits needed* is how many shots destroy an enemy.

## Roles: what touching an actor does

| Role | When the hero touches it | When the hero's shot touches it |
|---|---|---|
| `hero` | (the player) | |
| `enemy` | the hero loses a life | it is destroyed, points |
| `item` | points; it disappears (or moves elsewhere with *respawn*) | |
| `goal` | the scene is won | |
| `decor` | nothing | |
| `hero2` | (the second player: right joystick) | |

After losing a life the hero and the enemies go back to where they
started and the hero blinks for a second and a half (no harm).

## Rules

| Field | Meaning |
|---|---|
| *Win when* | `collect_all` (no items left), `destroy_all` (no enemies left), `score` (reach *win score*), `time` (survive until the time runs out), `goal` (touch a goal actor), `reach_end` (the end of a level that scrolls by itself), `none` |
| *Players* | `one`, `coop` or `versus`, [below](#two-players) |
| *Scrolls* | `none`, `up`, `down` or `follow`, [below](#levels-that-scroll) |
| *Keep the best scores* | a table of five with initials, [below](#best-scores) |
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
Shots stop at walls. The hero's are yellow and the others white;
`missile_color()` changes that.

## Two players

A scene for two has an actor with the role `hero2`. It moves with the right
joystick (or paddle 1) and shoots with missile 1. *Players* says how they play:

- **`coop`**: the title screen shows `1 PLAY` or `2 PLAY`; SELECT or the
  joystick to a side changes it, and the fire button of player 2 starts a game
  for two. Score and lives are shared. With one player `hero2` is not there.
- **`versus`**: always two. Each has a score of two digits. A player hit by the
  rival's shot, an enemy or an enemy's shot starts again from its place and the
  rival gets the *points* of that hero (1 if it says 0). There are no lives.
  `score` and `time` end the game as usual; the higher score wins.

The choice holds for the whole game. In C, `scene_players()` is 1 or 2 and
`scene_score_of(p)` the score of each.

## Levels that scroll

*Scrolls* makes the playfield a map that can be taller than the arena. The rows
must be 2, 4, 8, 16, 32 or 64 lines high; `pf_y` is not used. **Positions are
lines of the map**, not of the screen.

| Scrolls | Camera |
|---|---|
| `up`, `down` | moves by itself from the bottom, or the top, `scroll_speed` lines per 16 frames |
| `follow` | keeps the hero in the middle third; between both with two players |

With `up` and `down`: heroes go along with the screen (`platform` heroes do not:
they have to climb); one pushed off the screen by a wall, or left behind, loses
a life and goes on at the nearest free place; actors left behind are removed;
`reach_end` wins at the end of the map.

Actors more than a few lines away from the screen wait. Sprites are cut at the
edges of the arena. With 40 columns the camera moves two lines at a time.

In C, `scene_camera()` is the first line of the map on screen: draw your own
things at `y - scene_camera() + top`.

## Best scores

With *Keep the best scores* in any scene, a game that ends with one of the five
best scores asks for three initials, and the title screen shows the table after
five seconds. It takes 32 bytes at `save_base` of the AtariVox or SaveKey (with
a check sum: a damaged table starts empty). Without one, or with a second
joystick in its port, the table lasts until the console is turned off. `versus`
games do not enter it. In C, `scene_best(rank, initials)` reads it.

## Rules: when this, do that

Up to 16 rules per scene, edited under the picture of the scene. In the
file they are `"rules"`:

```json
"rules": [
  { "when": "touch", "who": "key", "do": "destroy", "target": "key" },
  { "when": "touch", "who": "key", "do": "destroy", "target": "door" },
  { "when": "score", "n": 500, "do": "add_lives", "value": 1 }
]
```

| `when` | Fires | Needs |
|---|---|---|
| `start` | when the scene starts | |
| `touch` | when the hero starts touching an actor | `who` (none: any) |
| `shot` | when a shot of the hero destroys an enemy | `who` (none: any) |
| `fire` | when fire is pressed | |
| `die` | when a life is lost | |
| `every` | every `n` seconds | `n` |
| `score` | once, when the score reaches `n` | `n` |
| `time_left` | when `n` seconds are left | `n` |
| `left` | once, when `n` or fewer of `who` are left | `who`, `n` |

| `do` | Effect | Needs |
|---|---|---|
| `add_score`, `add_lives`, `add_time` | adds `value` (it can be negative) | `value` |
| `win`, `lose_life` | ends the scene, or takes a life | |
| `go_to` | plays another scene | `name` |
| `spawn` | brings in one more actor; `value` 1: anywhere, 0: at its place | `target` |
| `destroy` | removes the actors of that name | `target` |
| `faster` | adds `value` to their speed | `target`, `value` |
| `move_as` | changes how they move | `target`, `name` (a behavior) |
| `look_like` | changes their sprite | `target`, `name` (a sprite) |
| `sound`, `say`, `music` | plays a sound, a phrase or a song (no name: silence) | `name` |
| `background`, `walls` | changes the color; `walls` -1 removes the walls | `value` |
| `message` | shows six characters for a second and a half | `text` |

Rules run after `on_scene_event()`, in order, and not at all when it
returns 1.

## Your own rules in C: on_scene_event()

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
  "players": "one", "scroll": "none", "scroll_speed": 8, "save_scores": false,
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

Everything but `type`, `name` and `actors` has a default:

| In the scene | Meaning | Default |
|---|---|---|
| `title` | up to six characters | the name |
| `start` | the game starts here | the first file, by name |
| `background`, `pf_color` | colors | black, white |
| `playfield`, `pf_y` | the map and its first line | none, 0 |
| `pf_mode` | right half: `reflect` or `repeat` | `reflect` |
| `pf0` | the columns at both edges of the screen, bits 4 to 7 (`"0xF0"`: all) | none |
| `walls` | the playfield stops the actors | yes, if there is one |
| `top`, `bottom`, `left`, `right` | the arena | 12, 12 lines above the end, 8, 152 |
| `lives` | at the start of the game | 3 |
| `win`, `win_score`, `time` | how it is won; points; seconds | `none`, 100, no limit |
| `hud` | the line with the score, and the lives | yes |
| `next`, `music`, `sfx` | next scene, song, sounds | none |
| `players`, `scroll`, `scroll_speed`, `save_scores` | see above | `one`, `none`, 8, no |

| In an actor | Meaning | Default |
|---|---|---|
| `sprite` | its drawing (required) | |
| `name` | for the rules and for C | none |
| `behavior`, `role` | how it moves, what it is | `static`; `hero` if the joystick moves it, else `enemy` |
| `x`, `y` | place | 76, the middle |
| `count`, `sx`, `sy` | copies, and the step between them | 1, 16, 0 |
| `speed` | 1 to 8 | 1 |
| `shoot`, `fire_rate` | `up`, `down`, `facing`, `aimed`; chance per frame out of 256 (enemies) | `none`, 4 |
| `points` | what it is worth | 10 an item, 50 an enemy |
| `hits` | shots it takes | 1 |
| `color` | one color for all of it | the ones of the sprite |
| `respawn`, `animate`, `walls` | comes back; uses its frames; stops at walls | no, no, as the scene |

Mistakes are reported by name when you build, for instance
`scene level1, actor 3 (guards): no sprite named "ghost" (sprites: gem, guard, hero)`.

## Limits

- 24 actors alive at once (copies count), 24 kinds per scene, 32 scenes.
- More than `max_sprites` sprites on screen flicker (project settings).
- Equal actors on the same line 16, 32 or 64 pixels apart are drawn as
  copies of one sprite: a row of six takes two sprites and does not flicker.
- The engine takes 434 bytes of display data, 83 more in games that scroll; with
  PAL use 214 visible lines. With 40 columns a game without code fits in 192
  lines, also in PAL; with code it needs `user_display = 0` and about ten lines
  less.
- Playfields of up to 128 rows in the editor, 255 in a file.
- Scrolling is vertical only: sideways the playfield moves four pixels at a time.
- The score line takes one of the three 48-pixel text bands; the title
  and game over screens use the other two.
- Typical cost: 60-70% of the ARM time with ten actors in a maze. `a26
  check` tells you where you are.

---
(c) 2026 JCV Games
