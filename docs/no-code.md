# Making a game without code

From nothing to a cartridge file (`.bin`) with the mouse. The game is made
of scenes, sprites and sounds; there is no program to write.

## 1. Make it

Open **VCS Studio** and choose **CDFJ**, the cartridge with an ARM. The page that
opens is the game maker (the plain cartridges have [another one](classic.md)):

![The game maker](img/game-maker.png)

1. **What kind of game?** The fifteen kinds are below.
2. **Who is in it?** Click the hero, the enemy and the item.
3. **How does it look and sound?** A set of colors and a song.
4. **How long and how hard?** One to five levels; each level is harder than
   the one before. Tick *One or two players together* and *Keep the best
   scores* if you want them. The games with a ball have *With paddles* too.
5. **Its name.**

The picture on the right is the first level as it will be. *Another
arrangement* draws other mazes, ledges and positions; *Surprise me* chooses
everything.

**Make the game and play** writes the game, builds it and starts it:
arrows move, Space is fire (and jump), F1 is RESET.

![The fifteen kinds of games](img/maker-games.png)

| Kind | How it is played | How a level is won |
|---|---|---|
| Maze | walk the corridors | collect everything |
| Invaders | left, right and shoot | destroy the formation before it lands |
| Platform | run and jump between ledges | collect everything |
| Catch | left and right | reach the score; the falling things speed up near the end |
| Hunt | walk and shoot where you look | destroy every enemy |
| Survive | fly and shoot | stay alive until time runs out |
| River | fly up a river that scrolls, shoot | reach the end |
| Climb | jump up a tower three screens high | touch the coin at the top |
| Duel | two players, shoot where you look | the first to five hits |
| Crossing | walk through the traffic | reach the house |
| Pong | up and down; against the computer or a friend, paddles if you have them | the first to five points |
| Bricks | keep the ball in play, with the joystick or a paddle | break the whole wall |
| Race | an endless road full of cars | hold on until time runs out |
| Run | run and jump to the right, over pits and guards, up to seven screens | touch the flag |
| Flight | fly along a cave that scrolls, shoot | reach the end |

## 2. Change it

The game opens in the editor. Nothing the maker chose is fixed:

- **Move things**: click `level1` under *Scenes* and drag the actors.
- **Add things**: *Library...* and click a sprite. Heroes become the player
  if there is none, enemies patrol, items give points, doors and flags win
  the scene. Then drag it to its place.
- **Change what they do**: select an actor; *Moves* is how it moves, *Is*
  what touching it does. The line at the bottom explains the choice.
- **Draw**: click a sprite and paint it, or replace it from the library.
- **Add levels**: *New asset*, type a name, *Scene*. In the last level
  choose the new one in *Next scene*.
- **Undo** and **Redo** (Ctrl+Z, Ctrl+Y) work in every asset editor.

**Play from this scene** starts at the level you are editing.

![The library](img/library.png)

## 3. Your own rules

Under the picture of the scene is the list of rules: *when* something
happens, *do* something. A key and a door:

> When the hero touches **key** → remove **key**
> When the hero touches **key** → remove **door**

Both rules run, first to last. *Remove* takes every actor of that name; when
the rule is about the same name it was started by, only the one touched.

More ideas:

| When | Do |
|---|---|
| the score reaches 500 | add lives 1 |
| every 15 seconds | bring in **ghost**, anywhere |
| few are left of **coins**: 2 | change speed of **guards** +1 |
| seconds left are 10 | show message HURRY |
| a shot destroys **boss** | go to scene **ending** |
| the hero touches **potion** | change look of **hero** to giant |

Every condition and action is in the [scene guide](rad.md#rules-when-this-do-that).

## 4. Two players, long levels, best scores

In the *Scene* part of the editor:

- *Players*: `coop` (one or two together, chosen on the title screen) or
  `versus` (two, each with a score). A second hero appears; drag it to its
  place.
- *Scrolls*: `up`, `down` or `follow`, for a playfield taller than the screen,
  and `right` or `follow_side` for several screens side by side. *Look at line*
  (or *pixel*) walks along the level.
- *Brick width*: the walls break when a ball hits them.
- *Keep the best scores*: the table of the five best, with initials, in an
  AtariVox or SaveKey.

The guide has a chapter on each: [two players](guide.md#7-two-players),
[levels that scroll](guide.md#8-levels-that-scroll),
[best scores](guide.md#9-the-best-scores).

## 5. Take the .bin

**Play in a window** opens the game in the [built-in emulator](player.md),
and **Save the .bin...** builds the game and writes the cartridge where you
say. That file plays in Stella and on a console with a Harmony or
PlusCart; *Copy to a cartridge SD card* puts it on the card. **Check**
plays the game with a robot and says whether a real console keeps up.

## From the command line

```
a26 make list                                       # kinds of games
a26 make caves --game maze --hero cat --enemy bat --item star \
         --levels 4 --difficulty hard --colors lava --out caves.bin
a26 make twins --game river --two-players --save-scores
a26 make wall --game bricks --paddles
a26 library list                                    # sprites, sounds, songs
a26 export ~/caves.bin                              # inside a project
```

## When you want more

*Add C code* (under *Code*) writes a small `game.c` that runs the same
scenes and has a function, `on_scene_event()`, for what rules cannot say.
See the [scene guide](rad.md) and the [cookbook](cookbook.md).

---
(c) 2026 JCV Games
