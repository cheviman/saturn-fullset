# Everything libgame2d draws, on one screen

Rectangles, lines, circles, text, sprites of three kinds, a camera, and a button with a sound. It is the page to look at
when a call's name isn't enough to know what it draws.

## On the screen

A dark blue screen with a group for each thing, some of them cut by the edges on purpose. What the camera doesn't reach,
a red square of 100 dots and `not seen`, must not be on the screen. While A is held the circle beside `A: SOUND` is
green, and the press plays a beep.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/primitives/primitives.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target primitives_disc
py sdk/tests/game2d/primitives.py build/sdk/samples/primitives/primitives.cue
```

`primitives.py` reads the calls of `drawScene()` and compares every dot of the frame with what they must draw, with A up
and held.

It needs the 68000 toolchain, for the sound driver: without it the SDK's build leaves this sample out.

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `drawRectangle()` | filled rectangles, one of a single dot |
| `drawLine()` | lines of every slope |
| `drawCircle()` | circles, from a dot up |
| `drawText()` | the built-in font |
| `drawSprite()` | a sprite at its size; `drawSpriteScaled` and `drawSpriteFrame` are beside it |
| `beginCamera()` | from here to `endCamera`, places are the world's |

Start at `drawScene()`, which is the whole screen, a call a line.

## On the console

Seen on 08-12-2026, through a SAROO, in a photo: every shape, cut and flip in its place. A photo doesn't tell a colour
to its 5 bits, and the screen with A held wasn't photographed.
