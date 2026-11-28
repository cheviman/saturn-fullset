<!--
	Name:         README.md
	Description:  What spec/ is: the clean room's output for SGL and SBL (#22), and how it is made and read
	Version:      0.1.0
	Created:      28-11-2026
	Modified:     28-11-2026
	Author:       Sebastian Toyos
-->
# spec/: SGL and SBL, as behavior

This folder is the only thing that crosses from the spec side of the clean room to the implementation
side ([`docs/cleanroom.md`](../docs/cleanroom.md)). The implementation session (#18) reads this folder,
the hardware manuals and Janus, and nothing of Sega's. Nothing here is Sega's code or comments: it
holds facts about the interface (names, types, layouts and values) and the observable effect of each
function, written in our own words.

## What it covers

The names **SaturnRingLib** uses (#82). SaturnRingLib is the witness: it is a current engine, and
real programs are written with it. Jo Engine no longer runs on SGL (#81, 28-11-2026). A name enters
the spec when SaturnRingLib's own code names it (its library, its samples and its SGL work area), or
when a function, type, variable or macro that entered needs it. The rest of SGL waits until a program
we care about asks for it, and that becomes an issue.

| | in the spec | in the headers |
|---|---|---|
| functions | 188 | 666 |
| types | 96 | 245 |
| constants with a value | 144 | 939 |
| macros described in words | 43 | 399 |
| variables | 24 | 29 |

The source is SGL 3.02j and the SBL parts as SaturnRingLib carries them (its commit 796552f, 03-11-2026).
SaturnRingLib edited those headers: its functions return `bool` and take `<stdint.h>` types where the
1990s headers had their own typedefs. The spec follows SaturnRingLib's edit, because that is what its
code compiles against. `//?` Whether the edit changed any layout or calling convention against
Sega's original headers was not checked: the original headers were not read.

## The files

- [`sgl/interface.json`](sgl/interface.json): the interface, as the compiler sees it.
  - `headers`: which header names exist and how many of the spec's names each one provides. A
    program includes `<sgl.h>`, `<sl_def.h>`, `<sega_gfs.h>` and the others by these names, so the
    implementation provides headers with the same names.
  - `functions`: header, module, return type, parameter types, and `srl` (how many times
    SaturnRingLib's code names it).
  - `types`: typedefs, structures, unions and enumerations, with every member's offset and the
    structure's size, as GCC 14 for the SH-2 lays them out.
  - `constants`: object-like macros with their value, signedness and size in bytes.
  - `macros`: the rest of the macros (function-like ones, and the ones without a constant value),
    each with its behavior in one sentence.
  - `variables`: what the headers declare `extern`, and who defines it. `program`: the program
    defines it and the library reads it (SGL's work area: buffers, sizes, stacks). `library`: the
    library defines it and the program reads it.
- `sgl/<module>.md`: the behavior of each function, one section per function. Each section says
  what the function changes that a program or the hardware can see (registers, video memory, color
  memory, sound memory, the return value, what it writes through its pointers) and when (at the
  call, or at the next frame's V-blank), with the measurement that backs it. What was not measured
  is marked `//?` with what is known.

## How it is made

On the spec side's machine, outside this repository:

1. **The interface comes from the compiler, not from the headers' text.** A unit that includes
   every header is compiled with `-aux-info` (normalized prototypes) and `-g` (types and layouts,
   read back from the DWARF). Each object-like macro is evaluated by GCC as a constant. Only names,
   types, offsets and values are kept.
2. **The behavior is measured.** A probe program, linked with Sega's SGL, calls one function after
   `slInitSystem` and 8 frames, then runs 8 more frames. The native emulator dumps VDP1 VRAM, VDP2
   VRAM, color RAM, VDP2's registers and sound RAM at frame 1200. The control is **the same binary**
   with the call switched off by one byte of data, so the timing up to the call is identical. Every
   byte that differs is the function's effect. Return values and output buffers leave through the
   master SH-2's SCI, which the native writes to a file (`--sci-out`).
   - The method's own control: two runs of the control give dumps equal to the byte, and
     `slScrPosNbg0(12.5, -3.0)` changes exactly SCXIN0, SCXDN0 and SCYIN0 to 000C, 8000 and FFFD
     and nothing else (VDP2 manual ST-058-R2, 16.1).
3. **The judge's reference.** SaturnRingLib's samples are built with Sega's SGL and our toolchain
   and run on the native. #18's own build of the same samples has to give the same hash and image,
   frame by frame. The implementation side sees only the verdict.

The emulator is the native one. Where the console disagrees with it, the console wins (CLAUDE.md),
and a measurement taken only on the native says so.

## Checking it

`py spec/check.py` checks that `interface.json` is well formed and that every function has its
section in its module's file, measured or marked `//?`. It prints what is still open.
