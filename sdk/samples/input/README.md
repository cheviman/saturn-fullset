# Every pad, mouse, gun and keyboard

What each device on the two ports is and says: pads, the 3D pad, the wheel, the Mission Stick, the mouse, the keyboard,
Mega Drive pads, the Stunner, and whatever is behind a 6P multitap. One call reads them all, and the program doesn't
talk to the SMPC. The panels are drawn with liblayer2d's bitmap.

## On the screen

Seven panels, one for each device in the order they are found: rows of small squares, white for a bit that is 1 and dark
blue for a 0, so a panel with no device is all dark blue. They are the port, the kind, the ID, the buttons, the axes and
the rest of what the device sent, for a program to check rather than for a person to read. The panel of a keyboard on
port 1 also has the last character it typed, its eight squares on the fourth row. While the Stunner's trigger
is held the back screen turns white, as the gun needs light to see where it points.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/input/input.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target input_disc
py sdk/tests/framecheck.py build/sdk/samples/input/input.cue sdk/samples/input/expected-pad.json --input sdk/samples/input/input-pad.json
```

Each case has its `input-<case>.json`, what the emulator plugs in and presses, and its `expected-<case>.json`. Without
`--input` there is a pad on port 1 with nothing pressed, which is the case `none`:

```
py sdk/tests/framecheck.py build/sdk/samples/input/input.cue sdk/samples/input/expected-none.json
```

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `input_init()` | once, at the start |
| `input_update()` | once a frame, before reading any device |
| `input_count()` | how many devices there are now |
| `input_get()` | one of them: its kind, `held`, `pressed` and its axes |
| `input_text_update()` | the character a keyboard typed, after an `input_update()` that returned true |
| `plane_vram_get()` | where the bitmap is, to draw the squares in it |

Start at `main()`: the loop over `input_count()` is what a game does. `draw_panel()` has each field of a device.

## On the console

No console run of it is written down yet: what this page says is the emulator's.
