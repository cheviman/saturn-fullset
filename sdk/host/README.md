# A game's logic on the PC

The host component builds a 2D game's own sources with the PC's compiler, against the same `game2d.h` and `gamemath.h`,
and plays it with no window: some thousands of frames take a fraction of a second. It is for iterating on the logic
(the enemies' paths, the hits, the score, a level's timing) with the PC's debugger, sanitizers and tests at hand (#27).

**It isn't a judge.** It knows nothing of how the console draws, sounds or how long a frame takes there. What it says is
that the logic does what it says; the emulator and the console say the rest.

## Using it

In a CMake project of its own, beside the game's, configured with the PC's compiler and no toolchain file:

```cmake
cmake_minimum_required(VERSION 3.21)
project(mygame_host LANGUAGES C)
find_package(Janus REQUIRED COMPONENTS host)   # -DJanus_DIR=<janus>/share/janus/cmake
saturn_add_host(mygame_host SOURCES main.c play.c LIBRARIES game2d)
saturn_add_asset(mygame_host player.png FORMAT sprite4 FRAME 32x24)
```

`saturn_add_asset` is the disc's: the same line in both projects. A song needs no sound driver here, and a QOA
(`FORMAT qoa`) isn't taken.

The program is the game, its `main` included, with these options:

- `--frames <n>`: how many frames to play. The program ends with the last one's `endFrame`, with exit code 0.
- `--input <file>`: the pads, a line for each change: `<frame> <player> <buttons>`, the buttons' names joined with `+`,
  or `-` for none: `100 1 START`, `110 1 A+UP`, `300 1 -`. They stay down until that player's next line.
- `--trace <file>`: a line for each call that draws, plays or loads, with its arguments, and `endFrame <n>` at each
  frame's end. Two traces compared say in which frame a change to the logic first shows.

An assert of libgame2d's stops the program naming the rule broken, as on the Saturn. The game's own variables are
reached by a source of the project's: [`tests/host/ember_state.c`](../tests/host/ember_state.c) includes `play.c` and
writes them at the end.

Without `LIBRARIES game2d` the program is the sources given, with their own `main`, and gamemath: a unit test of a
game's arithmetic.

## What is the Saturn's and what isn't

| Part | On the PC |
|---|---|
| gamemath | its own sources, compiled as they are. The SH-2's instructions its headers use have a C version, and the division unit and the MAC registers are here (`include/cpu`, `gamemath_host.c`) |
| libgame2d's actions, animations, buttons, collisions, scenes, sound slots and music | its own sources, compiled as they are |
| libgame2d's drawing, maps, windows and loads | this folder's: the arguments are checked as on the Saturn, `getTile`, `measureText` and the frame count answer the same, and nothing is drawn |
| the rest of Janus (the chips, libmic3d, the CD, saving) | not here: the build stops at the `#include`, or at the link for the SMPC's and the SCSP's calls, whose headers `input.h` and the sounds need. No function here does nothing in its place |

What the PC doesn't know, so a run can pass here and fail there: the time a frame takes and the frames the console
misses, VDP1's and VDP2's memory and the sound RAM the driver takes, the alignment and the order of bytes of data the
game reads by casting pointers (the SH-2 is big-endian and stops at an unaligned access), the size of a `long` and a
pointer (4 bytes there), and what C leaves to the compiler: the order of the
calls in `f(random(), random())`, or an `int` that overflows (`-fsanitize=undefined` finds those here). `printf` writes on the terminal.

GCC or clang, on Windows (MinGW-w64), Linux and macOS. Visual C++ doesn't take Janus's headers, and CMake says so.

## How it was checked

[`tests/host.py`](../tests/host.py) compares it with the Saturn's side on the native emulator: a hash of 512 calls of
each of gamemath's functions, and EMBER TIDE, unmodified, after a stage and a boss: every variable of its `play.c` is
the same in the emulator's work RAM and on the PC. On the Saturn a button reaches the game two frames after the one it
is pressed in; here, in the frame its line says.

```
python3 sdk/tests/host.py --host-tools build/tools
python3 sdk/tests/host.py --host-tools build/tools --sdk build/sdk --control
```
