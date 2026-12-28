<!--
	Name:         porting.md
	Description:  Porting a game to Janus: from SGL through libsgl, from libyaul, and from another platform; the
	              assets, the files on the disc and how a port is checked (#52)
	Version:      0.1.6
	Created:      17-12-2026
	Modified:     28-12-2026 (0.1.6: with the 4 MB cartridge first, then without it); 27-12-2026 (0.1.5: the disc maker, #1099); 22-12-2026 (0.1.4: a sound's rate, RATE auto, and the song format, #974); 21-12-2026 (0.1.3: a frame loop on vdp1_sync alone covers the bottom rows, #924); 21-12-2026 (0.1.2: step 5 starts with STRUCTURE.md, #921); 21-12-2026 (0.1.1: step 5, the start
	              and the loads as a Saturn game's; fs_load reads packed files only, #910); 17-12-2026
	Author:       Sebastian Toyos
-->

# Porting a game

A port starts from source the user has the right to use. A commercial game's code, its disassembly or Sega's
libraries' code are not material to read or copy.

## The order

1. **Build it unchanged first**, on the face closest to where it came from (below), and get a disc. If it doesn't fit
   in the console's memory, with the 4 MB RAM cartridge (next section).
2. **Run it** (`janus run --preset saturn-debug`, then `screenshot`s through the MCP at the frames that matter)
   and compare with the reference the user has: the original on the console or its own platform, frame by frame
   where possible.
3. **Every gap is written down** as it shows up — a function, a library, a tool, an emulator feature — as an
   issue draft ([issues.md](issues.md)), and the port goes on with a `//?` workaround naming it, or waits.
4. **Then move it to Janus's own layers**, one part at a time, checking the frames stay the same (their hashes)
   after each move.
5. **Then lay out its start and its loads as a Saturn game's** ([game-structure.md](game-structure.md)): a game
   from another platform often reads everything at start, which on a 2x drive is a black screen for seconds or
   minutes. First its `STRUCTURE.md`: the census of what each scene reads, and the scenes' skeleton loading what the
   game loads today; then, one piece at a time, a small first program, a screen before the first read, long reads
   instead of `fread`, a load per mode, each load timed before and after.

## The cartridge: first with it, then without

A port has two stages, in this order.

**First, the whole game works with the 4 MB RAM cartridge.** What doesn't fit in the console's 2 MB of work RAM goes in
the cartridge (`dram_cart_init()`, `dram_cart_malloc()`), and the disc says it needs it
(`notice_cartridge_need(0x400000)`). Nothing is squeezed yet: a fault then is the port's, not a load's or an overlay's.
Two things from the first day make the second stage possible:

- **Everything in the cartridge goes through one place of the port's code**, which knows each piece's name, size and
  scene. A pointer into the cartridge handed out all over the game is what later can't be taken back.
- **What is put there is written down** in `STRUCTURE.md`, "The cartridge": piece, size, scene. "All of it, to be quick"
  is not an entry.

The stage ends when the game is played from the start to the end in the emulator with the cartridge, and right beside its
reference.

**Then, it is optimised to do without it.** Two ports made with Janus read all their data into the cartridge because it was
the easy way, and stayed so: it worked, it wasn't a good use of the console, and each had to be gone over again. A
cartridge the player has to own is asked for only when the game really doesn't fit, or when it runs better with it. In
order:

1. **Measure what is there against what each scene uses.** Most of it is usually another scene's: the census of
   [game-structure.md](game-structure.md).
2. **Take one piece out at a time**, the largest that no scene needs whole first: data loaded by scene, code in overlays,
   VRAM and sound RAM filled straight from the disc, data packed or in fewer colours. After each one the game must give
   the frames it gave with the cartridge, and its times are measured before and after.
3. **Decide with the numbers**, and write them in `STRUCTURE.md`:
   - **Every scene fits:** `notice_cartridge_need` goes. The cartridge is optional: the game is whole without it, and a
     player who has one gets what it gives (shorter loads, the drive free during play).
   - **It really doesn't fit:** which scene, by how many bytes, and what was tried. The port asks for the cartridge.
   - **It fits, but runs better with it:** the frame times or the loads with and without it. It stays optional if the game
     without it is still good to play; it is asked for only if it isn't.
     What the CPU reads all the time gains nothing there: a cache line costs 105.6 cycles from the cartridge and 57 from low
     work RAM (a US Model 2, a SAROO as the 4 MB cartridge).

A game written for the Saturn from the start has no first stage: it is laid out without a cartridge.

## When the game is made of a ROM

What a port of an arcade or console game gives to players has nothing of the ROM in it: neither the disc nor the
repository. Use Janus's disc maker (`<Janus>/share/janus/maker/README.md`): `disc_maker_add` builds a program for Windows,
macOS and Linux that takes the player's own ROM, checks it and makes the disc on their computer; `PLAYER_FILES` in
`saturn_add_disc` and `saturn_player_files` name the files that come from it. Decide it at the start: the converters that
turn the ROM into the disc's files are then written in C, once, for the build and for the player, not in Python.

## From SGL (Sega's library)

`LIBRARIES sgl` puts libsgl's `include/sgl/` on the include path: `sgl.h`, `sl_def.h` and the others, with SGL's
names, types and constants. Each call goes to Janus's own libraries (libgame2d/liblayer2d, libmic3d, gamemath,
libtask); libsgl computes nothing of its own. Where SGL's result was an error of SGL's, libsgl keeps SGL's result
for compatibility and says so in its source (`SGL exception:`); Janus's own call gives the right one.

- A port uses libsgl to start, then replaces SGL calls with the Janus calls they map to, at its own pace.
- The VDP2: SGL hands its own copy of the registers over at each V-blank after `slSynch`, so a program sets them
  through SGL's face or through Janus's, not both.
- No SGL or SBL file (headers, `.a`, manuals' code) goes into the project: libsgl is the face.

## From libyaul

libjanus is libyaul with every `yaul` renamed `janus` (`#include <yaul.h>` becomes `#include <janus.h>`); the rest
of the API keeps its names (check each call in `<Janus>/sh2eb-elf/include/janus/`, since Janus has also fixed and
added to it). One difference by decision: a
pad's `held` is a level (this read and the one before), where libyaul's was the press's first read; a press is
`pad.pressed.button.a && !pad.previous.pressed.button.a`. A make-based project moves to `CMakeLists.txt`'s
`saturn_add_disc` (its `SOURCES`, `LIBRARIES`, `FILES`); the files it puts on the disc keep their names.

## From another platform, or a game of your own design

Map the game's pieces onto the layers ([layers.md](layers.md)): its 2D drawing onto libgame2d (or liblayer2d),
its 3D onto libmic3d, its fixed-point math onto gamemath, its per-frame update onto a main loop ending in
`endFrame` (or libtask's list).

A port that draws with its own VDP1 list and `vdp1_sync` (no libgame2d, liblayer2d's list or libmic3d), in the
variable mode (`vdp1_sync_interval_set(-1)`), puts `vdp1_sync_erase_cover_set()`'s polygon in each list before its
sprites: the V blank's erase reaches only the screen's top rows, and without it the bottom ~15% keeps old frames'
sprites on the console while the emulator shows it right ([hardware.md](hardware.md), [traps.md](traps.md)).

**Assets** are converted at build time by `saturn_add_asset(<name> <file> FORMAT <format>)`, which writes a
`<file>.h` the program includes and converts again when the file changes; `saturn_asset_file` (#913) converts the same into
a file of the disc instead, for what a level loads when it needs it ([game-structure.md](game-structure.md)):

| format | from | gives |
|---|---|---|
| `rgb555` | PNG | 15-bit pixels |
| `pal4`, `pal8` | PNG | 16- or 256-colour indices and the palette for colour RAM, index 0 transparent |
| `tile4`, `tile8` (`CELL 16`, `NO_FLIP`) | PNG | a tile set and its map as pattern names; `MAPS trees trees.png` adds a map of another picture over the same set |
| `sprite4`, `sprite8`, `sprite16` (`FRAME <w>x<h>`) | a sprite sheet | VDP1 characters, padded as the VDP1 needs |
| any of the above (`LAYER`, `LEVEL`) | a Tiled map (`.tmj`, `.tmx`), an LDtk file (`.ldtk`), an Aseprite sprite (`.ase`, `.aseprite`) | the same, from the editor's own file: don't export PNGs by hand |
| `objects` | a Tiled map, an LDtk file | the objects or entities as a table: place, size, type, shape, `prop_<name>` fields |
| `grid` | a Tiled tile layer, an LDtk IntGrid | the cells' numbers as `[y][x]` bytes, for collision |
| `animation` (`HZ 50`) | an Aseprite sprite | its tags as libgame2d `Animation`s with the file's durations |
| `pcm` (`RATE auto`, `LOSS`, `SILENCE`, `LOOP`) | mono WAV, 8 or 16 bits, up to 44.1 kHz (faster with `RATE`) | samples as the SCSP reads them, with their pitch |
| `song` (`SOUNDFONT <file.sf2>`, `RATE auto`) | a `.mid` and its instruments | music Janus's sound driver plays from sound RAM |
| `song` (`VOICES <n>`, `RATE auto`) | a MOD, XM, S3M or IT module | the same, from a tracker; its channels are the tracks |
| `qoa` | WAV, OGG | QOA sound for libcodec |
| `font` (`GLYPH 8x16`, `CHARS`, `WIDTHS`) | a glyph sheet and its characters | a font for liblayer2d's `text.h` and libgame2d |
| `strings` (`LANGUAGES es.po`) | PO files | the strings, checked against the font |
| `mesh` | OBJ with its MTL and texture | a libmic3d model |

Big data goes on the disc instead: `saturn_add_disc(... FILES <file>...)`, read at run time with
`cdfs_path_find` and `cd_block_sectors_read`, or `COMPRESSED <file>...`, read with `fs_load` (which takes packed
files only). How and when to read them: [game-structure.md](game-structure.md).

**Sound**: `saturn_add_sound_driver(<name>)` builds Janus's 68000 driver into the program; libgame2d's
`loadSound`/`playSound` and `loadMusic`/`playMusic` use it.

Every sound of a mode fits in sound RAM's 512 KB with the driver, so **give `pcm` and `song` `RATE auto`**: it writes
each sample at the lowest of its rate, a half and a quarter that keeps it, cuts its silent end and leaves its pitch as it
was. Never lower a sound by hand without its loss measured. The build prints a line for each one, with its rate in and
out, what was lost in dB and its bytes before and after:

- `LOSS <dB>` is what a lower rate may lose, -34 unless it says. A sound that came out dull takes a stricter one (`LOSS
  -45`); a noisy one that may lose more to fit, a looser one (`LOSS -24`). The figure is what the rate can't hold, not
  what is heard: have the user listen on the console to those that went down.
- `SILENCE <dB>` is the level its end is cut under, -60 unless it says.
- **A looped sound says its loop**: the WAV's own loop (its `smpl` chunk) or `LOOP <first>`. The header then has
  `<SYMBOL>_LOOP_START`, which goes in `scsp_sound_play_t`'s `loop_start`: the loop isn't where it was. Without it the
  sound counts as one that plays once, and its end is cut. `USE effect` keeps the loop of a WAV it has to convert the
  same way (stereo, 24 bits, 48 kHz): at a rate its loop is whole at, a little under 44,100 Hz when it isn't there.

## Checking a port

- A frame per scene the user can compare: `janus check` with an expected frame **they** confirmed, or the MCP's
  `run` with `hashes: true` to pin a sequence of frames once it is confirmed right.
- Frame time: libmeter, or `cpu/perf.h` around the work; the console is the reference for time, the emulator an
  estimate.
- The console: the disc (`build/saturn/<name>.cue` and `.iso`) goes in a folder of its own on a SAROO's SD card
  (`ISO/<folder>/`), its first characters unlike any other folder's there.
