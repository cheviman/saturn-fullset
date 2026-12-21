<!--
	Name:         traps.md
	Description:  The traps a Janus program falls into, and the measurement method that tells a result from a guess
	              (#52)
	Version:      0.1.1
	Created:      17-12-2026
	Modified:     21-12-2026 (0.1.1: the variable mode's bottom rows, #924); 17-12-2026
	Author:       Sebastian Toyos
-->

# Known traps

Each was hit by a real program and is in Janus's guides; the fix is in the line after it.

## Running and measuring

- **The BIOS runs first.** A disc's program starts near frame 855 (the BIOS's logo and checks before it). A run
  of fewer frames shows the BIOS, not the program; a breakpoint "never hit" in 500 frames may just be early. Run
  1200 frames or more (`janus run` and `janus check` do).
- **The disc and the ELF must be the same build.** After a rebuild, `load` the disc again before using addresses
  from the new ELF.
- **`janus check` reads `build/saturn`** (the Release preset), not `saturn-debug`: build that preset before checking.
- **`janus check --accept` makes whatever was drawn the reference.** Accept only a frame you have looked at and know
  to be right, never to make a FAIL go away.
- **Debug and Release differ**: Debug is `-Og` with crash symbols, Release `-O2` without; a NULL dereference is an
  `abort()` at -O2 and a silent ROM read at -Og (address 0 is the BIOS ROM, it doesn't fault).

## Code

- **A pad's `held` is a level, not a press.** Act on a press with the edge: `pressed && !previous.pressed`
  (libgame2d's `isButtonPressed`).
- **Both SH-2s' caches**: data the other CPU wrote is read cache-through or after a purge (SH7604 Hardware Manual
  p. 219). The job system handles a job's argument and result; anything else is yours.
- **The divider in a handler**: no `fix16_div`, normalization or projection in an interrupt handler (they use the
  DIVU, which the program's division may hold); C's `/` there.
- **VDP2 registers show at the next sync**: Janus writes its shadow at V-blank (`vdp2_sync`), so a register set
  and read back the same frame on the screen hasn't changed yet.
- **Your own VDP1 list in the variable mode leaves a trail at the bottom.** With `vdp1_sync_interval_set(-1)` the
  V blank's erase reaches only the top 179 of 224 rows on NTSC; on the console the rows below keep the sprites of
  earlier frames, and the emulators, which erase everything at once, show nothing wrong. Open each list with
  `vdp1_sync_erase_cover_set()`'s polygon, after the clip and local coordinates ([hardware.md](hardware.md));
  libgame2d and libmic3d do it for their programs.
- **VDP2 planes need their cycle patterns**: a plane set by hand without its bank reads placed shows wrong cells,
  and nothing reports it. liblayer2d's `plane_banks` places them.
- **Memory by zone, never by address**: high work RAM's `malloc`, low work RAM's `lwram_malloc`, VRAM through the
  layers ([hardware.md](hardware.md)). The program and its stacks are in high work RAM; a big buffer placed by
  address can land on them.
- **Stacks are small**: 8,704 bytes on the master, 4,096 on the slave by default. Big arrays go `static` or in a
  heap, not on the stack; `saturn_add_disc`'s `IP_MASTER_STACK_SIZE` and the others raise them.
- **The product ID**: without `IP_PRODUCT_ID` a disc says `JANUS`, which picks no cartridge in an emulator that
  chooses one by product ID.
- **libsgl and the other layers** set the VDP2's registers through different copies: a program uses one face or
  the other for them, never both.

# The measurement method

A result is what was measured, with what it was compared to. These hold for anything a program or a fix claims:

1. **No probe reports without a control.** Run the same measurement where the answer is already known (the old
   code that must fail, a case with a known value). A probe that passes where it should fail measures nothing.
2. **A frame is right only beside a reference**: the console, or an expected frame someone checked against one.
   Never because it looks fine in the emulator.
3. **A test written against what the program does today fossilizes its bug.** The expected value comes from
   outside: the hardware manual, a spec, a reference computed another way.
4. **An optimization is faster and changes nothing else**: the frame's hash (`run` with `hashes: true`, or
   `janus check`) stays identical. A changed hash is a change in behaviour, not an optimization.
5. **A/B comparisons alternate**: run A and B in turns, each in every position, and read the sign of the
   difference run by run, not one average.
6. **Say what wasn't measured.** A change that was only built, or only run in the emulator, is reported as that.
