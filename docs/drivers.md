# CDFJ drivers

The first 2 KB of every CDFJ cartridge are the **driver**: ARM code that
serves the 6507's bus (datastreams, fast fetch, digital audio, CALLFN).
The SDK builds with either of two drivers; a project chooses one in its
settings.

| | Original | Open CDFJ |
|---|---|---|
| Version | cdfdriver20190317, as in Collect and Space Hive | 1.0.2 |
| Shipped with the SDK | yes | no: install your own copy |
| Interface for C | 0x751 setNote, 0x755 resetWave, 0x759 getWavePtr, 0x75D setWaveSize | the same |
| Free ARM RAM | none | 524 bytes (0x400005F4-0x400007FF) |
| Tested on hardware | many games | D.J. Pac on a Harmony (SD menu) |
| Stella | emulates its own driver | the same: Stella does not run either |

Open CDFJ is a reworked driver with the same interface: faster address
decoding, a dispatch table for the hotspots, fetches that read the data
before the operand cycle, waits that compare all 13 address bits, fixes in
the audio interrupt around CALLFN, and its resident code packed together
so the rest of the 2 KB of driver RAM is free for the game. It is derived
from the CDFJ driver by Chris Walton, Fred Quimby and Darrell Spice Jr and
is not redistributed with the SDK.

## Choosing

In VCS Studio: *Project settings → CDFJ driver*. In `project.toml`:

```toml
[cartridge]
driver = "open"            # or "original"
# driver_file = "drivers/my_driver.bin"   # any other 2 KB CDFJ driver
```

## Installing Open CDFJ

Once per computer:

```
a26 driver install /path/to/opencdfj.bin
a26 driver list
```

`install` checks that the file is a 2 KB CDFJ driver with the Open CDFJ
identification block and copies it to `~/.local/share/a26/drivers/`. The
build also looks in `$A26_DRIVERS`. A project set to `open` on a computer
without it stops with the command to run.

## Changing the driver of a finished ROM

```
a26 driver info game.bin                     # which driver it has
a26 driver swap game.bin --to open           # writes game_open.bin
a26 driver swap game.bin --to original -o game_orig.bin
```

## The extra RAM

```c
int n;
uint8_t *ram = a26_extra_ram(&n);    /* NULL unless the ROM has Open CDFJ */
if (ram) { /* n bytes, 0x400005F4 on */ }
int v = a26_driver_version();        /* 0 original, 0x0102 Open CDFJ 1.0.2 */
```

`a26_extra_ram()` returns the RAM only when the project selects
`driver = "open"` and the ROM really holds Open CDFJ (it reads the
identification block at 0x740 of the driver), so a ROM swapped back to the
original driver gets NULL. A game that relies on the extra RAM runs on
hardware with Open CDFJ and in the built-in emulator, not in Stella.

## Testing

Neither Stella nor the built-in emulator runs driver code: both emulate
the driver's behavior. A game that works in them proves the game, not the
driver. Test Open CDFJ builds on a Harmony or Harmony Encore; it has not
been tried on a Melody board.

---
(c) 2026 JCV Games
