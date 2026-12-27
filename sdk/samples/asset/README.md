# A picture from a PNG

The smallest program with a picture of its own: `saturn_add_asset` in `CMakeLists.txt` turns `picture.png` into an array
at every build, and the program shows it as a VDP2 bitmap through liblayer2d.

## On the screen

The picture's corner is at (128, 64), on dark grey. Where the PNG is transparent the grey shows. Nothing moves and no
button does anything.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/asset/asset.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target asset_disc
py sdk/tests/framecheck.py build/sdk/samples/asset/asset.cue sdk/samples/asset/expected.json
```

`framecheck.py` compares the frame with colours `make_expected.py` read from the PNG. Change `picture.png`, build again
and the program has the new one.

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `plane_layer_set()` | puts the picture in VRAM as a bitmap on NBG0, with its registers |
| `plane_scroll_set()` | moves the bitmap so that the picture's corner is where the program wants it |
| `vdp2_tvmd_display_res_set()` | 320 x 224, set before the display goes on |
| `vdp2_scrn_back_color_set()` | the grey behind everything |

Start at the `planes` array in `main()`: it is the whole description of the screen.

## On the console

No console run of it is written down yet: what this page says is the emulator's.
