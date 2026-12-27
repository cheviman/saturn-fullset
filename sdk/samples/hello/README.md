# Hello, world

The first program: text on a coloured screen. It uses dbgio, the text screen Janus has for a program's messages. Before
that it reads its saved game, as every game does, and tells the player if the backup memory isn't formatted or fails
(liblayer2d's `notice.h`). `janus new` starts a project from this same `main.c`.

## On the screen

`Hello, world!` and a line under it, in yellow on blue. Nothing moves.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/hello/hello.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target hello_disc
py sdk/tests/framecheck.py build/sdk/samples/hello/hello.cue sdk/samples/hello/expected.json
```

[Getting started](../../GETTING_STARTED.md) makes a project with a program like this one, step by step.

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `vdp2_tvmd_display_res_set()` | 320 x 224, not interlaced |
| `vdp2_scrn_back_color_set()` | the blue |
| `dbgio_dev_default_init()` | text on a VDP2 plane |
| `dbgio_puts()` | writes, with the escape codes that place the cursor |
| `dbgio_flush()` | sends what was written to the screen |
| `vdp2_sync()` | asks for the registers to go to the VDP2 in the blank, and `vdp2_sync_wait` waits for it |

Start at `user_init()`, which Janus calls before `main()`: the display is set there.

## On the console

This disc has no run written down. The template's program, which does the same, was seen on a Model 2: the photo is in
[getting started](../../GETTING_STARTED.md).
