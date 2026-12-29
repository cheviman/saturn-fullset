# Two programs on a disc

A menu and a level, each a program of its own with all of high work RAM, that start each other (#1138). The menu tells the
level which round it is, and the level tells the menu the score; the menu's "LOADING LEVEL" stays on screen while the level is
read and while it gets ready.

## On the screen

A blue screen with `MENU. SCORE 0`, a purple one with `LOADING LEVEL 1`, a green one with `THE LEVEL`, and the menu again with
the score it was left. It goes on by itself, with a note that sounds in each and stops at each change.

## Building and running

It needs the 68k toolchain, for Janus's sound driver. In a tree that is configured
([from nothing to a disc](../../README.md#from-nothing-to-a-disc)):

```
cmake --build build/sdk --target programs_disc programs_zeros_left_disc programs_refused_disc
py sdk/tests/programs.py build/sdk
```

The last two discs are the check's own (`sdk/tests/programs`). To look at it by hand, open
`build/sdk/samples/programs/programs.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `program_exec()` | reads `LEVEL.PRG`, or `MENU.PRG`, and starts it in the place of this program |
| `program_message_get()` | the round and the score the other program left; `NULL` when the console was turned on |
| `program_picture_kept()` | whether the other one's picture is still there |

Start at `programs_go()` in `programs.c`, and at `CMakeLists.txt`, whose `PROGRAMS` puts both in the disc's root.

## On the console

//? Not run there yet. The changes should show no flash on the way to the level, and the note should stop at each.
