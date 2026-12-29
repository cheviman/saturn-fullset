# The Saturn's buttons on a page of controls

The pad on the screen, with each button that is held lit on it, and under it every picture of
[the buttons that come with Janus](../../art/buttons/README.md). It is written on libgame2d.

## On the screen

- The pad. The cross, START, A, B, C, X, Y, Z, L and R light while they are held.
- Two rows of 17 pictures of 16x16: the buttons, the 3D Control Pad's triggers, the cross, the stick, the mouse and, the last
  two, the pad and the 3D Control Pad, in the outline style. The ones that show what is held are in white, and so is the one
  of each controller that is plugged in.

Any pad, wheel or mouse of the two ports does it.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/buttons/buttons.cue` and the others check it on the emulator, with nothing held, with A, X, START, up
and L held, and with a 3D Control Pad in the pad's place:

```
cmake --build build/sdk --target buttons_disc
py sdk/tests/framecheck.py build/sdk/samples/buttons/buttons.cue sdk/samples/buttons/check/none.json
py sdk/tests/framecheck.py build/sdk/samples/buttons/buttons.cue sdk/samples/buttons/check/held.json --input sdk/samples/buttons/input-held.json
py sdk/tests/framecheck.py build/sdk/samples/buttons/buttons.cue sdk/samples/buttons/check/pad3d.json --input sdk/samples/buttons/input-pad3d.json
```

The last two with no `--input` are the controls, which must fail: nothing is held in one, and in the other the pad is lit in
the 3D Control Pad's place. `make_expected.py` works out the three pictures from the sheets, and needs Pillow.

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `input_get()` | what is `held` on each device |
| `button_art_inputs[]` | the bits that each picture shows |
| `button_art_pieces[]` | each lit piece's sheet, frame and place on the pad |
| `button_art_device_get()` | the picture of a controller, by what is plugged in |
| `drawSpriteFrame()` | a picture, by its `BUTTON_ART_` number |

Start at `_pad_draw()`. The sheets and the pad come from one line of `CMakeLists.txt`,
`saturn_add_button_art(buttons STYLES fill outline SIZE 16 PAD)`. A game that shows one prompt needs only
`drawSpriteFrame(prompts, BUTTON_ART_A, x, y, FLIP_NONE)`.

## On the console

No console run of it is written down yet: what this page says is the emulator's.
