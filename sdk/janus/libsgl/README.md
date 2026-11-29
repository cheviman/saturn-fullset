<!--
	Name:         README.md
	Description:  libsgl, the SGL face (#18): what it is, where its parts come from, how it is checked
	Version:      0.2.0
	Created:      28-11-2026
	Modified:     29-11-2026
	Author:       Sebastian Toyos
-->
# libsgl: the SGL face

SGL's and SBL's names, structures and behavior on top of Janus, so that SaturnRingLib (#82) and SGL games
build against our code instead of Sega's library (#18). It is written on the implementation side of the
clean room ([`docs/cleanroom.md`](../../../docs/cleanroom.md)): from [`spec/`](../../../spec/README.md), the
hardware manuals and Janus, never from Sega's material.

## The parts

| | what | from |
|---|---|---|
| `include/<header>.h` | the headers a program includes by name (`sgl.h`, `sl_def.h`, `sega_gfs.h`...): types, enumerations, constants, prototypes, variables | written by `gen_interface.py` from `spec/sgl/interface.json`; never edited by hand |
| `include/<header>_macros.h` | each header's macros, included at its end | written by hand from the behavior `interface.json` gives each macro in words |
| `interface_check.c` | every structure's size and member offsets, every enumeration and every constant's value, size and signedness, asserted at compile time | `gen_interface.py`; built into the library, so every build checks the layouts |
| `macro_check.cpp` | which field each accessor names and what the computed macros give, asserted at compile time | by hand, from `interface.json`'s sentences |

A program asks for it as `LIBRARIES sgl` (`saturn_add_disc`), which adds `include/sgl/` to its include
path and gives it libsgl's start in place of Janus's.

## The start (#269)

A program on libsgl starts as one linked with SGL does (`spec/sgl/system.md`, "What SGL's start does before
main", #260), not through Janus's `__sys_init`, which initializes the chips and clears VDP1 VRAM, both frame
buffers, VDP2 VRAM and color RAM before `main`: SGL keeps what the BIOS left there.

| | what |
|---|---|
| `common/sgl-crt0.sx` | the program's first instruction, in place of `janus-crt0.o`: the stack at `MasterStack`, every interrupt masked |
| `start.c` | the BSS zeroed, the master's thread-local block where SGL's GBR points (0x060FFC00), the heap up to `TransList`, the constructors; no chip register |
| `sgl_start.sx` | SGL's start, in its section `SLSTART`: R15 `MasterStack`, SR 00F0, GBR 060FFC00, then `main` |
| `workarea.c` | the work area of a program that defines none: SaturnRingLib's defaults as system.md measured them, in the program's BSS |
| `common/specs/sgl-main.specs`, `common/ldscripts/sgl-start.x` | the start files `saturn_add_disc` gives a program with `LIBRARIES sgl`, and the link's check that the thread-local block fits above GBR |

`slInitSystem` then starts the Janus pieces libsgl uses (the CPU and the slave, the SCU, the V-blank
handlers that commit the VDP2 shadow), without Janus's VDP init. A disc meant to give the reference's frames
boots with the reference's IP (`saturn_add_disc`'s `IP_BIN`; `sdk/tests/sgl_system`'s `SGL_SYSTEM_IP_BIN`):
the BIOS's boot, and what it leaves, follow the IP (#260).

## Checking it

```
py sdk/tests/sgl_interface.py --srl <SaturnRingLib checkout without modules/sgl>
```

checks that the headers are what `gen_interface.py` writes, the two checks above, every header alone from C
and from C++, and every SaturnRingLib sample compiled (not linked) against them. How to check SaturnRingLib
out without Sega's `modules/sgl` is in the script's header.

## Where it stands (29-11-2026)

- The interface: 188 functions, 97 types, 144 constants, 43 macros, 24 variables, as `interface.json` has
  them. SaturnRingLib's 38 samples compile against it; the 39th needs its own pre-build step.
- The functions come module by module, from `spec/sgl/<module>.md`:
  - **math** (`math.c`, `math_internal.h`, `sine_table.inc`): 23 of its 25. On the native, `py
    sdk/tests/sgl_math.py <reference>` gives 23 of math.md's 30 cases word for word (the stack, get, load,
    unit, transpose, translate, scale, every rotation, the point, four of slLookAt's six); on the PC, `py
    sdk/tests/sgl_math_records.py` runs `spec/sgl/records/`: slInversMatrix 492 of 646 cases, slLookAt 46 of 83.
    What differs is what math.md's rules don't reach yet (#256): slInversMatrix's general rotation part,
    slLookAt's turn by the angle (the last bit) and its view straight up or down. The sine is SGL's,
    `gen_sine.py` writing it from math.md's rule and checking its SHA-256. `slCheckOnScreen` and
    `slConvert3Dto2DFX` are not there: math.md gives one value each for arguments it doesn't state, and no
    rule.
  - **system** (`system.c`, `sgl_internal.h`, `base_state.inc`): slInitSystem, slSynch, slDynamicFrame,
    slTVOff, slTVOn, slDMACopy, slDMAWait, DMA_ScuMemCopy, slIntBackCancel, and the variables SaturnRingLib
    declares itself (SynchConst, SynchCount, MsScreenDist, VDP2_EXTEN, VDP2_RAMCTL, #257).
    `gen_base_state.py` writes the base state from system.md (#255); `py sdk/tests/sgl_system.py <reference>`
    dumps `sdk/tests/sgl_system`'s four discs (TV_320x224, 320x240, 320x256, 704x480) at frame 1200 and finds
    every VDP2 register, VDP1 table, grey ramp, color RAM word and VDP2 VRAM region slInitSystem writes equal to
    system.md's, and, with libsgl's start (#269), what the BIOS left kept everywhere else: m224's whole VDP1 VRAM
    hashes as system.md gives it, even on Janus's IP. Color RAM's BIOS bytes follow the IP (#260): with Janus's
    they are not the reference's, and `--ip-bin` boots the discs with the reference's to check them. SGL's own
    19552 bytes of VDP2 VRAM data are still zero here (#255 gives them by hash only).
    `slCheckIntBackSet`, `slIntFunction`, `slSlaveFunc`, `SYS_CheckTrack` and `SYS_Exit` are not there: system.md
    has no record of them.
  - **scroll** (`scroll.c`): 17 of its 62 functions so far, each checked against its records by `py
    sdk/tests/sgl_registers.py --cc gcc` (built and run on the PC, the copy of the registers in an array): every
    call of round 1 and round 2 replayed in order from the base state, all 144 registers compared after each,
    16 to 36 states per function. 15 more have records that replay only with the probe's buffers (#270); the
    other register functions are still drafts.
  - The other modules: sprite and polygon need the VDP1 list's records (#271).
