# Third-party components

| Component | Where | Author | License |
|---|---|---|---|
| cc2600 (CDFJ fork) | 6507 compiler and assembler, a submodule; its binary (statically linked) and headers are part of the `.deb` | Bruno Steux, cruzjomx | GPL-3.0; source: https://github.com/cruzjomx/cc2600 |
| CDFJ driver (`sdk/driver/cdfj_driver.bin`) | linked into every ROM | Darrell Spice Jr, Chris Walton, Fred Quimby | distributed with the Collect tutorial and cc2600's CDFJ example for use in homebrew games |
| Open CDFJ (optional, **not included**) | linked into ROMs of projects with `driver = "open"`, from the user's own copy (`a26 driver install`) | derived from the CDFJ driver by Chris Walton, Fred Quimby and Darrell Spice Jr | not redistributable; see docs/drivers.md |
| Harmony C booter and CDFJ helpers (`sdk/arm/boot`, `sdk/arm/defines_cdfj.h`) | ARM runtime | Chris Walton, Fred Quimby, Darrell Spice Jr | as above |
| microui (`studio/microui.*`) | VCS Studio UI | rxi | MIT, see `third_party/licenses/microui.txt` |
| stb_image (`a26/stb_image.h`) | PNG import | Sean Barrett | public domain or MIT (header) |
| Unicorn | ARM emulation in `emu/` (linked) | Unicorn Engine authors | GPL-2.0 |
| SDL2, SDL2_ttf | VCS Studio | SDL developers | zlib |
| Emulator core (`emu/hw.c`, `emu/gen_interp.c`, `emu/lib.c`, `emu/cpu.h`) | tools and player | JCV (Space Hive) | GPL-3.0-or-later |

The AtariVox and SaveKey are hardware by Richard Hutchinson (AtariAge); no
code of theirs is included. The SpeakJet allophone table follows the
SpeakJet user manual.

---
(c) 2026 JCV Games
