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
- **libjanus: `cd_block_bytes_read()`** (#911). Reads `length` bytes from `offset` bytes past a FAD with one Play:
  the whole sectors go straight into the caller's buffer, and only a partial first sector and the last one through
  a one-sector buffer the caller gives, which holds the last sector afterwards. With a read hook (#17) set, the hook
  is called at most three times.
- **libjanus: `vdp2_tvmd_vblank_get()`** (#911). Whether the VDP2 is in its vertical blank now, read from TVSTAT
  with the display on and from the V counter with it off, as the blank waits read it, so a loop can count fields
  without waiting for one.

### Changed

- **libjanus: `memcpy`, `memmove`, `memcmp` and `memchr` written for the SH-2** (#926), in place of picolibc's in every
  program. On the native a 1 KB aligned copy takes 1,080 cycles where it took 1,595, `memmove` 1,087 where it took
  10,351, `memcmp` 1,824 for 13,321 and `memchr` 1,820 for 11,273. Some copies of under 64 bytes, unaligned, take up to
  42 cycles more. With both addresses and the size even, `memcpy` stores no byte, so a palette can go to the color RAM
  with it whatever its length. The approach follows [sh4zam](https://github.com/gyrovorbis/sh4zam)'s (Falco Girgis).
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
- **libmic3d: less than half the master SH-2's time** (#928, native emulator). demo3d's master takes 174,162 cycles a
  drawn frame in libmic3d where it took 381,682, and hires draws 30 frames a second where it drew 20, on the console
  too. What a point is past (the near and far planes, the screen's sides, the VDP1's coordinates) is worked out once,
  with the point, and a face wholly inside the screen takes one test. The frames are the same.
- **libmic3d: `light_entry_color()`** (#928, `mic3d/shade_rules.h`). A colour moved by a Gouraud entry's three
  channels.
- **libmic3d: `workarea_mic3d_t`'s `z_values` may be NULL** (#928): nothing uses it (#955). The work area's general part
  (`workarea_mic3d_work_t`) is 16 bytes, it was 80.
- **liblayer2d and libgame2d: what a frame costs the master SH-2** (#929). `draw_list_sprite_add` and
  `draw_list_shape_add` check and write their table once (445 to 162 cycles for a sprite), the sort goes by the depths'
  digits, a character of a font's first run is found with one look, and `drawText`, `drawRectangle`, `drawCircle`,
  `drawSprite` and `drawTileMap` take a quarter to seven tenths of what they took. `clearBackgroundGradient` and a
  rotation floor work out their lines when they change, not each frame. The frames are the same.
- **liblayer2d: `sprite_turn_fine_dots()`** (#929). A turned sprite's corners in whole dots, in 32 bits, for the turns
  that fit them.
- **libjanus: gamemath in fewer cycles, the same bits** (#927). `fix16_sqrt` 279 cycles to 99, `fix16_vec3_normalize`
  482 to 240, `fix16_mat33_rotation_create` 764 to 249, `fix16_mat43_mul` 366 to 296, `fix16_vec3_cross` 145 to 125,
  `uint64_sqrt` 904 to 160, `fix16_mat43_inplace_lookat_sincos` 2,566 to 1,082, `fix16_screen_plane_ramp_calc` 2,379 to
  551, `fix16_str` 750 to 190 and `uint32_loop_log2` 445 to 32 (native emulator). The result of `fix16_mat33_mul` and
  of `fix16_mat43_mul` may now be either operand; the vector of the three matrix by vector products may be the result.
- **libjanus: `gamemath.h` includes `fix16_quat.h` and `fix16_screen_plane.h`** (#927), and the second compiles as C++.
- **libjanus: `cpu_cache_area_purge`, the SMPC interrupt, the job system's bookkeeping, `vdp1_env_preamble_populate` and
  `cpu_perf_count_get` cost less** (#931). The purge of 1,024 bytes takes 193 cycles where it took 1,756.
- **libjanus: `malloc()` and `free()` take under half the cycles** (#930): 1,128 to 502 for 64 bytes and its free. The
  same blocks at the same addresses. A program grows by 1,088 bytes.
- **libbcl: LZSA2 unpacks in 54% of the cycles, PRS in 80%, LZ77 in 82%, LZ4 in 83% and Huffman in 51%** (#942), into
  high work RAM. The same output.
- **libcodec: the QOA decoder takes 2% fewer cycles** (#942). The same samples.
- **libjanus: opening a file whose folder was read before takes 0.4 ms, not 36 to 62** (#942). A program that clears
  HIRQ's DCHG itself after a disc change calls `cd_block_init()` before it looks for a file.
- **libjanus: dbgio's text takes half the cycles** (#942), and a CD sector's copy 15% fewer: 6,392 to 5,464. The same
  screen and the same bytes.

### Fixed

- **libmic3d: a twisted face cut by the near and guard planes no longer writes past its corners** (#962). A face whose
  four corners aren't in one plane can leave more than the nine corners the arrays held, and wrote them over the stack.
- **libjanus: `fix16_mat43_inplace_invert`, and C++'s `fix16_mat43_t::invert()`, gave a wrong translation** (#941): y
  and z were worked out from the x already written.
- **libjanus: a DSP job's `collect` may post jobs and ask for them** (#949); before, its own job could be left never
  done.
- **libjanus: a CD block command could lose another flag of HIRQ that rose while it cleared its own** (#956), and a wait
  on that flag ran to its bound.
- **libjanus: `cd_block_transfer_data_dmac()` left the cache with what the buffer held before** (#938).
- **libjanus: a report of the SMPC processed late no longer misreads a Stunner's port** (#931).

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
