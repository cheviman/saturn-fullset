# A wheel that pushes back

A spring, a push to one side and a shake on a wheel whose adapter can make them. The program asks for a force and
doesn't know which adapter is there; with one that can't, nothing happens.

## On the screen

What is on each port (`a wheel with force`, `a wheel with no force`, `not a wheel` or `nothing`), and the buttons:

- A turns the spring on and off.
- B pushes to the left while it is held, and C to the right.
- X is one shake.
- START takes all force away.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/wheel_force/wheel_force.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target wheel_force_disc
py sdk/tests/framecheck.py build/sdk/samples/wheel_force/wheel_force.cue sdk/samples/wheel_force/expected.json --input sdk/samples/wheel_force/input.json
```

The emulator has no adapter that makes force, so the check is a wheel without one and a pad. The same command without
`--input` must fail.

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `smpc_wheel_force_available()` | whether there is an adapter that makes force on that port |
| `smpc_wheel_force_spring()` | pulls to the centre, with a strength; 0 lets go |
| `smpc_wheel_force_constant()` | pushes to a side |
| `smpc_wheel_force_shake()` | a shake: strength, rate and length |
| `smpc_wheel_force_stop()` | no force |
| `input_find()` | the device on a port, to say what it is |

Start at the loop of `main()`; `smpc/wheel_force.h` says which adapters it knows.

## On the console

No console run of it is written down yet, and the forces themselves were not felt on any wheel: the emulator only shows
the text.
