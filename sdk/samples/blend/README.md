# Blending by the CPU in the frame buffer

The VDP1 draws one flare, and the CPU adds a second one to the frame buffer by hand, dot by dot. It is the way to a
blend the VDP1 doesn't have (adding with a limit), and it shows when the CPU may touch the frame buffer. Ported from
libyaul-examples' vdp1-software-blending (Israel Jacquez).

## On the screen

- A green flare, whiter at its middle, in the centre of a black screen: the VDP1's.
- A grey box at the top left with another flare added to it: the CPU's. The D-pad moves that flare.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/blend/blend.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target blend_disc
py sdk/tests/blend_sample.py build/sdk
```

`blend_sample.py` builds the sample again in a folder of its own, works out every dot of the frame and compares.

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `vdp1_sync_render_set()` | gives Janus the function that blends, which it calls once the VDP1 has drawn |
| `vdp1_sync_interval_set()` | a frame every two fields |
| `vdp1_env_preamble_populate()` | the commands every list begins with: the clipping and the origin |
| `vdp1_cmdt_normal_sprite_set()` | the VDP1's own flare |
| `scu_dma_transfer()` | the flare's dots to VDP1 VRAM |

Start at `_flare_blend()`, which has the three channels' sum, and then see who calls it.

## On the console

No console run of it is written down yet: what this page says is the emulator's.
