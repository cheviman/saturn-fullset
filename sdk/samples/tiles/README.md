# Tile maps and a sheet of sprites

Two pictures cut into tiles by the build, each on a plane of its own, and three frames of a sheet as sprites. A tile
that repeats, or repeats flipped, is kept once. It sets the VDP2's registers by itself, to show them.

## On the screen

One picture at (16, 16), of 8x8 tiles and 16 colours, and another at (16, 80), of 16x16 tiles and 256. Three sprites in
a row from (160, 40). Behind them, dark grey. Nothing moves.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/tiles/tiles.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target tiles_disc
py sdk/tests/framecheck.py build/sdk/samples/tiles/tiles.cue sdk/samples/tiles/expected.json
```

`make_expected.py` writes `expected.json` from the three PNGs.

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `plane_banks_set()` | which VRAM banks each plane reads, and when |
| `vdp2_scrn_cell_format_set()` | each plane's tile size, colours and where they are |
| `vdp2_scrn_display_set()` | turns the planes on, with colour 0 transparent |
| `vdp1_cmdt_normal_sprite_set()` | the command of a sprite |
| `vdp1_cmdt_color_mode1_set()` | its 16 colours, from a table in VDP1 VRAM |
| `vdp1_sync_cmdt_put()` | the list of commands to the VDP1 |

Start at `_planes_set()`. In a game, libgame2d's `loadTileMap` or liblayer2d's `plane_layer_set` do what it does
([the 2D guide](../../docs/guides/game2d.md)).

## On the console

No console run of it is written down yet: what this page says is the emulator's.
