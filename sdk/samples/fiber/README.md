# Threads that take turns

The program and two fibers paint the screen by turns. A fiber is a function with its own stack that stops in the middle,
lets another go on, and later goes on from there: a cutscene's script or an enemy's routine written as one straight
function. It is libfiber alone.

## On the screen

Bands of 32 lines from the top: red, blue, green, red, blue, green, and the last one grey, which nobody painted. The
order of the bands is the order of the turns. Nothing moves.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/fiber/fiber.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target fiber_disc
py sdk/tests/framecheck.py build/sdk/samples/fiber/fiber.cue sdk/samples/fiber/expected.json
```

The same check on the target `fiber_control_disc`, where the program never gives the turn, must fail.

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `fiber_init()` | makes the program itself a fiber, before any other |
| `fiber_fiber_init()` | makes a fiber from a function and the size of its stack |
| `fiber_yield()` | gives the turn to the fiber named, or to the program with `NULL` |
| `vdp2_scrn_back_buffer_set()` | a colour for each line of the back screen, which is all this draws with |

Start at `_red_entry()` and follow the turns: red, blue, the program, and red again after its own `fiber_yield()`.

## On the console

No console run of it is written down yet: what this page says is the emulator's.
