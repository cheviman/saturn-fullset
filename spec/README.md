<!--
	Name:         README.md
	Description:  What spec/ is: the clean room's output for SGL and SBL (#22), and how it is made and read
	Version:      0.3.1
	Created:      28-11-2026
	Modified:     31-12-2026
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
  - `constants`: object-like macros with their value, signedness and size in bytes. An enumeration's
    names are not here but in its `values` under `types` (#523): `ON` and `OFF`, which system.md's
    records pass to slDynamicFrame, are `enum booleanSwitch`'s 1 and 0, from `sl_def.h`. In C each
    is a constant of type int (signed, 4 bytes), and none is a macro: with Sega's headers `#ifdef ON`
    and `#ifdef OFF` are false (the compiler, 07-12-2026). So a header that also defined one as a
    macro would turn its name inside the enumeration into a number.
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
  - Five modules open with a part that is not one function's. `system.md`: the state
    `slInitSystem` and the frames leave, which every record is a difference against, for each
    resolution SaturnRingLib uses, and what one empty frame writes (#255), then what SGL's link
    expects of a program: the symbols, the memory map, what SGL's start does before `main`, where
    the work area lands and what the IP changes (#260), then the five variables SaturnRingLib
    declares itself, one section each: what slInitSystem leaves in them, what the frames change and
    what writing them changes (#257). `math.md`: the sine and cosine table the
    rotations use, for every ANGLE (#256). `event.md`: how the events were measured, what
    slInitSystem leaves in the lists (nothing: the program calls `slInitEvent`), and who runs the
    list and when (only `slExecuteEvent`, where the program calls it), then the five variables
    (#306). `sprite.md`: VDP1's list in a frame with several commands, for the sprite and the polygon
    functions: its tables, the order, the z and the coordinates that return 0, the corner a command
    starts at, when SGL reads a model, and what happens past each size of the work area (#271).
    `polygon.md`: models with several faces (#271).
- `sgl/records/<function>.txt`: measured pairs too many for a section, one line each, what went in and
  what came out in hex (#256: `slInversMatrix`, `slLookAt`, whose exact rules `math.md` has since
  #1254, with the kinds the first files lack in `slInversMatrix_general.txt` and
  `slLookAt_general.txt`). They are the reference an implementation is checked against.
  - The 14 scroll functions of #270 (the maps, pages and bit maps) have an exact rule in their
    sections, and their files hold the rest of the run each section starts: one line per step, its
    calls with every argument as a value, then `->` and the VDP2 registers that differ from the
    base state. A step is one or more calls, or a write to `VDP2_RAMCTL`, SGL's copy of RAMCTL, and
    the lines are in the order the program ran them: each one starts from what the ones before it
    left, the section's lines first (a bit a call doesn't clear carries over). `scroll_mixed.txt` is
    one more run, of the 14 functions one after another, from the base state.
  - The `list_*.txt` files are #271's: `list_frames` (each frame's tables), `list_sort` and
    `list_depth` (the order), `list_sprites` (one command for each call of the three sprite
    functions), `list_corners` (the corner a command starts at), `list_models`, `list_limits`,
    `list_z` (what the calls return) and `list_sines` (the sizes of `slDispSpriteHV`'s cosine and
    sine); `list_turns` is #361's (the same two with their sign, and turned sprites whose dots
    depend on their last digit). Each one
    opens with how its lines are written; the calls have every argument as a value, and a model its
    points, faces and attributes.
  - `event_open.txt` (#331) has the calls and what they left in the lists, in `event.md`'s notation.
    The ones of #250 are `slScrMatSet.txt` (matrices and the rotation table they give),
    `slConvert3Dto2DFX.txt`, `gouraud.txt`, `near_clip.txt` and `smpc_ports.txt` (the SMPC registers
    each call writes). #251's are `gfs.txt`, `cdc.txt` (with the CD block's commands), `snd.txt`,
    `pcm.txt` and `cpk.txt` (the movies' SHA-256, how they were made and each picture's CRC-32).
    Each one opens with how its lines are written.
  - Those of 25-12-2026, on the native of commit cad81ca2: `list_limits_modes.txt` (#849),
    `depth_near.txt` (#626), `dma_purge.txt` (#981), `scroll_ktable.txt` (#947), `smpc_entries.txt`,
    `smpc_commands.txt` and `gfs3.txt` (#948), `snd_analysis.txt` and `snd_data.txt` (#1004),
    `list_corners_far.txt` and `model_read.txt` (#386), `onchip.txt` (#536), and
    `slScrAutoDisp_places.txt`, `rotation_copy.txt`, `lit_texture.txt` and `dma_count.txt` (#934).
  - Those of 29-12-2026, on the native of commit a9ed3799:
    - `list_dirs.txt` (#549).
    - `synch_late.txt` (#550) and `synch_fbcr.txt` (#1206).
    - `list_far_calls.txt`, `list_least_z.txt`, `list_near_key.txt` and `list_near_out.txt` (#1056).
    - `cdc.txt`, measured again, and `cdc_states.txt` (#1109).

### Which program ran a line

A program that draws can leave something for its own later frames (what a table's unused words hold,
the level of `slZdspLevel`, the angle of `slPerspective`) and nothing for another program, so a
`list_*.txt` file whose lines are scenarios says which program ran them (#548), in a line of its own
above the first one:

    # program NAME: scenarios A to B
    # program NAME: scenarios A to B, one a line
    # program NAME: scenarios A to B; X to Y are in FILE

- The scenarios from A to B are the ones between that line and the next `# program` line, or the
  file's end, in the order of their numbers. With "one a line" the lines don't print the number: the
  first is A.
- A name is one program in all the files. A program starts at its scenario 0: the work area cleared
  to 0, `slInitSystem(TV_320x224, texture table, 1)`, and 8 frames with nothing drawn. Its scenarios
  then run in the order of their numbers, each one 4 frames long with two empty frames before it, and
  what one leaves is there for the ones after it, whichever file they are in: "X to Y are in FILE"
  says where the rest of the program's are.
- A file with no such line is one program, or says in its own header which programs it has.

[`check.py`](check.py) checks these lines: the scenarios under each one are the ones it says, each
program's go from 0 to its last with none missing and none twice, and FILE has the ones it is said to
have.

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

## Where it stands (28-11-2026; 30-11-2026 and 01-12-2026 for #270, #271, #361, #331, #250 and #251)

- **`py spec/check.py` counts what is measured** and lists what is open. Some sections have a
  sentence checked against their record (the 14 scroll functions of #270, the functions of #250's
  last part, below, the sprite functions of #271, the matrix functions, the scroll positions and scales, DMA, the polygons, perspective,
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
  Nothing is set back between the calls of that program, so a line also keeps what the lines
  before it left, as #270's lines do. "Argument 1, bit by bit against 0" lists what differs from
  the line with the argument at 0, so a bit there may be one a line before it set and its own
  call didn't clear: `slPlaneRA`'s "bit 3: PLSZ 0C00" is bit 3 setting 0800 with 0400 left by
  bit 2's line, and #270's records give `slPlaneRA(3)` alone as PLSZ 0300 (#380).
- **The scroll functions that take an address or a buffer (#270)**: the 14 whose records passed the
  probe's own buffers now have each call with every argument as a value, the address changed one bit
  at a time (and `sl16MapRA` and `sl16MapRB`'s 16 bytes one bit at a time), every page size and
  plane size, and a rule that gives every register it names in every line, in the sweep's order and
  in reverse, and every VDP2 register in the mixed run. The issue's title says 13; its list has 14
  names, and all 14 needed it. These runs are on the native of commit 4eac812; the control is the
  same binary with the calls off, and one old record (`slPageNbg3`'s) gave the same words again.
  The published text alone, parsed and replayed from the base state, gives the registers of all 5928
  lines; with one argument bit broken in each of the 17 runs, every run reports it.
- **VDP1's list (#271)**: the rules at the head of `sprite.md` and `polygon.md`, and the sections
  of `slSetSprite`, `slDispSpriteHV` and `slDispSprite4P`, now measured with a texture table, are
  models checked in 51,496 cases with no difference. Seven models broken in one place each miss.
  The text alone gives the 544 sprite calls and the 114 orders of `list_sort.txt`; with one bit
  turned over in each line, all 608 lines that hold a command or an order are reported (the other
  50 say "no command"). The native is the one of commit 4eac812. What isn't a rule is `//?`:
  the list when quads pass `MaxVertices`, and why
  `SpriteBufSize` too small stops the program.
- **`slDispSpriteHV`'s sine, cosine and rounding (#361)** are exact rules now: the two values in
  all 65535 angles that turn a sprite, and how its corners are rounded, read to 1/65536 (1080
  readings), with 320 new commands and the 117 turned ones of #271. Written again from the text
  alone, the rules give every line of the records, and five rules broken in one place each don't.
- **The native of commit 31809f2a (30-11-2026)**, the one #361 and what comes after it were measured
  on: nine older programs (of #22, #255, #256, #306 and #271) run on it again print the same
  text and leave the same VDP1 VRAM, VDP2 VRAM and color RAM. The seven first run on the native of
  28-11-2026 leave another TVSTAT, 12787 other bytes of sound RAM and 3 of the SCSP's registers, the
  same ones in all seven: they are what the BIOS left, and came with the native's own changes of 28
  and 29-11-2026. The native of commit 4eac812 and this one give the same hashes in every frame of
  the one run on both. The records are differences between two runs of the same native, so none changes; the
  comparison of two IPs in `system.md` gives a few other numbers, and they are there.
- **Round 2's last part (#250)**, on the native of commit 31809f2a: the functions round 1 and its
  sweeps showed nothing of. These are rules now, and each one gives every line of its record when it
  is written again from the text alone, and doesn't when it is broken in one place:
  - the rotation table of `slScrMatSet` in 480 cases (the coefficient address in 479, the other one
    passes 32 bits), `slScrMatConv` (2000 matrices against `slInversMatrix`), `slMakeKtable`'s 32768
    longwords, and `slConvert3Dto2DFX`'s 400 calls;
  - Gouraud shading with `slPutPolygonX`: the index of 960 vertices, and the 256 words of 8 color
    tables;
  - the port functions, INTBACK and `slRequestCommand`: 116 lines. The ones that refuse return
    FFFFFFFF while INTBACK runs, which is what #252 had found for four of them, and work after
    `slIntBackCancel`.

  The other ones have their text and record: `slRparaInitSet`, `slCurRpara`, `slBack1ColSet`'s color
  in VRAM, `slCurColor`, `slTVOn`, `slTVOff`, `slSlaveFunc`, `slIntFunction`, what `slSynch` waits
  for, and `slNearClipFlag`, whose moved corners follow the far points' rule (#386).
- **When a change is written**: VDP2's registers, in the transfer after V-blank-in (above), but
  slTVOff writes TVMD in the call too. The rotation tables go to VDP2 VRAM in every V-blank with
  RBG0 or RBG1 on. The writes of `slBack1ColSet`, `slMakeKtable` and `slPrint` to VDP2 VRAM, and of
  the port functions to the SMPC, are made in the call. `math.md`'s functions are over when they return: their records
  read the matrix, or what they wrote, right after the call.
- **What #250 left** is each section's `//?`. Some sweeps stop partway (a variant SGL doesn't come
  back from, said in the section), and arguments are changed one at a time.
- **The SBL functions and SGL's PCM (#251)**, on the native of commit 31809f2a, with files, CD-DA
  tracks and movies of the probe's own. The sound driver and its area map are Sega's, and only
  where they go is given. Each of the 51 functions has its record:
  - GFS's 15 functions: a model written from the text alone gives the record;
  - CDC's five: the CD block command of each call, in 27 calls;
  - SND's commands, which entry they take, and the CD's level and pan in the SCSP: 27 lines. What the
    analysis gives with sound, SND_MoveData's map and an effect's file came with #1004;
  - CPK's 19: a decoder written from Cinepak's public description and the colors in `cinepak.md`
    gives the 90 pictures of the one-strip and two-strip movies, byte by byte. Pictures of three
    strips come out wrong, and chunks with an odd size stop the program;
  - `SYS_Exit` and `SYS_CheckTrack`, which end in the BIOS's CD player, and the state it is entered in (#1205).

  The PCM functions are measured with sounds that don't have to refill their buffer. Longer ones are
  measured only for whether the program goes on when they end: it does, on the console (two sizes)
  and on the native (35 sounds). The native of 1129befd stopped there when the last piece was 1 to 6
  bytes, by its SCU DMA timing, fixed since (`slPCMOn`, #399).
- **Open**: every function has a record now, but that doesn't mean all of it is known. What isn't is
  `//?` in each section, and `py spec/check.py` lists the sections with one in three kinds: open
  (the native can still answer something), console only, and generic (only the sweep's edge, which
  no measurement closes). The one thing measured on the console is #399 (06-12-2026).
- **The judge's reference**: SaturnRingLib's 39 samples build with Sega's SGL and our toolchain
  and run 1500 frames on the native, and each gives the same per-frame hashes in two runs. 35 are
  of 28-11-2026, linked with a stand-in `_exit` (#247). The last four are of 21-12-2026, linked
  with SaturnRingLib's own link line and full ISO 9660 names on the disc (#248): `Makefile - pre
  and post build`, `SRL - Modules`, `STL` and `VDP2 - RBG0 Rotation Parameters`. `STL` needs one
  flag SaturnRingLib doesn't pass: with its `-DNO_SGL_STDLIB` nothing declares `memcpy` in `tlsf.c`,
  an error in GCC 14; as a warning, the code is the same as with the declaration.
  A reference is its disc, not only its program: `VDP1 - Sprites` built again gives the same
  program, but the disc's dates differ, and so does work RAM-H's hash from frame 691 on (nothing
  else in the trace); the disc of 28-11-2026 still gives its own trace.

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
- **The first frame that differs.** Color RAM and VDP2's registers are read through the native's
  MCP (#11) after every frame, in every program (Sebas, 14-12-2026, #16), so no frame is left out
  and no halving is needed. The read goes through the bus, as a CPU reads them, so the read-only
  registers give what the chip returns (TVSTAT's status, HCNT's and VCNT's latch), where the
  native's dump holds 00 (#363). The read after N frames is the trace's frame N - 1, as a dump is.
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

Some places can't be the same bytes in two programs, one linked with SGL and the other with libsgl. A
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
  A program that draws ends its list at a later table, and SGL leaves the same seven longwords after
  that END word. So the rule is applied, in each frame, at the END of the frame's list (the first
  table from 3 on whose CMDCTRL has END) and at every table the reference left with END and its own
  `SortList` and `Zbuffer` at +2 and +6 (an earlier frame's END that a shorter list left behind):
  +2 and +6 have to be each program's own addresses, and +0x0A to +0x1D aren't compared. Those
  tables are found in the reference only, never in the candidate. (#509's verdict, 08-12-2026: the
  three cubes of `sdk/tests/sgl_cubes` and the list probes of #386 items 7 and 12, linked with SGL,
  hold the two addresses there and nowhere else.)
  For a program whose VDP1 VRAM changes in every frame, the spec side reads VDP1 VRAM too after
  every frame through the native's MCP (#11) and applies the rules to each frame. Measured on the native at 165f7f9b: the read after 1500 frames equals
  the dump byte for byte; the reference against a second run of itself is EQUAL in every frame; and
  one byte changed in an END table is a DIFFER at +0x00, +0x01, +0x1E and +0x1F, a wrong address at
  +0x02 and +0x09, and no difference from +0x0A to +0x1D.
  Those bytes can outlive the END (#934): when a longer list later puts at that table a command that
  leaves words unwritten, a scaled sprite's +0x14 to +0x1B for one, the old END's stay there and differ
  as they did. A byte from +0x0A to +0x1D of a table that still holds, on each side, what that side's
  last END there left isn't compared either (read by Sebas, 25-12-2026). Seen in SaturnRingLib's
  CD - File reading, SMPC - Clock, SRL - Event and VDP1 - Clipping.
- **A program with the sound driver (#935)**: libsgl's driver is another program, so sound RAM and the
  SCSP's slots aren't compared, and the audio is, by `docs/decisions.md`'s rule, in full there: the same
  sounds in the same order, within 0.5 dB on each side, with no gap or repeated block, each starting
  within 15 frames of SGL's, and what the program reads back equal but for when a sound ends. Those frames count from the
  program's own call (the drive's play command, or the first turn of the loop that plays), not from
  the frame's number (read by Sebas, 25-12-2026): files load at another speed on each side, so the two
  programs reach the call at different times. What that lets through is anything a driver leaves in
  sound RAM, and a sound up to 15 frames late or early.
- **TVSTAT's bytes in the register dump (#363)**, 0x004-0x005: the register is read-only status
  (ST-058-R2), but the native's dump kept what was last written there, so they weren't compared
  until #363 was done. #363 was closed on 03-12-2026 and they are compared again: on #16's 21 discs
  (14-12-2026, main f983e4ae's native) they are equal in every frame from 683, read through the MCP.
- **HCNT, 0x008-0x009 of VDP2's registers** (Sebas, 14-12-2026, #16): read only, and with EXTEN's
  EXLTEN at 0 it holds the H counter latched when the CPU last read EXTEN (ST-058-R2 section 2.5),
  so its value is the dot that read fell on: a time of the code that reads it, not a state either
  library leaves. Two programs linked with SGL itself differ there: in #16's event probe the
  references of s0 and s2 hold 0264 and 025C, their last EXTEN reads, in slInitSystem, 13 master
  cycles apart. A verdict doesn't compare timing, so these two bytes aren't compared; VCNT
  (0x00A-0x00B) is. What that lets through is a candidate whose last EXTEN read falls on another
  dot, or that never reads EXTEN, which only a program that reads HCNT back could tell; the native's
  HCNT isn't the console's either (#786). The rule's controls (14-12-2026, main f983e4ae's native,
  the reference s2 against a copy of its own run with one byte changed in every frame's register
  read and in the dump): at 0x008 or 0x009 no difference; at 0x004, 0x007, 0x00A and 0x00B a
  DIFFER. Under it #16's 21 discs on libsgl at main f983e4ae are EQUAL in every frame from 683.
- **A second window's local coordinates command, words 10 and 11** (#509, Sebas, 08-12-2026): in a
  frame with two windows SGL leaves there an address of its own work area (`sgl/sprite.md`, "A
  second window's two commands"), which a program without SGL's code can't work out. In every table
  from 3 on whose CMDCTRL is 000A in the reference, in the frame's list or left behind its END, the
  four bytes +0x14 to +0x17 aren't compared; such tables are found in the reference only. What that
  lets through is anything the candidate leaves in those 4 bytes. The rule's controls, on the
  records' probes of #386 items 7 and 12 linked with SGL (a frame with two windows, and a command
  left behind END): one byte changed at +0x14 or +0x17 is no difference, at +0x00, +0x12, +0x13,
  +0x18 and +0x19 a DIFFER, and each image against itself is EQUAL. The three cubes and m224 and m704
  hold no such table.

For #16's discs the frames are compared from 683 on, when both programs have started. In another
request, the verdict gives the frame it starts at and how it was found. The replacement's check, on a
program linked with SGL that copies a random block over both regions: its VDP2 VRAM differs from the
reference in 19232 bytes before the replacement and in none of the 512 KB after it; with one byte of
the replaced block flipped, it differs in exactly two, one in each region. On libsgl's discs (#362,
05-12-2026: the records' event probe, its 21 discs built against libsgl at 1129befd and run on that
commit's native): the block is found once in each disc; after the replacement both regions equal the
reference's in all 21; without it they differ in 5522 bytes inside the two regions (s2); and with one
byte of the replaced block flipped, in exactly two, one in each region.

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
its section there. It prints what is still open, in three kinds: "open" when a `//?` asks
something the native can answer, "console only" when every `//?` left asks only for the console
(they wait for a console probe or the cable, #1 and #2), and "generic" when the only one left is
"values outside the sweep, and arguments swept together", which no measurement closes.
