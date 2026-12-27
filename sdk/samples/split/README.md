# A screen split at a line

Water that goes up and down over two planes, and a status bar that stays still under them. The water is nothing drawn:
from its line down the VDP2 takes other palettes, another scroll and another colour offset. The bar is the same, with one
plane alone. Each is a few calls between `vdp2_split_begin()` and `vdp2_split_end()`.

## On the screen

Orange blocks move to the left over a blue and grey back. From the water's line down both are dark blue and green, and the
back is a little to a side. Three parts follow one another, for ever:

1. The water goes from the first line to the last and back, a frame each field.
2. The same with frames of three fields: slower, and the line must not shake.
3. The water again, with a green bar from line 200 down that neither moves nor gets wet.

Between two parts there are eight fields with no water, which must have no trace of it.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/split/split.cue` and its control, and the second checks every picture of the three parts on the native
emulator:

```
cmake --build build/sdk --target split_disc split_whole_disc
py sdk/tests/split.py build/sdk/samples/split
```

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `vdp2_split_begin()` | the calls from here on are for this line and the ones under it |
| `vdp2_cram_offset_set()` | the plane's palettes are taken from another place of colour RAM |
| `vdp2_scrn_coff_set()` | the back takes colour offset B, which is the water's |
| `vdp2_scrn_scroll_x_set()` | the back moves to a side; the bar stays still |
| `vdp2_scrn_display_set()` | the bar has one plane |
| `vdp2_split_end()` | the registers are again the ones of over the line |

Start at `_water()` and `_bar()`, and then `_show()`, which makes a frame.

## On the console

Not run there yet. What to look at is the line itself: whether it is clean from the first dot to the last, in the water and
in the bar.
