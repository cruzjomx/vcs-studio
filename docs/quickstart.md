# Quick start: your first Atari 2600 game in 15 minutes

You can make a whole game [without code](no-code.md); this page also shows
where the C goes. You do not need to know how the Atari works inside; the SDK takes care of the TV signal,
the timing and the memory map.

## 1. Install

On Debian or Ubuntu, from the [releases page](https://github.com/cruzjomx/vcs-studio/releases):

```
sudo apt install ./vcs-studio_3.1.0_amd64.deb stella
a26 doctor                 # checks that everything is there
```

The package brings the 6507 compiler and assembler; `apt` installs the ARM
compiler.

## 2. Make a game from an example

Prefer to watch? The [video](video.md) shows this page being done, and *Video*
in VCS Studio opens it. The [complete guide](guide.md) explains every step.

Start **VCS Studio** (from the menu, or `vcs-studio` in a terminal). The
start menu asks for the [kind of cartridge](cartridges.md); this page is about
**CDFJ**, the one with an ARM (for the others there is the
[guide of Classic](classic.md)). It has three pages: [make a game with
clicks](no-code.md), start from an example, and open a game. In the second one,
choose a name and an example:

![Start screen](img/welcome.png)

| Example | What it is | Good for learning |
|---|---|---|
| `rad` | maze game made only of scenes | making a game without writing logic |
| `collect` | grab boxes before time runs out | joystick, collisions, score, sound |
| `shooter` | waves of enemies | many sprites, bullets, music, speech |
| `platformer` | jump between ledges | gravity, playfield as floor |
| `pong` | two paddles and a ball | paddle controllers, the ball object |
| `breakout` | wall of bricks | breakable playfield, 40 columns |
| `racer` | scrolling road | scrolling, engine sound |
| `blank` | one sprite | starting from nothing |

![The examples](img/examples.png)

Pick `rad`, press **Create game**, then **Run**. The game opens in the
built-in player: arrows move, Space is fire, F1 is RESET.

From a terminal the same thing is:

```
a26 new mygame --template rad
cd mygame
a26 play         # the built-in emulator; a26 run for Stella
```

## 3. Change it

**Without code.** Click `level1` under *Scenes*. The screen on the left
is what the console will show: drag the hero, the gems or the guards to
another place. On the right, change *Moves* (how an actor moves) or *Is*
(what touching it does), add copies, change the speed. Press **Play from
this scene**.

![Scene editor](img/scene-editor.png)

**Draw.** Click a sprite (`hero`, `guard`) and paint it; click a
playfield and pick another *Template* (rooms, arena, cave...) or draw
your own walls. Sound effects and songs have their own editors.

**With code.** Click `game.c` under *Code*. In the `rad` example the
whole program is:

```c
void on_init(void)   { scene_start(SCENE_LEVEL1); }
void on_vblank(void) { scene_run(); }
```

`on_init()` runs once, `on_vblank()` once per frame (60 times a second).
Add your own rules in `on_scene_event()`; the [scene guide](rad.md) lists
every event.

## 4. Check it

**Check** (or `a26 check`) plays your game for 10 seconds with a robot on
the joystick and tells you, in plain words, whether it will work on a
real console:

```
  scanlines      262..262 (want 262)  ok
  ARM VBLANK     15171 instructions, 68% of the Harmony budget
                 peak at frame 33, typical 15171 (68%)
```

Keep the scanlines at 262 (312 for PAL) and the ARM budget under 100%.
`a26 build` also warns about things that compile but are slow on the
console, such as `float` or dividing by a variable.

## 5. Play it on a console

`a26 flash /media/SDCARD` copies the ROM to a Harmony or PlusCart SD card.
The ROM is `build/<name>.bin`: 32 KB, CDFJ.

## Where to go next

- [The complete guide](guide.md): everything, from the beginning.
- [Scenes (RAD)](rad.md): every behavior, role, rule and event.
- [Playfield templates](playfields.md): mazes, rooms, courts, roads.
- [Cookbook](cookbook.md): short recipes (move, shoot, collide, score, sound, levels).
- [Manual](manual.md): the whole SDK.

---
(c) 2026 JCV Games
