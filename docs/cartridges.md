# Which cartridge?

VCS Studio starts with one question: what kind of cartridge are you going to
make? This page helps to answer it. There is no wrong answer: the drawings,
sounds and songs are the same files in all of them.

![The start menu of VCS Studio](img/start-menu.png)

| Cartridge | RAM | In the C code | Runs the game |
|---|---|---|---|
| **4K** | 128 bytes | nothing to do, there is one bank | the 6507 of the console |
| **8K** (F8) | 128, or 256 with Superchip | `bank1` | the 6507 |
| **16K** (F6) | 128, or 256 with Superchip | `bank1` to `bank3` | the 6507 |
| **32K** (F4) | 128, or 256 with Superchip | `bank1` to `bank7` | the 6507 |
| **CDFJ** (32K) | 2 KB for C, 4 KB for the screen | ordinary C | an ARM processor inside the cartridge |

The first four are **VCS Studio Classic**, the cartridges of the seventies and
eighties. The last one is **VCS Studio CDFJ**, a cartridge of today.

## Choose Classic if...

- you want to **learn how the console works**. A Classic game is a short C
  program that runs on the machine itself. Start with 4K.
- it has to work **anywhere**: every flash cartridge, every emulator, a
  cartridge with a plain EPROM.
- the game is one screen, or many separate ones, with **two moving things at
  once**, or seven lanes with one, two or three in each.

## Choose CDFJ if...

- there have to be **many sprites** on the screen, a color on every line, or
  levels that scroll.
- you want to **make the game without code**: scenes, actors and rules exist
  only here, because an engine like that needs the ARM.
- you want digital voice.
- the people who will play it have a Harmony, a Melody or a PlusCart, or an
  emulator such as Stella.

## Side by side

| | Classic | CDFJ |
|---|---|---|
| Sprites | 2, of up to 3 copies each; or one and [seven lanes](classic.md#5-seven-lanes) | up to 48 in a frame, two or three per line |
| Shots | 2 missiles and a ball | the same, or sprites |
| Height of a dot | 2 lines | 1 line |
| Playfield | 32 x 22 blocks, mirrored or not, a color per row | any height, 32 or 40 columns, a color per line |
| Score | six digits, or a text of six letters | text anywhere, 48 pixels wide |
| Sound | an effect and a song with two voices | the same, and digital voice |
| AtariVox and SaveKey | phrases, the best score | phrases, tables with initials |
| Scrolling | no | up, down and sideways |
| Paddles | yes | yes |
| Keypad | no | yes |
| Without code | the game maker writes the C for you | scenes and rules |
| Time per frame | about 2300 cycles | about 20000 ARM instructions |

## 4K, 8K, 16K or 32K?

Start with the smallest one that does the job. The size is a setting: open
*Project settings*, press *Size* and build again. Nothing else changes, because
a bigger cartridge has everything a smaller one has.

As a guide, a finished game of one screen fits in 4K with a third of it free.
Each more sprite frame takes about 10 bytes, a playfield 66, an effect 30, a
song 100 to 300. When the build says that a bank is full, take the next size.

The 6507 sees 4 KB at a time. The bigger cartridges have several **banks** of
4 KB and switch between them; `cc2600`, the compiler, writes the code that
does it. The guide of Classic explains [how to use them](classic.md#10-banks-more-than-4k).
In 16K and 32K the drawings take as many of them as they need.

## Superchip?

It is a chip of 128 bytes of RAM that some cartridges carried. It doubles the
memory, which on this machine is a lot. Turn it on if the variables do not fit
or if the game changes the playfield (breaking bricks, digging, painting):
that needs a copy of it in RAM.

It exists for 8K, 16K and 32K, not for 4K. Every flash cartridge and emulator
knows it.

## Changing your mind

| From | To | How |
|---|---|---|
| any Classic | any other Classic | *Project settings*. Going down works if the game fits |
| Classic | CDFJ, or the other way | a new project. Copy the files of `assets/`; the C code is different |

---
(c) 2026 JCV Games
