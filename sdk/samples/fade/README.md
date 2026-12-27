# Fading a sprite into the background

Eight sprites, each mixed with the picture behind it by its own amount: the VDP2's colour calculation, which is how a
game brings something in from far away without a cut. The amount goes in the sprite's colour word, so it costs no
drawing.

## On the screen

Eight tall bars in a row on blue. The first is almost the blue, each one is yellower than the one before, and the last
is all yellow. The magenta of the back screen must not be seen. Nothing moves.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/fade/fade.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target fade_disc
py sdk/tests/framecheck.py build/sdk/samples/fade/fade.cue sdk/samples/fade/expected.json
```

The same check on the target `fade_control_disc`, which leaves the mix off, must fail.

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `sprite_format_set()` | the kind of sprite dot that has bits to pick a ratio |
| `vdp2_sprite_cc_ratio_set()` | the amount of each of the eight ratio registers |
| `vdp2_sprite_cc_condition_set()` | which sprites are mixed, by their priority |
| `vdp2_scrn_cc_mode_set()` | the mix goes by the ratio of the picture on top |
| `vdp2_scrn_cc_set()` | turns the mix on for the sprites |
| `plane_layer_set()` | the blue plane behind |

Start at `fade.h`, which has every number, and then at `main()`.

## On the console

Seen on 27-11-2026, through a SAROO, in a photo of the screen: the eight steps in order, and the blue between them. A
photo doesn't tell the first ratios from each other, nor how the mix rounds
([#169](https://github.com/cheviman/saturn-fullset/issues/169)).
