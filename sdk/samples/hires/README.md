# 3D at 704 dots, with translucent boxes

A scene of textured polygons at 704 x 224 with see-through boxes over it. At that width the VDP1 can't blend, so the
boxes are a plane of the VDP2 that mixes with the sprites under it. The same scene at 352 dots, with the VDP1's own
half-transparency, is another disc of the folder, to compare. The 3D is libmic3d's.

## On the screen

A floor of tiles to the horizon, two walls, arches and small pyramids, and boxes through which they are seen. The top
line has the polygons of the last frame and how many frames were drawn in the fields since it was last written. The
camera doesn't move.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/hires/hires.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target hires_disc
py sdk/samples/hires/hires.py build/sdk/samples/hires
```

`hires.py` runs the folder's other discs too (`hires_opaque`, `hires_bare`, `hires_low`, `hires_low_bare`), so they have
to be built: `<name>_disc` is each one's target.

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `vdp1_env_set()` | the frame buffer of 8 bits a dot that 704 dots need |
| `sprite_format_set()` | the kind of sprite dot of that buffer |
| `render_mesh_xform()` | libmic3d's: transforms a mesh and lists its faces |
| `plane_layer_set()` | the boxes, as cells of NBG0 |
| `vdp2_scrn_cc_set()` | mixes that plane with the sprites |
| `render_cmdt_count_get()` | the number on the top line |

Start at `hires.h`, which has every number and why, and then at `main()`.

## On the console

Seen on 21-12-2026, on a US Model 2 with a SAROO, as it was then (today's `hires_auto` disc): 1,096 polygons and 30
frames in 60 fields, with the nearest polygons cut off, since the frame changed before the VDP1 had ended. Today's disc
waits for the VDP1, and draws 20 frames in 60 fields on the emulator. No console run of it is written down yet.
