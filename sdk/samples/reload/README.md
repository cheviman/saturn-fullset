# A picture that changes while the program runs

Save the PNG again and the running program shows the new one, with no build and no restart: `janus reload` on the PC
converts it and sends it by the serial line. It is the asset sample's picture. Any asset with `RELOAD` in its
`saturn_add_asset` line can do the same.

## On the screen

The asset sample's picture, with its corner at (128, 64), on dark grey, until a new one comes.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/reload/reload.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target reload_disc
py sdk/tests/framecheck.py build/sdk/samples/reload/reload.cue sdk/samples/asset/expected.json
```

The change itself is another check's, which plays the PC's side. It needs an emulator with its serial port on TCP
(saturn-chevoz#348), which the one in `emu/` is not yet: name it with `--emulator`.

```
py sdk/tests/reload_disc.py build/sdk --janus build/tools/janus
```

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `pc_link_assets_set()` | the assets that may change: `RELOAD` makes `picture_reload` |
| `pc_link_open()` | opens the serial port, with room for the new data until all of it is right |
| `pc_link_poll()` | once a frame: takes what the PC sent |
| `pc_link_asset_changed()` | whether that asset is another since the last time |
| `plane_vram_get()` | where the picture is, to put the new one there |

Start at the loop of `main()`: asking for what came, and whether the picture changed, is all a program adds.

## On the console

No run on a console yet: the cable is [#92](https://github.com/cheviman/saturn-fullset/issues/92)'s.
