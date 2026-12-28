---
name: janus
description: How to make, port and debug a Sega Saturn program with the Janus SDK in this project, and how to drive the emulator through its MCP server (the saturn tools). Use for any work in this project — building or running the disc, writing code against libjanus, liblayer2d, libgame2d, libmic3d, gamemath or the others, bringing in a 3D model and what it costs, finding a bug with breakpoints and watchpoints, making or porting a game (its STRUCTURE.md, written first and read before any work; how it starts and loads: the boot, loading screens, the disc's layout), or when a function, library or tool the work needs seems missing.
---

<!--
	Name:         SKILL.md
	Description:  The Janus SDK's knowledge for an agent working in a project janus new made (#52): the build, the
	              emulator and its MCP, the layers, the hardware, the traps, and what to do when something is missing
	Version:      0.3.4
	Created:      17-12-2026
	Modified:     28-12-2026 (0.3.4: a port with the 4 MB cartridge first, then without it); 27-12-2026 (0.3.3: a game made of a ROM, #1099; 0.3.2: notice.h, #1095; 0.3.1: the console's MCP server, #900);
	              27-12-2026 (0.3.0: models, reference/models.md, #1051);
	              24-12-2026 (0.2.1: <name>_size, #692);
	              21-12-2026 (0.2.0: the game's STRUCTURE.md, written first and read before any work, #921);
	              21-12-2026 (0.1.1: game-structure.md, how a game starts and loads, #910); 17-12-2026
	Author:       Sebastian Toyos
-->

# Janus: a Saturn program, its disc and the emulator

This project was made by `janus new`. Janus is a complete SDK for the Sega Saturn's two SH-2s: libraries, a
compiler, the disc build and an LLE emulator. Read the reference file a task needs before writing code; every
fact here comes from Janus's headers and guides, and **what you don't know you don't make up**.

## The rules

1. **The hardware is the source of truth.** Not another emulator, not what makes the program run, not a guess.
   A hardware value in code names its manual and page (the headers do: `ST-058-R2 p. 17`). A fact nobody
   wrote down is marked `//?` at that spot, with what is known.
2. **When something is missing, stop and write an issue.** A function, a library, a tool or an emulator feature
   the work needs and Janus lacks is not worked around in silence: write the issue draft first
   ([reference/issues.md](reference/issues.md)), then, if the work must go on, a workaround whose `//?` comment
   names that draft. Never hand-roll a private copy of what the SDK should give.
3. **When something fails, debug it with the emulator** until the cause is known
   ([reference/debugging.md](reference/debugging.md)). A cause is what a breakpoint, a watchpoint or a read of
   memory showed, not what the source suggests.
4. **A frame is right only beside a reference** (the console, or an expected frame someone checked), never
   because it "looks fine". [reference/traps.md](reference/traps.md) has the measurement method.
5. **A game's structure is written first, and followed.** `STRUCTURE.md`, beside `CMakeLists.txt`, says the game's
   scenes, its disc, its memory with no cartridge and the order of the work. Read it before starting any piece of
   work on the game; the piece goes in its place there, and a piece with no place gets its place written there
   first ([reference/game-structure.md](reference/game-structure.md)).
6. **A port works with the 4 MB RAM cartridge first; then it is optimised to do without it.** In that order: the whole
   game runs right with the cartridge before anything is squeezed. The second stage always comes. A finished port asks
   for the cartridge for one of two reasons, each with its measurement: **it really doesn't fit** without it, or **it runs
   better** with it. Never because putting everything there was easier
   ([reference/porting.md](reference/porting.md), "The cartridge: first with it, then without").

## The project

| file | what |
|---|---|
| `main.c` | the program; more sources go in `SOURCES` of `saturn_add_disc` in `CMakeLists.txt` |
| `player.png` | in a project made with `janus new --2d`: its sprite, which `saturn_add_asset` converts at every build |
| `CMakeLists.txt` | `find_package(Janus)` and `saturn_add_disc(<name> SOURCES ... LIBRARIES ...)` |
| `CMakePresets.json`, `CMakeUserPresets.json` | presets `saturn` (Release, -O2) and `saturn-debug` (Debug, -Og, crash symbols) |
| `emulator.ini` | where the BIOS is: `[bios]` `default = <file>` (the user's dump of their own console; Janus has none, and none is ever downloaded) |
| `STRUCTURE.md` | the game's structure: its scenes, its disc, its memory, where it stands, the order of the work; filled before the code that loads |
| `check/expected.png` | the frame `janus check` compares with |
| `janus-version.txt` | the Janus version the project is built with; `janus migrate` moves it to a newer one and lists what to change in the sources |
| `.mcp.json` | the emulator's MCP server, `janus run --mcp`: the `saturn` tools |

Janus itself is the folder `.mcp.json`'s command is in (`<Janus>/bin/janus`); its headers are in
`<Janus>/sh2eb-elf/include/` (`janus/` with `janus/gamemath/`, `layer2d/`, `game2d/`, `mic3d/`, `codec/`, `meter/`, `task/`, `tga/`, `sgl/`).
The header is the reference for a function: it says what it does, which chip it touches, what it costs and
what happens past its limits. Read it before calling.

## Build, run, check

```
cmake --preset saturn-debug                 # once; then after CMakeLists.txt changes
cmake --build --preset saturn-debug         # the disc: build/saturn-debug/<name>.cue, the program <name>.elf
janus run --preset saturn-debug             # 1200 frames headless, last frame in build/run/frame.png
janus run --input steps.json                # the same with the pad: [{"frame": 1300, "set": {"peripheral1": "pad", "pad1a": 191, "pad1b": 255}}] holds left (a button down is a 0 bit)
cmake --preset saturn && cmake --build --preset saturn
janus check                                 # build/saturn's disc against check/expected.png: PASS or FAIL
janus add <library>                         # writes LIBRARIES <library> into saturn_add_disc
cmake --build --preset saturn --target <name>_size   # what each memory holds: functions, variables, assets, files
```

`janus` and the `sh2eb-elf-*` tools are in `<Janus>/bin`. A program leaves the BIOS near **frame 855**: a run or
a breakpoint expected in the program needs at least ~900 frames. Look at the frame (`build/run/frame.png` or the
MCP's `screenshot`) after a change; `janus check --accept` only after you have looked at
`build/check/frame.png` and it is what the program must draw.

## Debugging through the MCP (the `saturn` tools)

The short version; [reference/debugging.md](reference/debugging.md) has every tool and a worked session.

1. Build `saturn-debug`. Find addresses with the toolchain, never by guessing:
   `sh2eb-elf-gdb -batch -ex "info line main.c:42" build/saturn-debug/<name>.elf` gives a line's address,
   `sh2eb-elf-nm build/saturn-debug/<name>.elf` a function's or a variable's (C names carry a leading `_`:
   `_main`, `_game`).
2. `load` with `disc` = the absolute path of `build/saturn-debug/<name>.cue` (paused at frame 0).
3. `add_breakpoint` (cpu `master`, address hex) or `add_watchpoint` (address, length, access `write`) — a
   watchpoint is how to find who writes a variable that goes wrong.
4. `run` with frames 1500: it stops at the first hit and says where (`stop`).
5. `registers`, `read_memory` (the variable's address), `step` (`what: master` for one instruction),
   `screenshot`. A watchpoint stops **after** the store: the store is the instruction before the PC
   (`sh2eb-elf-addr2line -f -e <elf> <PC - 2>` names its line).

When only a real console can answer (it differs from the emulator, or a time that will be quoted), the same tools read
one over its serial port: `janus run --mcp --port`, in
[reference/debugging.md](reference/debugging.md#when-to-ask-the-console). Ask the user first.

## The layers (which library for what)

- **High: libgame2d** (`LIBRARIES game2d`, `#include <game2d.h>`): one call draws a thing (`drawRectangle`,
  `drawSprite`, `drawText`), input by button or action, sounds, music, tile maps, cameras, scenes. Start here.
- **Middle: liblayer2d** (2D: VDP1 lists, sprites, scroll and rotation planes, fades, windows, text),
  **libmic3d** (3D: models, camera, lights, both SH-2s), **gamemath** (fixed point, vectors, matrices, trig, in
  libjanus), **libtask** (a frame's task list), **libcodec** (QOA sound, streams, video), **libmeter** (frame time),
  **libnet** (POSIX sockets, the link cable between two consoles, the NetLink's modem, rollback).
- **Low: libjanus** (`#include <janus.h>`): each chip's registers and the system — VDP1, VDP2, SCU and its DMA
  and DSP, SMPC and the pads, SCSP and the sound driver, the CD block and files, both SH-2s and their jobs,
  memory zones, saving, the log, the crash screen.
- **libsgl** only to port a program written for SGL: it is a transition face over the libraries above, not a
  base for new code.

When to go down a layer, and every library's headers: [reference/layers.md](reference/layers.md). How each
chip is driven: [reference/hardware.md](reference/hardware.md). Porting: [reference/porting.md](reference/porting.md).

## Bringing in a 3D model

When the person gives you a model file, or asks for one in the game, read [reference/models.md](reference/models.md)
first: the formats, the steps from the file to the screen, a whole program that draws it, and its costs. In short:

- `satasset mesh` converts it, by hand to look at it and in every build through `saturn_add_asset(... FORMAT mesh VIEW ...)`.
  Never write a converter of your own.
- `--sheet` writes its pictures, as the file has it beside converted, and `--costs` its costs as JSON. Look at the sheet
  yourself, then **show the person the choices with their pictures and their costs, and let them pick**: how many faces,
  which colours, how many frames and which ones look right are theirs.
- The costs are estimates, and one that nothing measured is `null`: say it isn't known. `saturn_add_model_cost()` makes the
  disc that measures them.
- A change to a face, a point or a colour goes in the model's decisions file, beside it, that the build reads by itself: never in the
  exported model. What takes an eye and many tries is the person's, in the window, `satmodel`.
- A model seen from one side can be drawn from a list worked out by the build (`FIXED`): less of the SH-2's time, and more of
  the VDP1's when the camera moves much.

## Making a game, or porting one

Before its first screen and its first file, read [reference/game-structure.md](reference/game-structure.md): how a
Saturn game is laid out so it starts and loads as a commercial one does (a small first program, a screen at once,
loading screens that move, the disc read in long runs and in reading order, loads per mode and level, memory without
a cartridge) and the numbers to measure before a disc is ready. A game that reads all its data before it draws shows
the player a black screen while the drive works.

Then write the game's `STRUCTURE.md` before the code that loads: the scenes (each one's code, what it reads on
entering, the screen while it reads), the disc in reading order, each memory zone with no cartridge, the cartridge as
a cache, the rules, where it stands, and the order of the work. A port or a decompiled game runs whole with the 4 MB
cartridge first (rule 6); taking it off starts with a census of what each scene reads, and nothing is sized before it. From then on every session reads `STRUCTURE.md` before it
starts, puts its work in its place there, and leaves "Where it stands" true.
