# 50 or 60 fields: what the console says and what the clock says

A game's speed depends on whether the console is an NTSC or a PAL one. This asks Janus for the rate and measures it too,
with the CPU's timer, counting the fields of a second.

## On the screen

The whole screen in one colour: blue if both say 60, green if both say 50, red if each says the other's, and white if
the measure is neither. The two numbers are at the top: `refresh 60 Hz, measured 60 fields/s`.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/timing/timing.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target timing_disc
py sdk/tests/framecheck.py build/sdk/samples/timing/timing.cue sdk/samples/timing/expected-ntsc.json --bios us
```

The same disc is checked as a PAL console with the European BIOS:

```
py sdk/tests/framecheck.py build/sdk/samples/timing/timing.cue sdk/samples/timing/expected-pal.json --bios eur
```

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `vdp2_tvmd_refresh_rate_get()` | 50 or 60, as the console is |
| `vdp2_tvmd_vblank_in_next_wait()` | waits for the next field |
| `cpu_frt_init()` | the timer, with a divisor that doesn't let it wrap within a field |
| `cpu_frt_count_get()` | its count |

Start at `fields_in_one_second()`.

## On the console

This disc has no run written down. The number it counts with, 449,204 cycles an NTSC field, was measured on a US Model 2
(26-11-2026). A PAL field was not measured on a console.
