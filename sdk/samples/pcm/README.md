# A sound on the SCSP, without a driver

Two tones, one of 16 bits and one of 8, played by writing the sound chip's registers from the SH-2. A game uses the
sound driver (the stream sample) or libgame2d's `playSound`; this shows what is under them.

## On the screen

A blue screen, and the two tones at once, one a slot, at the rates their WAVs have. No button does anything.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/pcm/pcm.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target pcm_disc
py sdk/tests/pcm_sample.py build/sdk/samples/pcm/pcm.cue
```

`pcm_sample.py` compares sound RAM with the WAVs, and each slot's address, rate and state.

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `smpc_smc_sndoff_call()` | stops the 68000, which has the BIOS's program |
| `SCSP()` | the address of a register of the chip |
| `vdp2_scrn_back_color_set()` | the blue |

Start at `slot_play()`: each register it writes has its page of the manual.

## On the console

No console run of it is written down yet: what this page says is the emulator's.
