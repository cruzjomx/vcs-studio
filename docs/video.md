# Video tutorial

<video src="../video/vcs-studio-tutorial.mp4" controls width="100%"></video>

From the download to three finished games, in five minutes. It has no sound; the subtitles say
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

- 0:29 Open VCS Studio. It asks for the kind of cartridge. CDFJ needs no code: it is the last one.
- 0:35 First, the kind of game. There are ten; the picture shows each one.
- 0:42 Then who is in it: the hero...
- 0:45 ...the enemy, and what to collect.
- 0:49 A set of colors and a song.
- 0:54 How many levels, how hard, and whether to keep the best scores.
- 0:59 Give it a name.
- 1:02 Press Make the game and play.
- 1:04 VCS Studio writes the game, builds the cartridge and starts it. No code.
- 1:09 Space starts. The arrow keys are the joystick.

## 3. Change it (1:17)

- 1:17 Now change it. This is the first level: everything can be moved.
- 1:21 Drag a guard to another place.
- 1:24 Library adds more things. A heart, for instance.
- 1:29 It appears in the middle. Drag it to a corridor.
- 1:33 Moves is how it moves. Is, what touching it does: an item gives points.
- 1:38 Players and Scrolls make games for two, and levels taller than the screen.
- 1:43 Play from this scene builds the game and starts at this level.

## 4. A small game in C (1:52)

- 1:52 Now a small game in C: a ship that catches stars. CDFJ, and Start from an example.
- 1:58 Name it, choose blank and press Create game.
- 2:04 It needs two things. New asset: a sprite called star.
- 2:09 Draw it here, or take a ready-made one.
- 2:13 And a sound called coin, from the library.
- 2:18 Click game.c and write the game: 30 lines.
- 2:24 on_init runs once: the color of the ground, and the ground.
- 2:28 on_vblank runs 60 times a second: the joystick moves the ship...
- 2:32 ...the star falls, and starts again at the top...
- 2:36 ...when they touch: a point, a sound and another star...
- 2:40 ...and the picture of this frame: the ship, the star, the score.
- 2:45 Press Run.
- 2:49 It is a game. Move under the star to catch it.

## 5. Build the .bin (2:58)

- 2:58 Build makes the cartridge file. The log says what happened.
- 3:05 Check plays the game with a robot and measures it.
- 3:11 262 lines and under 100% of the budget: inside the limits of a real console.
- 3:16 Save the .bin puts the file where you want it, or on the SD card of a cartridge.

## 6. Play it (3:22)

- 3:22 The file is an ordinary cartridge image of 32 KB. a26 play opens it in the built-in emulator.
- 3:28 Any emulator with CDFJ support plays it too, and so does a Harmony or a PlusCart.
- 3:34 Everything in VCS Studio is also a command. A game for two, with a river that scrolls:
- 3:43 F2 is SELECT: two players. The second one uses W A S D and left Shift.

## 7. A 4K cartridge (3:57)

- 3:57 VCS Studio also makes plain cartridges, without an extra processor. The smallest: 4K.
- 4:02 Choose a kind of game. The picture is the cartridge itself, already running.
- 4:08 Another enemy, other colors, another arena.
- 4:14 Its name, and Make the game and play.
- 4:21 It runs on the console itself, with 128 bytes of memory.
- 4:29 And this is its program: a hundred lines of C, to read and to change.
- 4:39 Check measures its time and what is left of the memory and of the 4K.
- 4:45 Bigger cartridges, more memory, C from the first line: it is all in the guide of Classic.

---
(c) 2026 JCV Games
