<!--
	Name:         README.md
	Description:  libsgl, the SGL face (#18): what it is, where its parts come from, how it is checked
	Version:      0.1.0
	Created:      28-11-2026
	Modified:     28-11-2026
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

## Checking it

```
py sdk/tests/sgl_interface.py --srl <SaturnRingLib checkout without modules/sgl>
```

checks that the headers are what `gen_interface.py` writes, the two checks above, every header alone from C
and from C++, and every SaturnRingLib sample compiled (not linked) against them. How to check SaturnRingLib
out without Sega's `modules/sgl` is in the script's header.

## Where it stands (28-11-2026)

- The interface: 188 functions, 96 types, 144 constants, 43 macros, 24 variables, as `interface.json` has
  them. Every SaturnRingLib sample but one (which needs its own pre-build step) compiles against it except
  for `BupDate`, which `interface.json` gives without its members while SaturnRingLib's `srl_datetime.hpp`
  uses six of them (#254).
- The functions come module by module, from `spec/sgl/<module>.md`:
  - **math** (`math.c`, `math_internal.h`, `sine_table.inc`): 23 of its 25. `py sdk/tests/sgl_math.py
    <reference>` runs `sdk/tests/sgl_math` on the native and compares 30 cases with `math.md`'s records: 19
    give the record's words (the stack, get, load, unit, transpose, translate, scale, every rotation, the
    point). The 11 that differ are the two functions whose arithmetic math.md doesn't give (#256):
    `slInversMatrix` (its six cases, by the last bit and in the translation) and `slLookAt` (five of six by the
    last bits; how it combines with the current matrix is math.md's case 5, word for word from case 0's
    rotation). The sine is SGL's, `gen_sine.py` writing it from math.md's rule and checking its SHA-256.
    `slCheckOnScreen` and `slConvert3Dto2DFX` are not there: math.md gives one value each for arguments it
    doesn't state, and no rule.
  - The other modules: not yet. What they write is a difference against the state `slInitSystem` leaves,
    which `spec/sgl/system.md` gives since #255: `slInitSystem` and `slSynch` come next.
