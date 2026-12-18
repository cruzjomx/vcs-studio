# Saving high scores

The AtariVox and the SaveKey carry a 32 KB EEPROM (24LC256) that every game
shares. Your game gets a range of it.

## 1. Choose your range

Set `save_base` in `project.toml` to the first byte of the range allocated
to your game (AtariAge keeps the allocation list; ask there before release).
All offsets in the API are relative to it.

```toml
[atarivox]
enabled = true
save_base = 0x3000
```

## 2. Load at power-up, save at game over

```c
static uint32_t best[3];

void on_init(void)
{
    hiscore_load(0, best, 3);        /* 12 bytes at save_base */
}

static void game_over(uint32_t score)
{
    if (hiscore_insert(best, 3, score) >= 0) hiscore_save(0, best, 3);
}
```

Transfers are asynchronous: `hiscore_load()` returns at once and fills the
table a frame or two later. Show the table after `save_busy()` turns false.
`save_ok()` tells whether an EEPROM answered: with no device, the table keeps
the values it had.

## 3. Your own data

```c
struct { uint8_t level, options; uint16_t coins; } progress;

save_write(16, &progress, sizeof progress);
...
save_read(16, &progress, sizeof progress);
```

Up to 64 bytes per call. Each transfer of up to 16 bytes uses one frame with
a blank screen, so save at moments when a blink does not matter (game over,
level end). Writes never cross a 64-byte EEPROM page in one go and the runtime
waits a frame between writes for the 5 ms write cycle.

## Testing

The built-in player and `a26 check` emulate the EEPROM (`a26emu_eeprom()`
in the emulator API). `tests/avox` is a cartridge that writes 40 bytes
across a page boundary, reads them back and turns the screen green; it runs
in `make test` and in Stella with `-rc AtariVox`.

---
(c) 2026 JCV Games
