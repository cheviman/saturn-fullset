# Pictures of 16 and of 256 colours

Two pictures with a palette each, one of 16 colours and one of 256, as cells of two planes. It is the shape most of a 2D
game's pictures have, as they take a quarter or a half of the memory of a 15-bit one. The build converts the PNGs
(`FORMAT pal4` and `pal8`).

## On the screen

The 16-colour picture at (128, 48) and the 256-colour one at (192, 48), on dark grey, which shows where they are
transparent. Nothing moves.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/palette/palette.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target palette_disc
py sdk/tests/framecheck.py build/sdk/samples/palette/palette.cue sdk/samples/palette/expected.json
```

`make_expected.py` writes `expected.json` from the PNGs.

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `vdp2_cram_mode_set()` | the shape of colour RAM: 2,048 colours of 15 bits |
| `plane_banks_set()` | which VRAM banks each plane reads, and when |
| `vdp2_scrn_cell_format_set()` | each plane's colours, where its cells are and where its palette is |
| `vdp2_scrn_display_set()` | turns the planes on, with colour 0 transparent |
| `vdp2_scrn_priority_set()` | which plane is over which |

Start at the program's comments on the names of the cells. [liblayer2d](../../docs/guides/layer2d.md) does all this in
one call.

## On the console

No console run of it is written down yet: what this page says is the emulator's.
