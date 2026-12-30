# satscsp: the SCSP DSP's assembler

A program of the SCSP's DSP is up to 128 steps of 64 bits (MPRO), 64 coefficients (COEF) and 32 addresses of sound RAM
(MADRS), run whole at every sample. `satscsp` turns its text into the parts of `scsp_dsp_program_t` (`scsp/dsp.h`) and
refuses, with its line, what the hardware would do otherwise than the source reads. The SCU's DSP is another chip, and
`satdsp`'s.

```
satscsp asm <input.scsp> <output.c> <output.h> <symbol>
satscsp list <input.scsp>
```

In a project, `saturn_add_scsp_program(<name> <source.scsp> [NAME <symbol>])` runs it, and the program says:

```c
#include <scsp.h>
#include <scsp/dsp.h>
#include "echo.h"

static const scsp_dsp_program_t echo = ECHO_PROGRAM;

/* ... scsp_dsp_program_load(&echo, ring); */
```

`asm` writes `<symbol>_coef`, `<symbol>_madrs` and `<symbol>_steps`, and in the header their counts, `<SYMBOL>_RBL`,
`<SYMBOL>_SOUND_RAM` (whether it writes it), `<SYMBOL>_RING_SILENCE` (6000H when a step reads the ring as a float), the
index of each named coefficient and address (`<SYMBOL>_COEF_<NAME>`, `<SYMBOL>_ADDRESS_<NAME>`), and `<SYMBOL>_PROGRAM`.
`list` writes each step's four words beside its line, COEF, MADRS, and how many of each there are and how long the ring
is.

`//?` The manual (SCSP User's Manual ST-077-R2) gives no table of a step's bits, nor when in a step things happen. Both
are the native emulator's (`ScspEngine::_decodeDsp` and `_executeDsp`, saturn-chevoz's `src/scsp/scsp.cpp`), which runs
the commercial games' DSP programs. `scsp_dsp_isa.h` has each field's place.

## What a step does

The step makes a product and a sum, `acc = X * Y + B`. Its writes (TEMP, EFREG, sound RAM, FRC, ADRS) take `out`: what
the step before made, through the shifter. So a value computed in one step is written in the next, beside that one's own
product.

## The language

One step a line, its operations apart by commas. A line that ends in a comma leaves the step open: the next one is more
of it. `;` starts a comment.

```
.coef gain = -1/8                  ; a coefficient of its own, -1 to 4095/4096: the header has its index
.address delay = 1000              ; an address of its own, in words from the ring's start
size = 1000 * 2                    ; a number
.keeps mems0, frc                  ; what is there from before: another program's, or the CPU's
.ring 16384                        ; a longer ring than the addresses ask for: 8192, 16384, 32768 or 65536

acc = mixs0 * gain                 ; X * Y, and B = 0
ring[delay] = out nofl, temp[3] = out, acc = temp[2] * gain + acc
nop
```

| Operation | What it is |
|---|---|
| `acc = X * Y`, `acc = X * Y + B`, `... - B` | X is `temp[n]` or an input; Y a coefficient, `frc`, `yreg_hi` or `yreg_lo`; B `acc` (the step before's) or `temp[n]` |
| `temp[n] = out` | TEMP, 0 to 127. TEMP moves a word a sample: what is written at `n` is at `n + 1` in the next one |
| `efregN = out` | an output, 0 to 15 |
| `read ring[A]`, `read table[A]` | a read of sound RAM, in the ring or at an address that doesn't move with it |
| `memsN = read` | what was read, into MEMS 0 to 31 |
| `ring[A] = out`, `table[A] = out` | a write of sound RAM |
| `nofl`, `next`, `adr` (after an access) | the word as it is and not a float; the address + 1; the address + ADRS |
| `frc = out`, `yreg = <input>` | FRC and Y_REG, for a product of a step after |
| `adrs = <input>`, `adrs = out wrap` | ADRS, for an address of a step after |
| `nop` | a step of zeros |

The inputs are `mems0` to `mems31`, `mixs0` to `mixs15` (what the slots send), `exts0` and `exts1` (the CD's sound, left
and right) and `held` (INPUTS as the step before left it). `out` alone is held to 24 bits; `out * 2` doubled and held;
`out * 2 wrap` doubled; `out wrap` as it is. One step has one shifter.

A Y that is a number is a coefficient: `acc = mixs0 * 0.25`, `* -1/8`, `* (1 - 4/4096)`. Numbers of one value share a word
of COEF; each `.coef` has its own, in the order declared, so that the program may change it. Addresses the same:
`ring[100]`, `ring[delay + 1]` share by value, `ring[delay]` is the named one.

A field may be named as it is instead: `xsel`, `ysel=n`, `ira=n` or `ira=mixs0`, `tra=n`, `twt`, `twa=n`, `zero`, `negb`,
`bsel`, `coef=<c>`, `address=<a>`, `cra=n`, `masa=n`, `mrt`, `mwt`, `table`, `ewt`, `ewa=n`, `iwt`, `iwa=n`, `frcl`,
`adrl`, `yrl`, `shift=n`, `nofl`, `nxadr`, `adreb`. The two ways go together in one step.

A block that repeats is a macro; `\name` in its lines is the argument:

```
.macro tap n, at
nop
read ring[\at] nofl
nop
mems[\n] = read
.endm
tap 0, 1000
```

## What it refuses

| Refused | From |
|---|---|
| two values of one field in a step: two inputs, two TEMP words read, two coefficients, two shifts, two outputs, two products | the fields, `_decodeDsp` |
| sound RAM at an even step; a read and a write in one step | the DSP has 64 accesses for its 128 steps (ST-077-R2 p. 21). `//?` Which of each two isn't said: the odd one, as in Janus's programs |
| `memsN = read` less than two steps after a read; a read that no step takes before the next one's word | `_executeDsp` |
| `out` or `+ acc` at step 0, or after a step with no product: its SFT is TEMP 0 × FRC + TEMP 0 | `_executeDsp` |
| INPUTS used by a step that names none (IRA 0 is MEMS 0); `held` after a step that names none | `_executeDsp` |
| a MEMS word read that no step writes; FRC, Y_REG or ADRS used that no step loads (`.keeps` says they are from before) | what the program itself loads |
| ADRS from INPUTS with the shifter `out wrap`, or from `out` without it | `_executeDsp` |
| more than 128 steps, 64 coefficients or 32 addresses; a coefficient of 1; an address past the longest ring | ST-077-R2 p. 28, 31 and 32 |

Not looked at: an access of a table that lands on something else's sound RAM, whether two tones overflow MIXS, and what
an address with ADRS added reaches (`.ring` says how long the ring is then).

## The programs in `examples/`

`echo.scsp` is `sdk/tests/dsp_effect/echo.h`'s echo, and `cd_level.scsp` and `cd_level_load.scsp` the two programs of the
CD's level meter (`scsp_cd_level.c`) for three bands. Their words are those of the C, byte for byte.

## Test

```
cmake -S tools/tests/satscsp -B build/satscsp
cmake --build build/satscsp --config Release
ctest --test-dir build/satscsp -C Release --output-on-failure
```

It compiles `echo.h` and `scsp_cd_level.c` as they are and compares what they write with the examples' words; then a
program that breaks each check, and the output. `tools/tests/satscsp_test.py <satscsp>` alone does the checks and the
output.
