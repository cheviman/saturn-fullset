<!--
	Name:         README.md
	Description:  libsgl, the SGL face (#18): what it is, what it sits on (#15), where its parts come from,
	              how it is checked
	Version:      0.3.1
	Created:      28-11-2026
	Modified:     30-11-2026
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
path.

## What it sits on (#15)

The 2D layer (`liblayer2d`, #15) and libsgl both stand on Janus's raw VDP1 and VDP2; libsgl stands beside the
layer's setters, not on them:

- **The VDP2's registers.** SGL keeps its own copy of registers 0x000 to 0x11E and every scroll function
  changes that copy, never the VDP2 during the call; the V-blank-in after `slSynch` copies it whole over
  Janus's register shadow (`sgl_internal.h`, `system.c`, from `spec/sgl/system.md`). So libsgl's scroll
  module writes the copy, and a register the layer's `plane_layer_set`, `rotation_layer_set`, `window_*` or
  `fade_*` put in Janus's shadow is overwritten at the next hand-over: a program sets the VDP2's registers
  through one face or the other, not both.
- **What it takes from the layer** is what is the hardware's rule and keeps no state, called instead of
  written again: the pattern name words and their supplement (`pattern_name.h`), a sprite's colour word for
  its type and the normal shadow's dot colour (`sprite_format_colour`, `sprite_format_normal_shadow`), and
  `plane_banks_check` to judge a set of cycle patterns by Table 3.4 and Figure 3.5 of ST-058-R2. Where
  `spec/` gives SGL a value the hardware's rule doesn't, `spec/` wins: the face is judged against SGL. None
  of the 17 scroll functions so far needs any of them (each writes register bits `spec/`'s records give).
- **The VDP1's list.** SGL's sprite and polygon functions build a frame's command list; whether the layer's
  `draw_list` (its depth sort, its three opening tables and the end) can hold SGL's list, or libsgl needs its
  own, waits on `spec/`'s record of that list and its sort (#271).

## Checking it

```
py sdk/tests/sgl_interface.py --srl <SaturnRingLib checkout without modules/sgl>
```

checks that the headers are what `gen_interface.py` writes, the two checks above, every header alone from C
and from C++, and every SaturnRingLib sample compiled (not linked) against them. How to check SaturnRingLib
out without Sega's `modules/sgl` is in the script's header.

## Where it stands (29-11-2026)

- The interface: 197 functions, 97 types, 144 constants, 43 macros, 34 variables, as `interface.json` has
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
    system.md's. Of VDP1's four command tables it writes only the words slInitSystem writes (#319): tables 0 and
    1 whole, table 2's CMDCTRL, CMDLINK, CMDXA and CMDYA, table 3's CMDCTRL; the other 25 of the 60 words
    system.md gives keep what was in VDP1 VRAM (`gen_base_state.py`, `VDP1_WRITTEN`; which words SGL writes is
    not settled word by word in `spec/`, #350). `sgl_system.py`'s `fill` disc marks the tables before
    slInitSystem and finds the mark in every word left and system.md's value in every word written.
  - **the start** (`sgl-crt0.sx`, `preload.c`, `start.sx`, `workarea.c`, `sgl_layout.h`, `specs/sgl-main.specs`,
    #269): a program with `LIBRARIES sgl` starts as SGL's does, not through Janus's `__sys_init`, so what the BIOS
    left in VDP1 VRAM and color RAM is kept; `slInitSystem` starts Janus's chips (`__sys_init_kept`). m224's whole
    VDP1 VRAM has the reference's SHA-256 with the record's values put in the 25 table words libsgl leaves (#319:
    they hold the BIOS's bytes, which follow the IP, and the record's program's own). `sgl_system.py` checks the start too: its `bios` disc (no start
    file) and its `pre` disc (stopped at `main`) hold the same VDP1 VRAM, VDP2 VRAM, color RAM and sound RAM, and
    its `start` disc reads SR 000000F0 and GBR 060FFC00 at `main` and a thread-local variable's initializer where
    GBR points. SGL's own 19552 bytes of VDP2 VRAM data are still zero here, and color RAM follows the IP the disc
    boots with (docs/decisions.md).
    `slCheckIntBackSet`, `slIntFunction`, `slSlaveFunc`, `SYS_CheckTrack` and `SYS_Exit` are not there: system.md
    has no record of them.
  - **scroll** (`scroll.c`): 17 of its 62 functions so far, each checked against its records by `py
    sdk/tests/sgl_registers.py --cc gcc` (built and run on the PC, the copy of the registers in an array): every
    call of round 1 and round 2 replayed in order from the base state, all 144 registers compared after each,
    16 to 36 states per function. 15 more have records that replay only with the probe's buffers (#270); the
    other register functions are still drafts.
  - **event** (`event.c`, #16): all nine of event.md's functions (slInitEvent, slSetEvent, slSetEventNext,
    slCloseEvent, slExecuteEvent, slGetEvent, slReturnEvent, slGetWork, slReturnWork) and the list's five
    variables (EventTop, EventLast, EventNow, EventCount, WorkCount), in libsgl's own memory, not at SGL's
    0x060FFC00, where the start puts the master's thread-local block. Nothing starts the lists but slInitEvent
    and nothing runs them but slExecuteEvent. `py sdk/tests/sgl_events.py <reference>` runs
    `sdk/tests/sgl_events`'s 19 discs (event.md's scenarios s0 to s17 and s0 without the fill) at frame 1500 and
    finds every printed line as the test expects it: the order, the returns and the counts event.md states, and
    the rest (several `next` and counts in the runs) worked out from its rules, not recorded. It is libsgl's own
    probe, not the spec side's: that probe built against libsgl and its verdict against Sega's SGL are still to
    be run, so #16 stays open. It also has a control (s2's disc with
    its switch off) whose chips' dumps equal s2's. What event.md leaves open stays open (`//?`, #331); s17's
    cycle counts are SGL's own code's and are not compared.
  - The other modules: sprite and polygon need the VDP1 list's records (#271).
