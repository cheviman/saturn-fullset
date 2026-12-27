# Pong, for one or two

A whole small game in one file: a title, a match to five points and its end, a computer that plays, two sounds, and
nothing but libgame2d.

## On the screen

- The title: Start or A begins.
- The match: the D-pad moves the paddle on the left. The other is the computer's, or the second pad's as soon as there
  is one. A yellow bar shrinks before each serve.
- The end: who won, and `PRESS START`.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/pong/pong.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target pong_disc
py sdk/tests/game2d/pong.py build/sdk/samples/pong/pong.cue
```

`pong.py` plays a match with a script of buttons and compares every frame with the same match worked out from the rules.

It needs the 68000 toolchain, for the sound driver: without it the SDK's build leaves this sample out.

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `runScenes()` | runs the game, from the first scene |
| `setScene()` | goes to another at the end of the frame |
| `bindAction()` | gives a name to one or more buttons |
| `isActionDown()` | whether an action is held, by either pad |
| `drawRectangle()` | the paddles and the net |
| `playSound()` | the bounce and the point |

Start at `main()` and at the three scenes: each is an `enter` and an `update`.

## On the console

Seen on a US Model 2 through a SAROO. On 08-12-2026 it ran at 30 frames a second and blinked; since
[#604](https://github.com/cheviman/saturn-fullset/issues/604) it runs at 60 (video, 12-12-2026: the ball crosses in 58
to 59 steps).
