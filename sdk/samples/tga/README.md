# A TGA picture decoded by the program

Reads a TGA file that is in the program's memory, as it is, and shows it. A game converts its pictures at build time
(the asset sample); this is for a file that comes from somewhere else, as a player's disc. The reader is libtga.

## On the screen

A picture of 32 x 32 in the middle of a dark grey screen: red, green, blue and white squares. Nothing moves.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/tga/tga.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target tga_disc
py sdk/tests/framecheck.py build/sdk/samples/tga/tga.cue sdk/samples/tga/expected.json
```

The frame check knows the four colours from the array.

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `tga_read()` | checks the header and says what the picture is |
| `tga_image_decode()` | its dots as 15-bit colours, whatever the file had them in |
| `plane_layer_set()` | shows them as a bitmap |
| `plane_scroll_set()` | puts it in the middle |

Start at `main()`; the array above it is the file, byte for byte.

## On the console

No console run of it is written down yet: what this page says is the emulator's.
