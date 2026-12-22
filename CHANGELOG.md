# Changelog

What changes from one release of the SDK to the next. The 0.x releases are developer previews: a library's interface
may still change between them, and each change is listed here. A stable interface and semantic versioning start at
1.0 (#40): from then on, what a program would have to change comes only with a new major version. Until then a removed
or changed name is always under Changed or Removed, by its name: `sdk/tests/api_changes.py` compares the public headers
with the last release's and fails on one that isn't.

## Unreleased

### Added

- **`janus new --2d`** (#20). A project that starts with a sprite on the screen, moved with the pad: `main.c` on
  libgame2d and its picture, `player.png`, to draw over.
- **CMake and Ninja in the package** (#20). `bin/` has both, so a project builds with nothing else installed. A new
  project's VS Code tasks use them even when `bin/` is not on the PATH.
- **`janus run --input <file.json>`** (#20). The run with the pad's buttons pressed at the frames the file gives.
- **A game's logic built and run on the PC** (#27). `find_package(Janus COMPONENTS host)` and `saturn_add_host()`
  compile a 2D game's own sources with the PC's GCC or clang, on gamemath's and libgame2d's code, and play it with the
  buttons of a text file and no window, a line of trace for each call (`sdk/host/README.md`). It iterates on the logic;
  it doesn't judge how the console draws, sounds or paces. gamemath's headers compile outside the SH-2 for it.
- **Code overlays** (#905). `saturn_add_overlay()` and `saturn_add_disc`'s `OVERLAY_REGION HIGH|LOW <size>` link a
  program's overlays at one region of work RAM, in one link with the program, and write each as a file of the disc;
  `overlay_load()` (`mm/overlay.h`) reads one into the region and checks it, and `overlay_loaded()` says which is in.
- **libjanus: files read from the disc in the background** (#682, #715). `cd_read_start()` (`cd-block/read.h`) returns
  at once, `cd_read_update()` goes at a frame's start, and `cd_read_idle()` gives the reads what is left of the frame.
  `fs_unpack()` (libbcl) unpacks a packed file read this way, with `fs_load()`'s checks. While a read is queued,
  starting a sound's stream gives `CODEC_STREAM_ERROR_BUSY`.
- **libjanus: a SAROO's switch to the console's own drive** (#902, #903). `saroo_detect()`, `saroo_cd_block_console()`
  and `saroo_cd_block_saroo()` (`saroo.h`) hand the CD block to the console's drive and back; `cd_block_off()` and
  `cd_block_on()` hold and start the block, and `cd_block_cdda_play()` takes an audio CD's track 1.
- **liblayer2d: a cache of VDP1 textures of any size** (#904). `texture_cache.h` keeps the textures a game streams in
  a region of VDP1 VRAM, by the program's own key, and evicts the oldest that no frame in flight uses.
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
- **libjanus: the SMPC's peripheral ports** (#932). `smpc/port.h` reads and writes a port's pins, their directions, who
  drives the port and its latch of the VDP2's counters. A port a program takes isn't asked for by the INTBACK.
- **libjanus: an SMPC command sent before the next INTBACK** (#932). `smpc_smc_queue()` holds up to 4 and the
  V-blank-in sends one a field, 300 microseconds in, as Sega's SMPC manual asks.
- **libjanus: the INTBACK's end and its status** (#932). `smpc_peripheral_intback_t` has a `complete` callback;
  `smpc_peripheral_intback_status_request()` asks for the SMPC's status with the peripherals, and
  `smpc_peripheral_status_get()` gives it.
- **libjanus: `cdfs_filelist_walk_all()`** (#932). A folder's records with its own and its parent's.
- **libsgl: the ports, `slRequestCommand`, `Smpc_Peripheral`, `Smpc_Status` and six GFS functions** (#932): `GFS_Init`,
  `GFS_NameToId`, `GFS_Load`, `GFS_Open`, `GFS_Close` and `GFS_GetFileSize`.
- **SaturnRingLib on libsgl** (#932). The target `saturnringlib_sgl` makes the SGL folder SaturnRingLib's makefiles take
  as `SGLDIR`, from our libraries; 25 of its 39 samples link and run with nothing of theirs changed.

### Changed

- **The disc's `COMPRESSED` files are LZ4, no longer LZSA2** (#34), because the console's own drive loads a program
  file fastest with it (110,644 bytes in 340 ms, against 378 as LZSA2 and 524 as the file is). A project's next build
  packs its files again; a file packed by 0.1 and kept is refused by `fs_load()` and `fs_unpack()`
  (`FS_LOAD_OTHER_FORMAT`). LZ4's files are larger (13% on a program). `bcl_lz4_decompress_service()` (`bcl/bcl.h`) is
  `bcl_lz4_decompress()` with a call every few kilobytes, with which `fs_load()` keeps a streamed sound going as before.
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
- **gamemath: `fix16_round_int32_to()` is right at both ends of fix16** (#953). From 32767.5 up and from -32767.5 down
  the sum overflowed and it gave the other sign; now 32768 and -32768.
- **CMake: a project under a folder with a Windows short name builds** (#20). `C:/Users/RUNNER~1` was written long in
  some of the build's paths, and Ninja found no rule for the sound driver's binary.
- **satasset: `song`'s `--driver` is optional** (#27). Without it the song's size isn't checked against the sound RAM
  the driver leaves.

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
