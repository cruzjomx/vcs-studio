# Sound and music

The TIA has two channels. Each has a waveform (AUDC, 0-15), a frequency
divider (AUDF, 0-31: higher is lower in pitch) and a volume (AUDV, 0-15).
The runtime writes all six registers once per frame, in VBLANK.

## Effects

An effect is a list of register values, one per frame:

```json
{ "type": "sfx", "name": "laser",
  "frames": [[4, 2, 12], [4, 3, 11], [4, 4, 10], [4, 6, 8], [4, 8, 6], [4, 10, 4], [4, 12, 2]] }
```

Useful waveforms:

| AUDC | Sound |
|---|---|
| 4, 5 | pure tone (high) |
| 12, 13 | pure tone, three times lower |
| 6, 10 | bass tone |
| 8 | white noise (explosions) |
| 1, 2, 3, 7, 9, 15 | buzzy, engine-like |

`sfx_play(SFX_LASER)` starts it on channel 1; a new effect replaces the one
playing. In VCS Studio, the effect editor plots volume and pitch and plays
the effect as you edit it.

## Music

```json
{
  "type": "song", "name": "theme", "volume": 8, "loop": true,
  "envelope": [15, 13, 11, 10, 9, 8],
  "melody": [["E5", 8], ["G5", 8], ["A5", 8], ["G5", 8], ["-", 8]],
  "bass":   [["C3", 32], ["A2", 32]]
}
```

`music_play(SONG_THEME)` plays the melody on channel 0 and the bass on
channel 1. When an effect starts, it takes channel 1 and the bass pauses
until it ends. This is the Space Hive arrangement: the music stays on the
TIA oscillators, which do not hum when the ARM is busy.

The TIA cannot play every note in tune. The asset compiler picks, for each
note, the closest of the pure tone modes for your TV standard. Melodies in
octaves 4-6 and bass lines in octaves 2-3 sound best; try the preview and
move a phrase up or down an octave if a note is far off.

## Patterns, transposition, MIDI

A song can be built from patterns played in an order, each entry with an
optional transposition (`"order": ["A", "A+5", "B", "A"]`, see
[asset formats](../assets.md)). In VCS Studio, the song editor has a button
per pattern, the order as one line of text, and transpose buttons for the
melody and bass of the current pattern.

To start from a MIDI file: `a26 import song theme.mid`, or *Import* in the
song editor. Simple tunes come out well; for dense arrangements choose the
channels with `--melody 2 --bass 3` and thin out the result.

## Doing it yourself

`audio_set(ch, audc, audf, audv)` overrides a channel for the next frame,
for engine sounds that follow the game state:

```c
audio_set(0, 2, 31 - speed, speed > 0 ? 6 : 0);
```

---
(c) 2026 JCV Games
