<!--
	Name:         game-structure.md
	Description:  How a Saturn game is laid out in time and on the disc so it starts and loads as a commercial one does:
	              a small first program, a screen at once, loading screens that move, long reads in reading order,
	              data ready to use, loads per mode and level, memory without a cartridge, the numbers to measure
	              (#910); and the game's own structure written first, in its STRUCTURE.md (#921)
	Version:      0.2.8
	Created:      21-12-2026
	Modified:     29-12-2026 (0.2.8: the loading screen's fade, #1187); 28-12-2026 (0.2.7: a port has the cartridge first, then does without it); 27-12-2026 (0.2.6: what is wrong is told to the player, #1095); 26-12-2026 (0.2.5: the SAROO's 8 MB,
	              #1062); 24-12-2026 (0.2.4: a budget for each zone the build checks, #692)
	Author:       Sebastian Toyos
-->

# How a Saturn game is built to start and load

A game is laid out in time (what is read when) and on the disc (where it is). A disc that reads all its data before
it draws shows a black screen while the drive works: a port's first disc read a 2.8 MB pack with one `fread` before
its first picture, and the console showed a minute of black. Nothing here is a rule of taste: each point is a cost
measured below or a call Janus gives.

## The structure first: STRUCTURE.md

A game's structure is written down before the code that loads anything, in the project's `STRUCTURE.md` (`janus new`
puts one beside `CMakeLists.txt`, its sections ready to fill): the scenes (each one's code, resident or an overlay;
what it reads on entering; the screen shown while it reads), the disc (the files in the order the game reads them),
memory with no cartridge (each zone, what it holds, each scene's share once measured), the cartridge (a cache), the
game's rules, where it stands, and the order of the work. The sections below are what fills it.

- **Every piece of work has its place there.** A piece with no place gets its place written there first, then the
  piece; a change to the structure changes the page in the same commit. Without it each piece (a start screen, a
  load, an overlay) is decided on its own, and the next one has to guess where it goes.
- **A session reads it before it starts**, and leaves its "Where it stands" true when it ends.
- **A port or a decompiled game starts with a census**: run it and note what each scene reads (which data, with its
  size) and where its own code changes scene. Nothing is sized before the census. Then a skeleton of the scenes,
  hooked on the game's own scene changes, that loads what the game loads today, so nothing changes yet; each later
  step moves one piece out of memory and is measured before and after.
- **A new game writes its scenes, its disc and each zone's budget before its data is made**, and builds each scene
  with its load and its screen from its first version.

The same port built its start screen and its first load piece by piece before it had this page, and wrote the page
afterwards; from then on each piece had its row. Two of its scene rows, as an example of what a row says:

| scene | code | reads on entering | screen while it reads |
|---|---|---|---|
| Race | resident + the race overlay | the first course, the chosen car, the race's samples | a small LOADING with its cars |
| During the race | resident + the race overlay | the course ahead, as the car goes; the next course at each fork | none: read in the frame's idle (`cd_read`) |

**Where the numbers come from.** "Native" is `chevoz_headless` (Janus's emulator, with the console's drive model)
and the US BIOS 1.01a; "console" is a US Model 2, through a SAROO or its own drive as said. A `//?` marks a figure
the console hasn't given yet, with its issue. A SAROO reads about 7 times faster than a drive (876 sectors a second
on #715's sync disc): its load times are not a drive's, its CPU costs are. **Load times are judged on the console's
own drive, from a CD-R.**

## The costs that decide the layout

| what | figure | from |
|---|---|---|
| a 2x drive's sector, 2,048 bytes | 6.667 ms: 150 a second, ~300 KB a second | the drive's captures (docs/decisions.md, #471) |
| a read of 512 KB with one `cd_block_sectors_read()` | 1.71-1.84 s | native (#910's probe) |
| the same 512 KB with one `fread()` | 34.3 s: a Play a sector (#911) | native (#910's probe) |
| a seek over 12,762 sectors | no sector in 16 polls, one a field (267 ms) | console's own drive, CD-R (cd_replay's FAR) |
| a seek on the native | one step after the first Play, whatever the distance: file order costs nothing there | docs/decisions.md (#634); `//?` cheviman/saturn-chevoz#284 |
| power-on to `main()` | frame 849 (14.2 s) for a program up to ~630 KB | native (#910's probe); console `//?` #915, `boot_size` |

## 1. The boot: a small first program

The BIOS reads one file, the program (`A.BIN`, the binary of `saturn_add_disc`), whole, into high work RAM from
`0x06004000`; it must end by `0x06100000` (sdk/README.md, "A program larger than high work RAM"). It reads it while
its logo shows: up to a size the read is hidden behind the BIOS's own wait, and past it every sector delays
`main()`. Measured on the native (the program's size, then the frame its first line ran in):

| program | 82 KB | 399 KB | 604 KB | 706 KB | 808 KB | 911 KB |
|---|---|---|---|---|---|---|
| `main()` at frame | 849 | 849 | 849 | 861 | 881 | 901 |

Past about 630 KB each 100 KB is 20 frames more: 50 sectors at a 2x drive's 150 a second. `//?` How much the
console's logo hides is #915's run.

- **Everything linked into the program is read at boot**: its code, its data and every `saturn_add_asset` (satasset
  writes a header and an array the program links). What a later screen needs is a file of the disc:
  `saturn_asset_file(<variable> <source> FORMAT <format> NAME <file>)` (#913), with `saturn_add_asset`'s formats and words,
  goes in `saturn_add_disc`'s `FILES` or `COMPRESSED`; a sound to stream is `saturn_qoa_file`, with `USE
  game|menu|voice`.
- **Code per mode goes in overlays** (#905, sdk/README.md's "Code overlays"): `saturn_add_overlay(<program> <NAME>
  SOURCES ...)` before the program and `OVERLAY_REGION HIGH|LOW <size>` on `saturn_add_disc`; `overlay_load("<NAME>")`
  from `<mm/overlay.h>` reads `<NAME>.OVL` into the region, blocking. `overlay_load_start("<NAME>", priority)` and
  `overlay_load_poll()` once a frame read it while the program draws (#908), after `overlay_files_find()` at its start;
  no overlay's code may run meanwhile. A load of the overlay that is in reads nothing and keeps its data;
  `overlay_unload()` before it has the file read again, for a level started over (#1059). Its sources may be C++
  (#1058): no static objects with constructors, and what the resident code calls is a plain `extern` function;
  `<mm/overlay.h>` has the rest. Overlays that must be in together, or in different work RAMs, go in several regions
  (#1119): `OVERLAY_REGION ZONES HIGH <size> STAGE LOW <size>`, `REGION ZONES` on each `saturn_add_overlay`, and
  `overlay_region_load_poll()`, `overlay_region_unload()` and `overlay_region_loaded()` with the region's name; a load in
  one leaves the others as they were. `overlay_region_rest_get()` gives the memory an overlay leaves free in its region.
  An overlay is read when it is loaded, not at boot. The resident core is what the
  first screen and every mode share.
- **Low work RAM's sections are read before `main()`**: a program with `LOW_WORK_RAM` sections has `LWRAM.BIN`, which
  libjanus reads with one `cd_block_sectors_read()` before the constructors (`kernel/mm/lwram_image.c`, #502). What
  goes there delays the first screen by its read; put there what the game needs, not what a later mode does.

## 2. A screen at once

The first thing `main()` does is put something on the screen from data already in the program (a logo, a licence
or publisher screen, NOW LOADING): a few KB of tiles or sprites, or text. The first file is read after it is up.
**A black screen is never a loading screen**, and neither is the BIOS's last picture held.

## 3. Loading screens that move

Any wait over about a second shows a screen that keeps moving. Two ways, both measured, and one not to take:

- **From the V-blank-in, during a blocking load.** `vdp_sync_vblank_in_set(callback, work)` (`vdp.h`) is called
  every field while the program waits in `cd_block_sectors_read()` (and `fs_load()`, which reads with it) or
  `fread()`: `cd_block_cmd_execute()` masks interrupts only while a command runs, and a sector's copy runs
  unmasked. Native (#910's probe): 102 of 102 fields during a 1.71 s read, 2,054 of 2,054 during a 34.3 s `fread`;
  its control, the same read at interrupt mask 15, counted 0. A `vdp2_sync()` asked for in that callback is
  committed in the same V blank (`vdp.h`, #617), so the callback can move a plane, change colours or blink a layer
  through the VDP2's registers. The rules of a handler hold there: no `fix16_div` or other DIVU work
  ([traps.md](traps.md)), no CD block call. **It is ready made** (#914): liblayer2d's `loading.h`
  (`loading_start(pieces, count)`, the load, `loading_stop()`) and libgame2d's `startLoading` and `stopLoading` over
  it. A piece is a plane that scrolls, a palette that turns, a screen or the sprites blinking, words of VRAM, or a
  colour offset that fades (#1187); it takes no callback of the game's and gives the screen back as it was, a fade's
  offset where it ended. Its header says what the game leaves alone
  meanwhile, and that the VDP1's picture stays still. Native: another picture in every field of a 600 KB `fs_load()`.
  On the console `//?` #915.
- **Reads in the frame's idle, while the game keeps drawing** (`cd-block/read.h`, #682, #715). `cd_read_start()`
  queues a file's byte range and returns; the program calls `cd_read_update()` once a frame at its start and
  `cd_read_idle()` after `vdp1_sync()`, and the sectors are taken in what is left of the frame, until the V blank the
  program waits for, whether its frames take one field, two or some of each (#940). Native: 274 frames in
  274 fields at 146 sectors a second; console through a SAROO: 145 frames in 145 fields at 275 a second. A packed
  file read this way is unpacked with `fs_unpack()` (`fs_load.h`). A frame whose list the program builds itself for
  `vdp1_sync` in the variable mode opens it with `vdp1_sync_erase_cover_set()`'s polygon, or its bottom rows keep
  old frames on the console ([hardware.md](hardware.md), #924).
- **The master's DMAC copies each sector while the game runs** (#925), on channel 1: leave that channel alone while
  a read is queued, and start no SCU DMA from the cartridge to the VDPs or the sound RAM meanwhile. The buffer may
  be in either work RAM, the cartridge or sound RAM (samples go straight there, #943). A game with less idle than a
  sector takes (about 1 ms) doesn't call `cd_read_idle()`: the sectors are then taken all through the frame, beside
  its work. If it does call it, a read with no sector for 60 ms takes one all the same (`stats.starved`), 15 a
  second at most. `cd_read_stats_get()` gives what a sector costs the master (`master`) and the transfer's length
  (`transfer`). On the console `//?` #925's run.
- **What can wait is started low, what this frame lacks with `cut`** (#943). Reads go by `cd_read_t`'s `priority`, and in
  one priority as they were started. One of a higher priority goes before what is left of a lower one under way, 64
  sectors later at most (0.43 s of a 2x drive), or after the sector being taken with `cut`; the other keeps its bytes
  and goes on later. Every change is a seek there and back, and a low read ends only when the others leave the drive.
- **A wait for one read is `cd_read_wait()`** (#994), not a loop over its `state`: after it the struct is the program's
  again, on the stack or not. A read whose struct goes away before it is told is let go with `cd_read_release()`.
- **What doesn't fit in memory, in chunks** (`cd-block/store.h`, #1222): cut the files in chunks of whole sectors,
  each good by itself, and give the store the memory the logic leaves and the cartridge if there is one (the same
  program with one or both). Once a picture: `cd_read_update()`, `cd_store_update()`, `cd_store_get()` for each chunk
  the picture needs (NULL: ask again next picture, it is on its way), `cd_read_idle()`. On the loading screen
  `cd_store_ahead()` and `cd_store_wait()`. A chunk alone took 3 pictures of 30 a second to arrive near where the
  drive was (native): a picture has something to draw without it. With places in the cartridge, copy to the VDPs with
  the CPU, not the SCU's DMA, while the store reads.
- **Not the slave reading the disc.** The CD block's functions hold no lock between the two CPUs (#682's decision in
  docs/decisions.md): one CPU drives the drive.

## 4. The disc read in long runs, the files in reading order

- **One command for many sectors.** `cd_block_sectors_read(fad, buffer, length)` sends one Play for the whole run
  (then one Get Then Delete Sector Data a sector, #392); `fs_load()` reads a whole packed file with it; `cd_read`
  takes ranges of 64 sectors. Find a file's first sector once, with `cdfs_path_find()`, while loading.
- **Not `fopen`/`fread` for big data, today**: `read()` sends a Play for each sector (#911), 34.3 s for 512 KB where
  one `cd_block_sectors_read()` takes 1.71-1.84 s (native). `//?` What they cost after #911 is in #911.
- **One file per load**: a level's or a mode's data in one file is one read, no seek between pieces.
- **The files in the order the game reads them**: `saturn_add_disc(... DISC_ORDER TITLE.BIN MENU.BIN MAP/LEVEL1.BIN)`
  puts them one after another right after the program (#912); each is its path on the disc, or the file as `FILES` or
  `COMPRESSED` names it. The rest follow as without it: the root's, then each folder's, by ISO 9660 name. **No name with
  a digit first in the root**: the BIOS reads the root's first file record in ISO 9660 order as the program, `A.BIN`
  (libyaul's rule and the emulators', satdisc_iso.c's `//?`: the console's isn't measured), and `01TITLE.BIN` sorts
  before it, so satdisc refuses it.
- The native charges no seek by distance (cheviman/saturn-chevoz#284), so the order's gain shows only on the
  console's own drive.

## 5. Data on the disc as the game uses it

- **Ready to go where it goes**: pictures in the formats VRAM and colour RAM take (satasset's `rgb555`, `pal4`,
  `pal8`, `tile4`, `tile8`, `sprite4/8/16`, [porting.md](porting.md)), samples as the SCSP reads them (`pcm`),
  made on the PC at build time. As disc files with `saturn_asset_file` (#913): the same bytes the linked array has. The
  program includes `<symbol>.h` for the sizes, each array's place (`LOGO_DATA_OFFSET`, `LOGO_PALETTE_OFFSET`) and a function
  that gives it from the buffer (`logo(file)`, `logo_palette(file)`); a range read with `cd_read_start()` puts one array
  straight where it goes, and `crate(file)` is a mesh's `mesh_t` over the file.
- **Records ready to use**: the game's own build tool (a host program, run by `add_custom_command`) writes them in the
  layout the SH-2 reads (big-endian, aligned); at load the program at most fixes offsets up in one pass. No text to
  parse, no tables rebuilt at load.
- **Packed only where unpacking costs less than reading what it saves.** `saturn_add_disc(... COMPRESSED <file>)` and
  `fs_load(path, destination, size, &got)` (LZ4, libbcl). On the console's own drive a 110 KB program file loads
  in 524 ms as it is and 340 ms packed to 42.5%, and an 81 KB one that packs to a sector in 391 and 171 ms; on a SAROO
  (console) an 88 KB program file takes ~49 ms as it is and ~68 ms packed (docs/decisions.md, #34): packing pays on a
  drive, not on a SAROO, and a file already in one sector gains nothing.
  `fs_load` needs a `malloc` buffer of the packed size; unpack into work RAM and copy to VRAM, since an LZ decoder
  takes several times as long into VRAM (`fs_load.h`).

## 6. Load per mode and level

- Only what the next screen needs: the title and the attract first; a level's or a course's data at its loading
  screen; code per mode in its overlay, loaded there too (section 1, #905).
- What is needed later streams in during play with `cd_read` (section 3): at most 3 sectors a frame by default
  (`CD_READ_SECTORS_PER_UPDATE_DEFAULT`, 180 a second at 60 frames, over a 2x drive's 150); a game at 30 frames
  sets 6 (`cd_read_config_set()`).
- **One drive**: a sound streamed from the disc (`codec/stream.h`) and a `cd_read` refuse each other
  (`CD_READ_ERROR_STREAM`, `CODEC_STREAM_ERROR_BUSY`), and the CD's audio doesn't play while data is read (one
  pickup). A game that reads during play has its music in sound RAM (the SCSP), not on CD audio tracks.
- **A cutscene** is a `saturn_video_file` video played by `codec/video_play.h`: it takes NBG0 and the drive while it
  plays, and a stream refuses to play meanwhile.

## 7. Memory without a cartridge

- **What the console always has** ([hardware.md](hardware.md)): high work RAM 1 MB (the program and `malloc`), low
  work RAM 1 MB (`lwram_malloc`; a 16-bit bus, and the SCU's DMA doesn't reach it: hot code and DMA sources stay in
  high work RAM), VDP1 VRAM 512 KB, VDP2 VRAM 512 KB, colour RAM 4 KB, sound RAM 512 KB. Every mode fits there.
- **A port needs the 4 MB cartridge first and is taken off it afterwards** ([porting.md](porting.md), "The cartridge: first
  with it, then without"). What follows is where it is going, and how a new game is made from the start.
- **A RAM cartridge (1 or 4 MB) only caches**, unless the game is made to require one:
  `dram_cart_init()`, then `dram_cart_heap_present()` and `dram_cart_malloc()` (`<mm/dram_cart_heap.h>`). With it,
  keep what was read so the next mode reads less; without it, the game runs the same, slower to load. On a SAROO,
  `dram_cart_heap_saroo_add()` right after `dram_cart_init()` makes that heap 12 MB; it answers false on any other
  console, so the game must fit without it (#1062, not run on a console yet).
- **A game that does require one says so**: `notice_cartridge_need(0x400000)` right after `dram_cart_init()` (liblayer2d's
  `notice.h`, #1095), before anything is put in the cartridge.
- Plan each mode's budget per zone; the heaps' use walks with `mm_stats_type_walk`, VDP1 VRAM's with
  `sprite_vram_free_get`, sound RAM's with `scsp_sound_free_get` (sdk/README.md, "Memory zones").

## 8. The numbers to measure before calling a disc ready

There is no published commercial norm Janus has a source for; these are the measures, and Janus's own figures.

| measure | how | Janus's figure |
|---|---|---|
| power-on to `main()` | MCP: `load`, `add_breakpoint` at `_main` (`sh2eb-elf-nm`), `run` 3000, `status`'s frame ([debugging.md](debugging.md)) | 849 (native, program up to ~630 KB) |
| power-on to the first screen, to the title | MCP `run` with `hashes: true`: the first frame with that screen's hash | the game's own |
| each load between modes | `cpu_perf_start`/`cpu_perf_us_get` (`cpu/perf.h`) around it, shown on screen; on the console's own drive from a CD-R | the game's own |
| the loading screen moves | `run` with `hashes: true` over the load: the hash changes every frame the animation should | the game's own |
| with and without the cartridge | the MCP's `load` with and without `cart`; a disc whose product ID is `JANUS` gets none by default ([traps.md](traps.md)) | the game's own |

## Checklist

**A new game:**
- [ ] `STRUCTURE.md` filled (the scenes, the disc, each zone's budget) before the code that loads; every piece of
  work after it has its row there.
- [ ] Each zone's budget in `CMakeLists.txt` too, `saturn_budget(<game> HIGH_WORK_RAM 900K VDP1_VRAM 400K ...)`, so a build
  over one fails; `cmake --build --preset saturn --target <game>_size` says what fills each (#692).
- [ ] The program (`A.BIN`) holds the resident core and the first screen's data; its size is known and under ~630 KB
  (the native's figure; the console's is #915).
- [ ] `main()` shows a screen before the first file read; no black screen at any load.
- [ ] What goes wrong is told to the player, never a black screen or a hang (`notice.h`): `notice_cartridge_need` if it
  needs one, `notice_stop(notice_text_get(NOTICE_DISC))` where a file can't be read, `notice_save_ask` with the status of
  each `save_read` and `save_write`. Try them: the emulator's empty slot, and an unformatted and a full backup memory.
- [ ] Every wait over a second moves: V-blank-in callback, or `cd_read` in the idle.
- [ ] A VDP1 list of the game's own in the variable mode opens with `vdp1_sync_erase_cover_set()`'s polygon; the
  console shows no trail in the screen's bottom rows.
- [ ] Big data is read with `cd_block_sectors_read`, `fs_load` or `cd_read`, never `fread` (until #911).
- [ ] One file per load; files read in sequence sit in one folder, named in reading order; nothing in the root sorts
  before `A.BIN`.
- [ ] Data on the disc as the game uses it; packed only where the console's drive says it pays.
- [ ] Each mode's data loaded at its own loading screen, and its code in its overlay (#905).
- [ ] Every mode fits without a cartridge; with one, it caches.
- [ ] The section 8 numbers measured on the native, then on the console's own drive from a CD-R.

**A port**, after the order in [porting.md](porting.md) has it running, with the 4 MB cartridge if it needs it:
- [ ] The whole game played with the cartridge, right beside its reference, before anything is taken out of it.
- [ ] What the cartridge holds, by piece, size and scene, in `STRUCTURE.md`; everything in it goes through one place.
- [ ] The census of what each scene reads, and where the game changes scene, in `STRUCTURE.md` before anything is
  sized; then the scenes' skeleton, loading what the game loads today.
- [ ] Find where the original loads everything at start (one big read, records built at load) and split it per mode.
- [ ] Move its file reads off `fread` onto long reads; time each load before and after.
- [ ] Put a screen up before the first read, and a moving one over every load over a second.
- [ ] Taken off the cartridge a piece at a time, the frames the same after each; or, if it stays needed, the reason
  with its numbers: the scene that doesn't fit, by how many bytes and what was tried, or what it gains in speed.
- [ ] Every gap found (a call, a tool, an emulator feature) is an issue ([issues.md](issues.md)) and a `//?` naming
  it where the port works around it.
