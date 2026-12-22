# Changelog

What changes from one release of the SDK to the next. The 0.x releases are developer previews: a library's interface
may still change between them, and each change is listed here. A stable interface and semantic versioning start at
1.0 (#40).

## Unreleased

### Added

- **libjanus: the VDP1's frame buffer change held for the VDP2 commit** (#906).
  `vdp1_sync_change_set(VDP1_SYNC_CHANGE_COMMIT)` makes the variable mode (`vdp1_sync_interval_set(-1)`) show a
  synced list from the V-blank-in that applies the program's next `vdp2_sync()`, so below 60 frames a second a
  frame's sprites show with its own layers, not a frame ahead of them. A list still drawing at that V-blank-in is
  shown at the first one after it ends, counted by `vdp1_sync_change_late_get()`. The default,
  `VDP1_SYNC_CHANGE_DRAWN`, is the variable mode as it was.
- **libjanus: an order for the background reads** (`cd-block/read.h`, #943). `cd_read_t` has `priority`
  (`CD_READ_PRIORITY_LOW`, `_NORMAL`, `_HIGH`): the highest goes first, and those of one priority in the order they were
  started, as before. A read under way is set aside for one of a higher priority at the end of its range, or after the
  sector being taken if the other has `cut` set, and goes on later from where it was. A program that sets neither has
  its reads as they were. `cd_read_t` and `cd_read_stats_t` are longer (`before`, `aside`, `held`, `behind`).
- **libjanus: an overlay loaded while the program goes on** (`mm/overlay.h`, #908). `overlay_load_start(name,
  priority)` queues the overlay's file with `cd_read`, and `overlay_load_poll()`, once a frame, gives `OVERLAY_BUSY`
  until it ends, then 0 or `overlay_load()`'s errors, with the file's CRC taken a few KB a call. `overlay_files_find()`
  finds every overlay's file once, so no load reads the disc's folders afterwards. `overlay_load()` gives every CD
  error as a negative value, as its header said: a refused command and a sector that never came were above 0. A program
  with overlays is linked again with this release's `saturn.cmake`, which writes the array the files' places are kept
  in.
- **libjanus: `cd_block_bytes_read()`** (#911). Reads `length` bytes from `offset` bytes past a FAD with one Play:
  the whole sectors go straight into the caller's buffer, and only a partial first sector and the last one through
  a one-sector buffer the caller gives, which holds the last sector afterwards. With a read hook (#17) set, the hook
  is called at most three times.
- **libjanus: `vdp2_tvmd_vblank_get()`** (#911). Whether the VDP2 is in its vertical blank now, read from TVSTAT
  with the display on and from the V counter with it off, as the blank waits read it, so a loop can count fields
  without waiting for one.
- **libjanus: `vdp1_sync_erase_rows_get()` and `vdp1_sync_erase_cover_set()`** (#924). In the variable mode
  (`vdp1_sync_interval_set(-1)`) the erase in the V blank has time for only the top rows of the buffer it changes to,
  179 of 224 at 320 x 224 on NTSC (ST-013-R3 Table 4.5, p. 50); the rows below keep the sprites drawn there two
  frames before. The first gives those rows for the display mode in use; the second writes the polygon in the erase
  colour that covers the rest, for a program that writes its own list for `vdp1_sync()` to put first in it.
  libgame2d and libmic3d already put one in theirs and now take both from Janus.
- **libjanus: `scsp_dsp_stop()`** (`scsp.h`, #973). Clears the SCSP's DSP program, so the DSP no longer writes sound
  RAM. `scsp_sound_init()` and `scsp_init()` call it; a program that loads a DSP program of its own calls it to take that
  one out again.

### Changed

- **libjanus: `read()` on a disc file takes a call's sectors with one Play** (#911). It sent one Play a sector.
  Now the bytes in the file's buffered sector are copied with no command and the rest come from
  `cd_block_bytes_read()`; the position, `lseek()` and the buffered sector are as before. picolibc's `fread`, as the
  toolchain builds it now, calls `read()` 512 bytes at a time, so one big `fread` still sends a Play a sector until
  picolibc is built with fast-bufio (#917); a `read()` on `fileno(f)` gets the whole length today.
- **libjanus: `cd_block_sectors_read()` asks again for a sector the CD block answers WAIT to, and gives up after
  900 fields** with `CD_BLOCK_ERROR_TIMEOUT` (#911, #821). Before, a WAIT ended the read with an error and a drive
  that never had the sector hung it. It also takes a destination at an odd address.
- **The `sh2eb-elf` toolchain: picolibc built with fast-bufio** (#917). Its `fread` and `fwrite` of a buffered file
  copy whole runs from and to the 512-byte buffer and hand a request of 512 bytes or more to `read()` and `write()`
  whole; before, every byte went through `getc` or the stream's `put` (about 186 CPU cycles a byte on the native),
  and `fread` refilled the buffer with a `read()` of 512 bytes. A 2.8 MB `fread` from the disc is one Play
  (`read()`, #911). Only `fread` and `fwrite` change. Programs pick it up when they are built with the new
  toolchain; the configurations are in `sdk/toolchain/janus-build-scripts/configs/sh2eb-elf`.
- **libjanus: a background read's sectors are copied by the SH-2's DMAC** (`cd-block/read.h`, #925), on channel 1,
  while the program runs. While a read is queued the program leaves that channel alone and doesn't call
  `cpu_dmac_disable()`; `cd_read_config_t` has a new member, `copy`, and `CD_READ_COPY_CPU` in it asks for the CPU's
  copy as before. `cd_read_stats_t` is longer: `dma`, `cpu`, `transfer`, `master` and `starved` at its end.
- **libgame2d: the variable mode's erase area ends at row 178, not 175** (#924). It took 176 rows from 58,812 dots
  divided by 320; Table 4.5 counts a row as (X3 - X1 + 1) x 8 dots, 328 at 320 dots (X3 = 40), so the blank reaches
  179 rows, and the covering polygon now starts at row 179. What a frame shows is the same. The rows come from
  `vdp1_sync_erase_rows_get()`, so libgame2d follows the display mode instead of a number for 320 x 224 on NTSC.
- **libmic3d: the erase rows and the clear polygon come from libjanus** (#924), its own copies removed. Same rows
  and the same command table.

### Fixed

- **libjanus: `scsp_init()` stops the SCSP's DSP** (#973). The BIOS leaves its effects program running there, and it
  writes 64 KB of sound RAM at `0x30000` at every sample: a program that started the sound with `scsp_init()` and put
  its own samples there played noise. `scsp_sound_init()` already stopped it.
- **libjanus: background reads under frames of one and two fields** (`cd-block/read.h`, #940). `cd_read_idle()`'s
  window ends at the V blank the program waits for, whatever the last frames' lengths: a frame of two fields after one
  of one had no window, and a read could stand still for as long as they alternated. And a read with no sector for
  60 ms (`CD_READ_STARVED_US`) takes one with no window.
- **libjanus: `cpu_cache_line_purge()` and `cpu_cache_area_purge()` take a cache-through address** (#946). Given one
  (`0x26...`) they wrote to the cache's address array and left the lines asked for in the cache; now both partitions'
  addresses purge the same lines.
- **libjanus: a background read into sound RAM writes it in 16-bit words** (`cd-block/read.h`, #943), as the SCSP asks
  of the main CPU: the bytes of a sector only partly the read's went there with `memcpy()`.

## 0.1.0 (20-12-2026)

The first release: an SDK for the Sega Saturn that needs none of Sega's libraries, in one package per platform
(Windows x64, Linux x64, macOS universal).

### What it holds

- **The toolchains:** GCC 14.3.0 for the SH-2 (`sh2eb-elf`, C and C++, picolibc) and for the 68000 (`m68k-elf`),
  built by CI from the recipes in `sdk/toolchain/`, with their sources beside the package (#19, #659).
- **The libraries,** each documented function with an example in its header (#44):
  - libjanus, the base (libyaul renamed): the CPUs, the buses and DMA, interrupts, the CD block, VDP1, VDP2, the
    SCSP and the SMPC;
  - liblayer2d and libgame2d: 2D, from the VDP1's draw lists and the VDP2's layers up to sprites, sounds, music,
    fonts and tile maps (#46);
  - libmic3d: 3D meshes on the VDP1, with their faces' work split between the two SH-2s (#871);
  - libbcl, libcodec, libtga: compression, file loading and packing, QOA sound and streams, TGA pictures;
  - libtask, libfiber, libmenu, libmeter: a frame's tasks, fibers, menus, and the CPU and VDP meter;
  - libsgl: SGL's names over our libraries, so a program written for SGL builds unchanged and moves to our names at
    its own pace (#484).
- **Janus,** the command that makes a project (`janus new`), builds it, runs it on the emulator (`janus run`) and
  checks its frames against a reference (`janus check`, #658). A new project carries the instructions for an AI
  agent and the emulator's MCP server, so the agent can debug the program with breakpoints (#52, #11).
- **The host tools** for assets, discs and packs (satasset, the disc builder, the symbol and frame tools).
- **chevoz,** the low-level emulator the SDK is tested on, as a window and as a headless program.
- **The samples** (21), two of them demos written only with these libraries: EMBER TIDE, a 2D game (#664), and a 3D
  flight through a valley (#666).
- **The documentation:** getting started from a clean machine to a disc on the console (#474, #740) and the
  reference generated from the headers (#662).

### Known not to work

The open issues of the release, by number, are listed in its notes.
