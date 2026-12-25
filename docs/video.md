# Video tutorial

<video src="../video/vcs-studio-tutorial.mp4" controls width="100%"></video>

From the download to two finished games, in four minutes. It has no sound; the subtitles say
what happens. *Video* in VCS Studio, or `a26 docs video`, opens it in your
video player. The file comes with the package
(`/usr/share/vcs-studio/docs/video/vcs-studio-tutorial.mp4`); in the
repository it is [docs/video/vcs-studio-tutorial.mp4](video/vcs-studio-tutorial.mp4).

What it says, with the time of each step:

## 1. Install (0:05)

- 0:05 The package was downloaded from github.com/cruzjomx/vcs-studio/releases.
- 0:09 Install it with apt. The ./ in front of the name matters: it is a file.
- 0:15 apt also installs what it needs, such as the ARM compiler. That takes some minutes the first time.
- 0:21 Ask a26 doctor whether everything is in place.
- 0:26 Every line says ok: ready to make games.

## 2. Make a game with clicks (0:29)

- 0:29 Open VCS Studio. The first page makes a game with clicks.
- 0:33 First, the kind of game. There are ten; the picture shows each one.
- 0:41 Then who is in it: the hero...
- 0:43 ...the enemy, and what to collect.
- 0:47 A set of colors and a song.
- 0:52 How many levels, how hard, and whether to keep the best scores.
- 0:56 Give it a name.
- 1:00 Press Make the game and play.
- 1:02 VCS Studio writes the game, builds the cartridge and starts it. No code.
- 1:07 Space starts. The arrow keys are the joystick.

## 3. Change it (1:14)

- 1:14 Now change it. This is the first level: everything can be moved.
- 1:19 Drag a guard to another place.
- 1:22 Library adds more things. A heart, for instance.
- 1:27 It appears in the middle. Drag it to a corridor.
- 1:30 Moves is how it moves. Is, what touching it does: an item gives points.
- 1:35 Players and Scrolls make games for two, and levels taller than the screen.
- 1:40 Play from this scene builds the game and starts at this level.

## 4. A small game in C (1:50)

- 1:50 Now a small game in C: a ship that catches stars. Start from an example.
- 1:55 Name it, choose blank and press Create game.
- 2:01 It needs two things. New asset: a sprite called star.
- 2:05 Draw it here, or take a ready-made one.
- 2:10 And a sound called coin, from the library.
- 2:15 Click game.c and write the game: 30 lines.
- 2:20 on_init runs once: the color of the ground, and the ground.
- 2:25 on_vblank runs 60 times a second: the joystick moves the ship...
- 2:29 ...the star falls, and starts again at the top...
- 2:33 ...when they touch: a point, a sound and another star...
- 2:37 ...and the picture of this frame: the ship, the star, the score.
- 2:41 Press Run.
- 2:46 It is a game. Move under the star to catch it.

## 5. Build the .bin (2:54)

- 2:54 Build makes the cartridge file. The log says what happened.
- 3:01 Check plays the game with a robot and measures it.
- 3:08 262 lines and under 100% of the budget: inside the limits of a real console.
- 3:13 Save the .bin puts the file where you want it, or on the SD card of a cartridge.

## 6. Play it (3:18)

- 3:18 The file is an ordinary cartridge image of 32 KB. a26 play opens it in the built-in emulator.
- 3:24 Any emulator with CDFJ support plays it too, and so does a Harmony or a PlusCart.
- 3:30 Everything in VCS Studio is also a command. A game for two, with a river that scrolls:
- 3:39 F2 is SELECT: two players. The second one uses W A S D and left Shift.

---
(c) 2026 JCV Games
