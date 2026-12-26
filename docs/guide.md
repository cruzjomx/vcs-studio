# The complete guide to VCS Studio

This book takes you from an empty computer to an Atari 2600 cartridge file
with your own game in it. It assumes nothing: not that you know the console,
not that you can program. If you can already do both, the
[manual](manual.md) is shorter.

You can read it in order, or jump to what you need:

| You want to | Go to |
|---|---|
| see it done first | the [video tutorial](video.md): seven steps, five minutes, with subtitles |
| install the program | [chapter 2](#2-install-it) |
| know which cartridge to choose: 4K, 8K, 16K, 32K or CDFJ | [which cartridge?](cartridges.md) |
| make a game for a plain cartridge | the [guide of Classic](classic.md); this book is about CDFJ |
| make a game in five minutes, without code | [chapter 3](#3-your-first-game-with-clicks) |
| change what the game maker made | [chapter 5](#5-change-anything) |
| write your own rules | [chapter 6](#6-rules-when-this-do-that) |
| two players, levels that scroll, best scores | chapters [7](#7-two-players), [8](#8-levels-that-scroll) and [9](#9-the-best-scores) |
| program in C | [chapter 10](#10-a-small-game-in-c) |
| play on a real Atari | [chapter 13](#13-on-a-real-console) |
| understand an error | [chapter 15](#15-when-something-goes-wrong) |

---

## 1. The console in five minutes

The Atari 2600 came out in 1977 with 128 bytes of memory. It has no picture
stored anywhere: the program draws each line of the TV while the TV is
showing it, 60 times a second. That is why old games look the way they do,
and why writing one used to take months.

VCS Studio does that part for you. What you need to know is what the console
can put on a line:

- **Two sprites**, eight pixels wide, each with one color per line. The SDK
  moves them down the screen, so one game can show a dozen or more; three on
  the *same* lines have to take turns and flicker.
- **Two missiles and a ball**: small rectangles, good for shots.
- **The playfield**: the walls and the ground, made of wide blocks. The right
  half of the screen is a mirror (or a copy) of the left half.
- **A background color.**

The screen is 160 pixels wide and, in our games, 191 lines high. Position
`x = 0` is the left edge and `y = 0` the top; **y grows downward**.

The cartridge helps. A **CDFJ** cartridge (the kind a Harmony or a PlusCart
runs) has an ARM processor next to the console. Your game runs there, and a
small program written by the SDK, the *kernel*, sends the picture to the TV.
You never see it unless you want to.

One rule follows from all this, and it is the only one you have to remember:
**the ARM has a fixed time to work in each frame.** The *Check* button tells
you how much of it your game uses.

---

## 2. Install it

### The package (Debian, Ubuntu, Linux Mint)

1. Open the [releases page](https://github.com/cruzjomx/vcs-studio/releases)
   and download `vcs-studio_3.1.0_amd64.deb`.
2. Open a terminal in the folder where it was saved and type:

   ```
   sudo apt install ./vcs-studio_3.1.0_amd64.deb
   ```

   The `./` matters: it tells `apt` that this is a file. `apt` also installs
   what the package needs, mainly the ARM compiler (about 1 GB on the disk,
   so give it a few minutes).
3. Check that everything is there:

   ```
   a26 doctor
   ```

   Every line should say `ok`. `stella` is optional: it is another emulator,
   good for a second opinion.

**VCS Studio** is now in the menu of your desktop, under *Development*. You
can also type `vcs-studio`.

The package is for 64-bit PCs. It is built and tested on Ubuntu 24.04; systems
with the same or newer libraries (Linux Mint 22, Debian 13) should take it.
For another Linux, build it from the source.

### From the source

```
git clone --recursive https://github.com/cruzjomx/vcs-studio
cd vcs-studio
sudo apt install build-essential libsdl2-dev libsdl2-ttf-dev libunicorn-dev \
     gcc-arm-none-eabi libnewlib-arm-none-eabi fonts-dejavu-core pandoc cargo
make
sudo make install
```

Other distributions have the same packages under other names; `a26 doctor`
says what is missing.

### Take it away

`sudo apt remove vcs-studio`. Your games are in your own folder and stay
there.

### Where things are

| What | Where |
|---|---|
| Your games | `a26-games` in your home folder (you can change it) |
| This guide | *Guide* in VCS Studio, or `a26 docs` |
| The video | *Video* in VCS Studio, or `a26 docs video` |

---

## 3. Your first game, with clicks

Open VCS Studio. It asks what kind of cartridge you are going to make:

![The start menu](img/start-menu.png)

This book follows the last one, **CDFJ**: the one that has the most to offer
and that makes games without code. The other four are cartridges without an
extra processor, and have [a guide of their own](classic.md);
[which cartridge?](cartridges.md) compares them. *Start menu*, in the project
panel, comes back here at any time.

Press **CDFJ**. The page that opens is the **game maker**.

![The game maker](img/game-maker.png)

Go down the page; the picture on the right changes with every choice.

**1. What kind of game?** There are fifteen:

![The fifteen kinds of games](img/maker-games.png)

| Kind | You | You win a level by |
|---|---|---|
| Maze | walk the corridors | collecting everything |
| Invaders | move left and right, and shoot | destroying the formation before it lands |
| Platform | run and jump between ledges | collecting everything |
| Catch | move left and right | reaching the score |
| Hunt | walk, and shoot the way you walk | destroying every enemy |
| Survive | fly and shoot | staying alive until time runs out |
| River | fly up a river that scrolls | reaching the end |
| Climb | jump up a tower three screens high | touching the coin at the top |
| Duel | shoot the other player | five hits (two people needed) |
| Crossing | walk through the traffic | reaching the house |
| Pong | move a bat up and down | five points before the computer, or a friend |
| Bricks | keep the ball in play | breaking the whole wall |
| Race | drive among the traffic | holding on until time runs out |
| Run | run and jump to the right over pits and guards | touching the flag |
| Flight | fly along a cave, and shoot | reaching the end |

**2. Who is in it?** Click a hero, an enemy and an item.

**3. How does it look and sound?** Five sets of colors and four songs.

**4. How long and how hard?** One to five levels; each one is harder than the
one before. Two boxes more: *One or two players together* and *Keep the best
scores*. Pong and Bricks have a third one: *With paddles*.

**5. Its name.** Letters, digits and `_`. The title is what the first screen
of the game shows, up to six characters.

Now press **Make the game and play**. VCS Studio writes the game, builds the
cartridge and starts it:

| Key | Does |
|---|---|
| Arrows | the joystick |
| Space | fire (and jump) |
| W A S D and left Shift | the second joystick |
| F1 | the RESET switch: start again |
| F2 | the SELECT switch: one or two players |

*Surprise me* chooses for you. *Another arrangement* draws another maze, other
ledges, other positions.

That is a complete Atari 2600 game. The cartridge file is
`build/<name>.bin` in the folder of the game; **Save the .bin...** puts a copy
where you want it.

---

## 4. A look around

When a game is open the window has two parts.

![Scene editor](img/scene-editor.png)

**On the left, the project.** From top to bottom:

| Button | What it does |
|---|---|
| Build | makes the `.bin` |
| Run | makes it and plays it inside the window |
| Check | a robot plays for ten seconds and reports whether a real console keeps up |
| Profile | where the ARM time goes, function by function |
| Stella | plays it in Stella, if you have it |
| Log | what the last build said |
| Play in a window | the built-in emulator in its own window; it starts every new build by itself |
| Save the .bin... | writes the cartridge file, or copies it to an SD card |
| Project settings | TV standard, controllers, kernel options, driver |
| Undo, Redo | 32 steps (Ctrl+Z, Ctrl+Y) |
| Guide, Video | this book and the video tutorial |

Below are the parts of the game, by kind: scenes, sprites, playfields, sound
effects, songs, phrases, logos and code. Click one to edit it. *New asset* at
the bottom adds another.

**On the right, the editor** of whatever you clicked.

*Save all* (Ctrl+S) saves everything. Build, Run and Check save by
themselves.

---

## 5. Change anything

Nothing the game maker chose is fixed. The game is made of small parts, and
every one has its editor.

### Scenes: the levels

A **scene** is one screen, or one level, of the game. Click `level1`.

- **Move something**: drag it.
- **Add something**: press *Library...* and click a drawing. A hero becomes
  the player if there is none; enemies patrol; items give points; doors and
  flags win the level. Then drag it to its place.
- **Change what it does**: click it and look at the lower right. *Moves* is
  how it moves, *Is* what happens when the hero touches it. Press the button
  to go to the next choice; the line at the bottom explains it.
- **Remove it**: *Delete*.

The things in a scene are called **actors**. The ways an actor can move:

| Moves | In words | Good for |
|---|---|---|
| static | stays there | items, doors |
| player | the joystick, eight directions | the hero of a maze |
| player_h, player_v | only sideways, only up and down | a ship at the bottom |
| platform | runs, jumps, falls, stands on ledges | the hero of a platform game |
| paddle | follows the paddle controller | a bat |
| patrol_h, patrol_v | back and forth, turns at walls | guards |
| bounce | diagonal, bounces | rocks, balls |
| chase | walks toward the nearest hero | the dangerous one |
| random | wanders | ghosts |
| fall | falls; with *Respawn* it starts again at the top | fruit, bombs |
| march | in formation, down at the edges, faster and faster | invaders |
| ball | bounces off walls and off the bats, which are the heroes | pong, bricks |
| follow_ball | the computer: up and down after the ball | the rival of pong |
| paddle_v | the paddle controller, up and down | a bat of pong |

And what an actor can be:

| Is | When the hero touches it |
|---|---|
| hero, hero2 | (the players) |
| enemy | a life is lost; a shot destroys it |
| item | points, and it disappears |
| goal | the level is won |
| decor | nothing |

**Copies** makes a row of the same actor, *Step x* and *Step y* apart.

**Hits needed** makes an enemy tough. A *Hits needed* of 10, a bigger drawing
and *Shoots: aimed* is a boss.

The upper right has the scene itself: title, colors, playfield, how it is won,
lives, time, music and the next level. **The game starts here** marks the
first one.

### Add a level

1. *New asset*, type a name such as `level4`, press *Scene*.
2. Add a hero and something to win.
3. Go to the last level and choose `level4` in *Next scene*.

**Play from this scene** starts the game at the level you are editing, which
saves playing the first three every time.

### Sprites: the drawings

Click a sprite. The grid is the drawing, eight pixels wide and up to 64 high;
click and drag to paint. Each line has a color: click the square at its side.

*Frames* are the steps of an animation. Two are enough for legs that walk.
Actors with *Animate* use them.

*Ready-made sprites...* replaces the drawing by one of the library, and *PNG strip* imports a
picture 8 pixels wide.

![The library](img/library.png)

A few habits that help:

- Eight pixels are few. Draw the outline first and look at it small, in the
  preview.
- A dark line at the bottom and a light one at the top give volume.
- Keep the hero in a color nothing else has.

### Playfields: the walls

The grid has 16 columns; the right half of the screen repeats them in a
mirror. *Rows* is how many, *Row lines* how tall each one is. 22 rows of 8
lines fill a screen.

*Template* has ready-made ones: mazes, rooms, arenas, ledges, caves, courts,
roads. *Seed* changes the ones made at random.

![Playfield templates](img/playfield-templates.png)

To draw left and right differently, choose *40 columns* and, in *Project
settings*, the asymmetric playfield. It costs something: no missiles (the shots of
a scene are small sprites then), and short marks at the height of the sprites where the two halves
differ.

### Sounds and music

A **sound effect** is a list of steps, 60 per second: the kind of tone, its
pitch and its volume. Start from the library, change some numbers, press
*Play*.

A **song** has a melody and a bass written as notes and lengths: `C5 8` is a
C for 8 frames, `- 8` a silence. MIDI files can be imported.

The console has two voices. An effect takes the bass for a moment; that is
how every game of the time did it.

---

## 6. Rules: when this, do that

Under the picture of a scene is the list of **rules**. Each one is a sentence:
*when* something happens, *do* something. Press *Add rule* and choose both
halves.

**A key and a door.** Put a key and a door in the scene (the door as *decor*,
over the only way out) and add:

> when the hero touches **key**, remove **key**
> when the hero touches **key**, remove **door**

**A door that opens when the coins are gone**

> when few are left of **coins**: 0, remove **door**

**An extra life**

> when the score reaches 500, add lives 1

**It gets harder**

> when every 15 seconds, change speed of **guards** 1

**More enemies all the time**

> when every 10 seconds, bring in **ghost**, anywhere

**The enemy that wakes up**

> when the hero touches **alarm**, change moves of **guard** to chase
> when the hero touches **alarm**, play sound **alarm**

**A power-up**

> when the hero touches **potion**, change look of **hero** to giant
> when the hero touches **potion**, change speed of **hero** 1

**A boss with an ending**

> when a shot destroys **boss**, go to scene **ending**

**Hurry**

> when seconds left are 10, show message HURRY

Rules run from first to last, up to 16 in each scene. *Remove* takes away
every actor with that name, except when the rule is about the very one that
was touched or shot. The complete list is in the
[scene guide](rad.md#rules-when-this-do-that).

---

## 7. Two players

![Two players](img/two-players.png)

### Together

In the game maker, *One or two players together*. In a scene of your own,
press *Players* until it says `coop`: VCS Studio adds a second hero, a copy of
yours in light blue. Drag it to where it should start.

The title screen then says `1 PLAY`. SELECT, or the joystick to a side,
changes it to `2 PLAY`; player 2 can also simply press fire. With one player
the second hero is not there.

Both share the score and the lives. Enemies chase the one that is nearer.

### Against each other

*Players: versus*. There are always two, and it works differently:

- each one has a score, on the left and on the right of the screen (up to 99);
- nobody loses lives. When one is hit, by the other's shot or by an enemy,
  **the other one gets the points** and the one hit starts again from its
  place. How many points is *Points* of the hero that was hit; 1 if you leave
  it at 0;
- items give their points to whoever takes them;
- *Win when: score* ends the game when somebody reaches the *Win score*. With
  *Time*, the higher score wins when time runs out.

The *Duel* of the game maker is made this way: open it to see how.

The second joystick is W A S D and left Shift on the keyboard, or a second
game controller.

---

## 8. Levels that scroll

A level can be taller than the screen. The playfield is the map, and the
screen is a window that moves over it.

![A level that scrolls](img/scene-scroll.png)

### Make one

1. Click the playfield and raise *Rows*. The screen shows about 20 rows of 8
   lines; 60 rows are three screens. For very long levels use *Row lines* 16.
   The lines of a row must be 2, 4, 8, 16, 32 or 64.
2. In the scene, press *Scrolls*:

| Scrolls | The camera | For |
|---|---|---|
| none | does not move | everything on one screen |
| up | climbs by itself, from the bottom of the map | flying, shooting |
| down | goes down by itself, from the top | falling, diving |
| follow | goes with the hero | climbing, exploring |

3. *Look at line*, under the picture, moves the window over the map (the mouse
   wheel does too). Put your actors along the way.

*Scroll speed* is in lines per 16 frames: 16 is one line each frame, 8 half a
line. Most games feel right between 6 and 12.

### Sideways

A level that goes to the right is made of several playfields side by side:

1. In *Project settings* choose the asymmetric playfield, of 40 columns.
2. Draw two or more playfields with *40 columns* and the same rows. The last
   column of one touches the first column of the next.
3. In the scene, press *Scrolls* until it says `follow_side` (the camera goes
   with the hero) or `right` (it goes by itself), and choose the *Screens* from
   left to right. *One screen more* adds one, up to eight.
4. *Look at pixel*, under the picture, walks along the level.

![A level of several screens](img/scene-side.png)

With *Falling to the bottom costs a life* the holes of the ground are pits. The
game goes on from the last ground before the hole. *Run* and *Flight*, of the
game maker, are two games of this kind to look at.

### How it behaves

- With `up` and `down` the hero travels with the screen. If a wall pushes it
  out, it loses a life and goes on from there, not from the start.
- What the screen leaves behind is gone. So `collect_all` means *all that is
  still ahead*, and the usual way to win is **reach_end**.
- Enemies sleep until the screen is about to reach them. Place them freely.
- With `follow`, win with a *goal* at the far end.
- With two players and `follow`, the camera stays between both and neither can
  leave the screen.

Up and down the picture moves line by line. Sideways it moves four pixels at a
time, because that is how wide a block of the playfield is.

---

## 9. The best scores

![Entering initials, and the table on the title screen](img/best-scores.png)

Tick *Keep the best scores* in the game maker or in a scene (one is enough for
the whole game). From then on:

- when a game ends with one of the five best scores, the player writes three
  initials: up and down change the letter, fire goes to the next;
- the title screen shows the table after five seconds;
- the scores stay in an **AtariVox** or a **SaveKey** plugged into the right
  port, also with the console off.

Without one of them the game works the same, and the table lasts until the
console is turned off. The built-in emulator has one always plugged in and
keeps its memory in a file next to the game, `<name>.bin.eep`.

The memory of a SaveKey is shared by all games. If you publish yours, ask in
the AtariAge forums for a range of your own and write it in `project.toml`, as
`save_base`.

**With two joysticks** there is no free port for the SaveKey: the second one
uses the right port. The table then lasts until the console is turned off.

---

## 10. A small game in C

Everything so far was made without code. This chapter writes a game in C, 30
lines, to see that it is not so different. If you have never programmed,
follow it slowly: every line is explained.

The game: a ship at the bottom catches falling stars.

### Create it

1. On the start menu: *CDFJ*, and *Start from an example*. Name `stars`, example `blank`,
   *Create game*.
2. *New asset*: type `star`, press *Sprite*, then *Ready-made sprites...* and
   click the star.
3. *New asset*: type `coin`, press *SFX*, then *coin* in the library row.
4. *Save all*.
5. Click `game.c`, select everything (Ctrl+A) and write this:

```c
#include "assets.h"

int x = 76, star_x = 40, star_y = 20, score;

void on_init(void)
{
    set_pf_color(COLOR(12, 3));
    pf_mode(PF_REFLECT, 0);
    pf_rows(180, 10, 0xFFFF);
}

void on_vblank(void)
{
    if (joy_left(0) && x > 8) x -= 2;
    if (joy_right(0) && x < 144) x += 2;

    star_y += 2;
    if (star_y > 170) star_y = 20;

    if (collide(x, 170, 8, 8, star_x, star_y, 8, 8)) {
        score++;
        sfx_play(SFX_COIN);
        star_x = 16 + rand8() / 2;
        star_y = 20;
    }

    sprite_draw(SPR_SHIP, x, 170, 0);
    sprite_draw(SPR_STAR, star_x, star_y, 0);
    number48_draw(2, score, 3, COLOR(1, 7), 1);
}
```

6. Press **Run**.

![The game in C](img/stars.png)

### What it says

`#include "assets.h"` brings in the runtime and the names of your assets: the
sprite `star` is `SPR_STAR`, the sound `coin` is `SFX_COIN`.

`int x = 76, ...` are the **variables**, the memory of the game: where the
ship is, where the star is, how many were caught.

`on_init()` runs once, when the console is turned on. It chooses the color of
the playfield (`COLOR(hue, brightness)`, 0 to 15 and 0 to 7), makes the right
half a mirror of the left one and draws the ground: 10 lines from line 180
down, all columns on.

`on_vblank()` runs 60 times a second. Everything that moves is here:

- `joy_left(0)` asks whether joystick 0 points left. If so, and the ship is
  not at the edge, `x` goes down by 2.
- The star goes down 2 lines each time. Past line 170 it starts again.
- `collide(...)` takes two boxes (x, y, width, height) and says whether they
  touch. If they do: one more point, a sound, and the star goes to another
  place. `rand8()` is a number from 0 to 255 at random.
- Three calls draw the picture of this frame: the ship, the star and the
  score. **Drawing is not permanent**: what you do not draw this time is not on
  the screen.

### Make it yours

Try one at a time, pressing *Run* after each:

- Faster: `star_y += 3`.
- Faster as you score: `star_y += 2 + score / 8;`
- Lose: count the stars that reach the ground in a new variable `missed`, and
  when it is 3, set `score = 0; missed = 0;`.
- Two stars: `star2_x` and `star2_y`, and the same lines again. When you want
  five, it is time for an **array** and a `for`, as in
  [your first game in C](tutorials/01-first-game.md).

Dividing by 2, 4, 8 or 16 is quick. Dividing by other numbers is slow on this
ARM and the build warns you.

The [cookbook](cookbook.md) has short recipes for almost everything: walls,
shots, gravity, levels, music, speech.

### C and scenes together

You do not have to choose. In a game made of scenes, *Add C code* (under
*Code*) writes a `game.c` with one function, `on_scene_event()`. The engine
calls it when something happens, and you decide:

```c
int on_scene_event(int event, a26_actor *a, a26_actor *b)
{
    if (event == EV_PICKUP && scene_time() < 10) {
        scene_add_score(50);            /* double or nothing at the end */
    }
    return 0;                           /* 0: the engine does its part too */
}
```

The [scene guide](rad.md#your-own-rules-in-c-on_scene_event) has every event
and call, and [a boss with three phases](tutorials/07-boss.md) uses them step by
step.

---

## 11. Build, play, check

What happens when you press **Build**:

1. the drawings, sounds and scenes become C tables;
2. **cc2600** compiles the kernel and lays out the cartridge;
3. the ARM compiler compiles the engine, the tables and your code;
4. both halves are joined into a 32 KB file, `build/<name>.bin`.

It takes a second or two. If it stops, the *Log* says why, and a click on an
error opens the file at that line.

**Play in a window** is the [built-in emulator](player.md): sound, two game
controllers, full screen (F11), pictures (F12). Leave it open: it starts every
new build.

**Check** answers the important question, *will it work on a real console?*

```
  scanlines      262..262 (want 262)  ok
  ARM VBLANK     15171 instructions, 68% of the Harmony budget
                 peak at frame 33, typical 15171 (68%)
  ARM RAM        1384 of 2048 bytes for variables (the stack uses the rest)
```

- **scanlines** must be 262 (312 for PAL). Another number rolls the picture on
  a real TV.
- **ARM VBLANK** must stay under 100%. An emulator does not notice; a console
  does. Over 100%: fewer actors, fewer different things on the screen at once,
  or *Profile* to see what costs.

---

## 12. The same, from a terminal

Everything has a command. Some people never open the window. These are the ones for
every day; [commands and options](commands.md) has them all.

```
a26 make caves --game maze --hero cat --enemy bat --levels 4 --out caves.bin
a26 make twins --game river --two-players --save-scores
a26 make list                     # kinds of games
a26 library list                  # sprites, sounds, songs

a26 new mygame --template rad     # a project from an example
cd mygame
a26 play                          # build and play
a26 watch                         # build at every change; leave a26 play open
a26 check
a26 export ~/mygame.bin
a26 shot picture.png --frames 200 # a screenshot
```

A project is a folder with text files, so it works well with git:

```
mygame/
  project.toml        settings
  assets/*.json       scenes, sprites, playfields, sounds, songs
  src/*.c             your code, if any
  build/              what the build makes; you can delete it
```

---

## 13. On a real console

You need a cartridge that takes files: a **Harmony**, a **Harmony Encore** or
a **PlusCart**. (Cartridges that only take plain 2 to 32 KB ROMs do not have
the ARM and will not run these games.)

1. **Check** first.
2. Put the SD card in the computer. *Save the .bin...*, then *Copy to a
   cartridge SD card*; or `a26 flash /media/you/CARD`.
3. Put the card in the cartridge and choose the game.

**NTSC or PAL.** America and Japan use NTSC, Europe mostly PAL. A game made
for one shows wrong colors, or a rolling picture, on the other. *Project
settings, TV standard* changes it; build again and look at the bottom of the
levels, because PAL has more lines.

**Controllers.** Joystick by default. *Project settings* has paddles and
keypad. The AtariVox or SaveKey goes in the right port, so a game for two
joysticks cannot use it while both play.

**The driver.** The first 2 KB of the cartridge are the CDFJ driver. The
original one comes with the SDK; [Open CDFJ](drivers.md) can be installed
separately.

---

## 14. Let it speak

An **AtariVox** is a voice synthesizer for the right port. *New asset*, type a
name, *Phrase*, and write what it says in English. In a scene, a rule can say
it (*do: say*); in C, `avox_say(PHRASE_HELLO)`.

With a WAV file in the phrase, consoles without an AtariVox say it through the
TV, in the voice of the recording, roughly. About 3 KB per second. The
[speech tutorial](tutorials/04-atarivox-speech.md) has the details.

---

## 15. When something goes wrong

### Messages of the build

| It says | It means |
|---|---|
| `no sprite named "ghost" (sprites: gem, guard, hero)` | the scene uses a drawing that is not in the project. Choose another in *Sprite*, or add it with *Library...* |
| `players "coop" needs an actor with the role "hero2"` | two players, but only one hero. *Library...*, a hero, and *Is: hero2* |
| `scrolling needs a playfield` | choose one in *Playfield*, or *Scrolls: none* |
| `"map" is 160 lines high and the arena 163: nothing to scroll` | add rows to the playfield |
| `win "reach_end" is for scroll "up", "down" or "right"` | use a *goal* actor, or another way to win |
| `playfield "x" has 40 columns but the project uses the symmetric playfield` | *Project settings*, playfield asymmetric; or draw it in 16 columns |
| `CDFJ display data full` | too much for the 4 KB of the picture: fewer visible lines in *Project settings*, or turn off missiles or line colors |
| `region ... overflowed` | the cartridge is full: fewer levels, songs or phrases |
| `'x' undeclared` | a name in your C that nothing defines; look for a typing mistake in the line it marks |
| `Open CDFJ is not installed` | *Project settings*, driver original; or `a26 driver install` |

### Things that look wrong

| You see | Why | What to do |
|---|---|---|
| something flickers | three or more sprites on the same lines | separate them vertically; or a row 16, 32 or 64 pixels apart, which counts as one |
| the hero goes through walls | *Stops at walls* is off, or the wall is *decor* | tick it; walls must be drawn in the playfield |
| the hero cannot move | it starts inside a wall | drag it to a free place |
| a shot of `missile_draw()` does not appear | the project uses 40 columns, or its missiles are off | 16 columns, missiles on; or `sprite_draw()`, as scenes do |
| three shots instead of one | a shot at the height of a row of copies is copied too; the console does that | it lasts a few lines |
| short marks at the height of the sprites, with 40 columns | the console has no time to change both halves on the lines where a sprite begins | make both halves equal there, or use 16 columns |
| marks at the left edge | known: lines where sprites are placed do not blank the first 8 pixels | a black background hides them |
| the picture rolls | not 262 lines, or an NTSC game on a PAL TV | *Check*, *TV standard* |
| fine in the emulator, jumps on the console | the ARM runs out of time | *Check*, and stay under 100% |
| no sound | volume 0, or `M` pressed in the player | `M`, `+` |
| nothing happens on the title screen | the window with the game is not active | click it, then Space |

### Ask for help

Open an [issue](https://github.com/cruzjomx/vcs-studio/issues) with what
`a26 doctor` and `a26 check` print, and the project folder in a zip if you can.

---

## 16. Questions

**Can I sell my game?** The games you make are yours. The runtime that goes
inside the cartridge is GPL-3.0: read what that asks of you in the
[license](https://github.com/cruzjomx/vcs-studio/blob/main/LICENSE), and ask
the authors of the CDFJ driver, before you sell cartridges.

**How big can a game be?** 32 KB. A game of the maker with five levels leaves
about 4 KB free; without the scene engine there is more room.

**How many levels?** Up to 32 scenes.

**Can I change the title screen?** The text and the colors in the scene. For
a drawn title, make a *Logo* (48 pixels wide) and draw it from C.

**Does it work on Windows or Mac?** Not yet: Linux only. On Windows it can be
built inside WSL with Ubuntu, which has not been tested.

**Do I need Stella?** No, but it is a good second opinion.

**Why C and not BASIC?** batari Basic is a fine tool and has many more
examples. This SDK is for the cartridges with an ARM, where C gives you more
sprites, longer programs and speech.

---

## 17. Words

| Word | Meaning |
|---|---|
| actor | one thing in a scene: hero, enemy, item... |
| arena | the box the actors stay in |
| ARM | the processor in the cartridge; it runs your game |
| asset | a part of the game that is not code: drawing, sound, level |
| band | a group of lines with its own two sprites; the SDK makes them |
| `.bin`, ROM | the cartridge file |
| CDFJ | the kind of cartridge: an ARM plus fast data for the picture |
| frame | one picture; 60 a second (50 in PAL) |
| kernel | the small program that draws the picture line by line |
| missile, ball | small rectangles of the console, used for shots |
| NTSC, PAL | the TV systems of America and Europe |
| playfield | walls and ground, made of blocks |
| scanline | one line of the TV |
| scene | one screen or level |
| SaveKey, AtariVox | memory (and voice) for the right port |
| TIA | the chip of the console that makes picture and sound |

---

## 18. On one page

**VCS Studio**: Ctrl+S save, Ctrl+Z undo, Ctrl+Y redo. In the code editor Tab
completes a name.

**The player**: arrows and Space; W A S D and left Shift; F1 RESET, F2 SELECT,
P pause, Tab fast, F11 full screen, F12 picture, Esc leaves.

**C, the twenty calls you will use most**

| Call | Does |
|---|---|
| `joy_left(p)`, `joy_right`, `joy_up`, `joy_down` | joystick p (0 or 1) |
| `fire_pressed(p)` | fire, once per press |
| `sprite_draw(SPR_X, x, y, frame)` | draws a sprite in this frame |
| `missile_draw(m, x, y, height)` | draws a missile (0, 1) or the ball (2) |
| `collide(x1,y1,w1,h1, x2,y2,w2,h2)` | do two boxes touch? |
| `set_background(c)`, `set_pf_color(c)` | colors, `COLOR(hue, brightness)` |
| `pf_load(pf_x, PF_X_ROWS, PF_X_HEIGHT, y)` | draws a playfield; it stays |
| `pf_hit(x, y)`, `pf_hit_box(x,y,w,h)` | is there a wall? |
| `pf_clear()` | removes the playfield |
| `text48_draw(y, "TEXT", c, size)` | six characters, centered |
| `number48_draw(y, n, digits, c, size)` | the same with a number |
| `sfx_play(SFX_X)` | a sound effect |
| `music_play(SONG_X)`, `music_stop()` | a song |
| `rand8()` | 0 to 255 at random |
| `state_go(s)`, `state_now()`, `state_frames()` | title, game, game over |
| `scene_start(SCENE_X)`, `scene_run()` | the scene engine |

---

Next: [scenes in depth](rad.md), [recipes](cookbook.md), the
[reference of the runtime](reference.md) or the [manual](manual.md).

(c) 2026 JCV Games
