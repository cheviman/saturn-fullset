<!--
	Name:         README.md
	Description:  What spec/ is: the clean room's output for SGL and SBL (#22), and how it is made and read
	Version:      0.1.0
	Created:      28-11-2026
	Modified:     01-12-2026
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
| types | 97 | 245 |
| constants with a value | 144 | 939 |
| macros described in words | 43 | 399 |
| variables | 29 (24 the headers declare, 5 SaturnRingLib declares itself) | 29 |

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
    SaturnRingLib's code names it). The event and work functions have `srl` 0 (#306):
    SaturnRingLib never calls them, so they are in for libsgl's sake, with the spec side's own probe
    as their witness.
  - `types`: typedefs, structures, unions and enumerations, with every member's offset and the
    structure's size, as GCC 14 for the SH-2 lays them out.
  - `constants`: object-like macros with their value, signedness and size in bytes.
  - `macros`: the rest of the macros (function-like ones, and the ones without a constant value),
    each with its behavior in one sentence.
  - `variables`: what the headers declare `extern`, and who defines it. `program`: the program
    defines it and the library reads it (SGL's work area: buffers, sizes, stacks). `library`: the
    library defines it and the program reads it. Five have `header` null (#257): no Sega header
    declares them, SaturnRingLib's own code does (`declared_in`), with its type; LIBSGL.A defines
    each as an address only, so `size` is the gap to the next symbol and `library_address` that
    address, and `module` names the file their behavior is in. Five more have `header` and
    `declared_in` both null (#306): the event list's own variables (`EventTop`, `EventLast`,
    `EventNow`, `EventCount`, `WorkCount`), which neither a header nor SaturnRingLib declares; their
    type is the one the probe measured them to hold.
- `sgl/<module>.md`: the behavior of each function, one section per function. Each section says
  what the function changes that a program or the hardware can see (registers, video memory, color
  memory, sound memory, the return value, what it writes through its pointers) and when (at the
  call, or at the next frame's V-blank), with the measurement that backs it. What was not measured
  is marked `//?` with what is known.
  - Three modules open with a part that is not one function's. `system.md`: the state
    `slInitSystem` and the frames leave, which every record is a difference against, for each
    resolution SaturnRingLib uses, and what one empty frame writes (#255), then what SGL's link
    expects of a program: the symbols, the memory map, what SGL's start does before `main`, where
    the work area lands and what the IP changes (#260), then the five variables SaturnRingLib
    declares itself, one section each: what slInitSystem leaves in them, what the frames change and
    what writing them changes (#257). `math.md`: the sine and cosine table the
    rotations use, for every ANGLE (#256). `event.md`: how the events were measured, what
    slInitSystem leaves in the lists (nothing: the program calls `slInitEvent`), and who runs the
    list and when (only `slExecuteEvent`, where the program calls it), then the five variables
    (#306).
- `sgl/records/<function>.txt`: measured pairs too many for a section, one line each, what went in and
  what came out in hex, for a function whose exact rule is not reached (#256: `slInversMatrix`,
  `slLookAt`). They are the reference an implementation is checked against.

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
   - Sprites and polygons hold for one frame (SGL's list is redrawn every frame), so for the
     functions that draw, the case runs in every frame and the dump holds the last frame's VDP1
     list. The 3D state functions (perspective, window, light, depth, Gouraud) are measured on a
     flat red quad drawn after them, against the same quad drawn without them.
   - The matrix functions are read back with `slGetMatrix` after the call, on a unit matrix.
   - VDP1 differences are given as command tables (32 bytes: CMDCTRL to CMDGRDA, VDP1 manual
     ST-013-R3, chapter 6); a table past the list's END is leftovers the VDP1 never reads.
   - Each "Measured:" record is written by script from the dumps, so its numbers are exact. The
     sentence above a record was written or checked by hand against the record; where there is
     none, the record is what is known.
3. **The judge's reference.** SaturnRingLib's samples are built with Sega's SGL and our toolchain
   and run on the native. #18's own build of the same samples has to give the same hash and image,
   frame by frame. The implementation side sees only the verdict.

The emulator is the native one. Where the console disagrees with it, the console wins (CLAUDE.md),
and a measurement taken only on the native says so.

## Where it stands (28-11-2026)

- **118 of the 188 functions are measured**; 39 of those have a sentence checked against their
  record (the matrix functions, the scroll positions and scales, DMA, the polygons, perspective,
  window, the display off, and the light, depth, flat color, Z display level and sprite command
  on a quad that uses them), the others have the records alone.
- **Round 2 (#250)** is in 81 sections: one call per frame in one program, each argument changed
  alone from the first call (an integer one bit at a time, FIXED and ANGLE through fixed values),
  read from the native's chip-register events, against the same program without the calls. A
  section with it gives each variant's call and what it left in VDP2's registers or printed, the
  argument bit maps (which register bits each argument bit moves), and when VDP2 got the change.
  For every function that changes VDP2's registers it came out the same: SGL writes its copy of
  the registers to VDP2 in the transfer after V-blank-in, about 150 to 170 master cycles after the
  V-blank-in interrupt, and never during the call.
- **70 are open (`//?`)**: the 51 SBL functions (GFS, CDC, CPK, SND, SYS), which need disc files, CD
  audio, a movie or the sound driver in the probe (#251); and 19 SGL functions whose effect is
  outside VDP2's registers, the VDP1 list and the probe's text, or needs a state the probe doesn't
  set up yet: the port functions (`slSetPortData1`, `slSetPortData2`, `slSetPortDir1`,
  `slSetPortExt1`, `slSetPortExt2`), the SMPC ones that lose the probe's text or stop the native
  (`slCheckIntBackSet`, `slRequestCommand`, #252), the Gouraud tables (`slInitGouraud`,
  `slSetGouraudTbl`, `slSetGouraudColor`: a Gouraud-shaded polygon is the case still to write),
  `slCurColor` and `slCurRpara`, the PCM ones (`slPCMOff`, `slPCMParmChange`, #251), `slSynch`,
  `slTVOn`, `slSlaveFunc`, `slIntFunction`, and `slRparaInitSet` (no case yet).
- **Partial**: `slNearClipFlag` (a polygon crossing the near plane is still to measure), and
  `slDispSpriteHV` and `slDispSprite4P`, whose records are round 1's without a texture table: with
  one, the probe stops inside them, and the case is the suspect.
- **Where round 2 stops short**: some sweeps stop partway (a variant SGL doesn't come back from,
  said in the section), the round-1 records of the functions that write VRAM (`slBack1ColSet`, the
  rotation tables) have no sweep of their VRAM yet, and arguments are changed one at a time.
- **Five SMPC functions** (`slCheckIntBackSet`, `slRequestCommand`, `slSetPortDir2`,
  `slSetPortSelect1`, `slSetPortSelect2`): after them the probe's serial text came back with
  characters lost, so their return values are not given. `//?` The cause is not known (#252).
- **The judge's reference**: 35 of SaturnRingLib's 39 samples build with Sega's SGL and our
  toolchain and run 1500 frames on the native, and each gives the same per-frame hashes in two
  runs. Of the other four, one needs #248 and three need build steps the spec side's script
  doesn't run yet. Building them took a stand-in `_exit` (#247).

## Asking for a verdict (#259)

The implementation side judges a build only through the spec side, which holds the reference
(`docs/cleanroom.md`). To ask for a verdict, #18 gives the spec side its disc (the `.cue` and its
image, built against libsgl) and names the reference it is built to match: a SaturnRingLib sample,
or one of the records' probe programs (such as the control program). The spec side runs both on the
native from power-on with the same BIOS, 1500 frames unless asked otherwise, and answers on #18 with
the verdict and nothing else:

- **EQUAL or DIFFER, and the frames compared.** Every frame compares the hashes of VDP1 VRAM, VDP2
  VRAM and sound RAM, and the frame's audio (sample count and hash). Work RAM and the CPUs' program
  counters are not compared: they hold each build's own code. The comparison can start at a given
  frame: the BIOS boots each disc from its own boot area (the first 16 sectors), so two discs whose
  boot areas differ can differ before their programs start, near frame 690.
- **The first frame that differs.** Color RAM and VDP2's registers are not hashed per frame by the
  native, so they are compared from memory dumps, at that frame or at the last one, and their
  first differing frame is found by halving the interval. `//?` That search assumes a difference,
  once it starts, stays; a difference that came and went before it is not excluded (#272: the
  native hashing both every frame).
- **At that frame, for each of VDP1 VRAM, VDP2 VRAM, color RAM, VDP2 registers and sound RAM:** how
  many bytes differ, in how many runs (differing bytes at most 4 apart are one run), and the first
  16 runs as an address range with the reference's bytes and the candidate's (the first 8 of each
  run): enough to place a difference, never a block of the reference. Addresses are offsets in each
  memory as the native's dump holds it.
- **The image at that frame** (or at the last one): equal, or how many pixels differ.
- **The text the programs send out on the SCI, when the request asks for it: EQUAL or DIFFER, and
  nothing else** (Sebas, 30-11-2026, from #16's verdict). It is one answer for all the discs of the
  request: never which scenario or which line differs, nor any of the text. The chips don't show what
  a program only keeps in work RAM (#16's event lists), so for such a program the text is what tests it.

Three places can't be the same bytes in two programs, one linked with SGL and the other with libsgl. A
verdict is a strict EQUAL (Sebas, 30-11-2026, #16), so each has its own rule, taken from what SGL does
and never from what a candidate does. A difference anywhere else, or against its rule, is a DIFFER:

- **SGL's own cells in VDP2 VRAM (#255, #362)**, the 9664 bytes that are at 0x25E00040 and again at
  0x25E60040. libsgl ships cells of its own, in one block of 9664 bytes that is not compressed and is
  in the disc exactly once, and the request names the repository file that holds the same bytes. The
  spec side makes a copy of the candidate's disc, replaces only that block with SGL's cells (checked
  against `system.md`'s SHA-256), and judges the copy. The cells and the copy stay on its machine. It
  doesn't judge a disc that already holds SGL's cells, or where the block is missing or is there twice.
  The verdict says the cells were replaced: its EQUAL covers where they go, not the drawings libsgl ships.
  For a difference inside those two regions it gives only the count and the offsets, never a byte:
  the reference's bytes there are SGL's own.
- **VDP1's command table 3, past END**, which the VDP1 doesn't read: after the END word SGL leaves
  seven longwords, 0x62 to 0x7D of VDP1 VRAM, and three of their words differ between two programs
  linked with SGL itself (`system.md`, "VDP1 VRAM"). The longwords at 0x62 and 0x66 have to be the
  addresses of `SortList` and `Zbuffer` in each program's own link, so the request names the
  candidate's ELF. The other five, 0x6A-0x7D (20 bytes), are addresses of SGL's own link, which a
  program without SGL's code can't work out and the spec doesn't give: they aren't compared (Sebas,
  01-12-2026, #412). What that lets through is a candidate that leaves anything in those 20 bytes,
  which only a program that reads that VRAM back could tell. While the seven longwords differ, VDP1
  VRAM's hash differs too. VDP1 VRAM is then compared from dumps, and one dump answers for the frames
  around it only while neither side's hash changes.
  `//?` A program that changes VDP1 VRAM in every frame can't be judged this way yet.
- **TVSTAT's bytes in the register dump (#363)**, 0x004-0x005: the register is read-only status
  (ST-058-R2), but the native's dump keeps what was last written there. They aren't compared until
  #363 is done.

For #16's discs the frames are compared from 683 on, when both programs have started. In another
request, the verdict gives the frame it starts at and how it was found. The replacement's check, on a
program linked with SGL that copies a random block over both regions: its VDP2 VRAM differs from the
reference in 19232 bytes before the replacement and in none of the 512 KB after it; with one byte of
the replaced block flipped, it differs in exactly two, one in each region. `//?` It hasn't been run
on a libsgl disc, since libsgl has no block yet (#362).

The judge's own controls, measured on SaturnRingLib's `VDP1 - Sprites` (28-11-2026): the reference
disc against itself gives EQUAL over the 1500 frames, image included; the same disc with one byte of
the texture the sample loads flipped gives DIFFER at frame 696, one byte of VDP1 VRAM, the frame the
texture reaches it. The rules' (30-11-2026): two programs linked with SGL, with `SortList` and
`Zbuffer` in other places, are EQUAL; one byte flipped in a dump (VDP1 VRAM, VDP2 VRAM, its
registers, color RAM and sound RAM), at each rule's edges and inside a compared address, is a
DIFFER, and at the bytes not compared (table 3's 20 and TVSTAT's 2) it isn't; table 3's 20 bytes
changed at once are still an EQUAL, and with the byte before or the byte after them a DIFFER (run
again on 01-12-2026 with #412's rule); and a difference in the cells, also across
their edges, shows none of their bytes. A memory dump after N+1 frames hashes as the trace's frame N and not as N-1, so the bytes
given are the differing frame's. The script runs the reference, so it stays on the spec side's
machine.

## Checking it

`py spec/check.py` checks that `interface.json` is well formed, that every function has its
section in its module's file, measured or marked `//?`, and that every variable with a `module` has
its section there. It prints what is still open.
