# A menu of three colours

The smallest menu libmenu makes: three entries, a cursor and an action. The menu draws itself as text, and the program
says what the pad does to it.

## On the screen

`Red`, `Green` and `Blue` on dark blue, with a cursor before one of them. Up and Down move it, and A paints the screen
with the colour chosen.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/menu/menu.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target menu_disc
py sdk/tests/framecheck.py build/sdk/samples/menu/menu.cue sdk/samples/menu/expected.json --input sdk/samples/menu/input.json
```

`input.json` presses Down and A. The same command without `--input` must fail: nobody chose a colour.

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `menu_init()` | a menu with nothing in it |
| `menu_entries_set()` | the entries: a label and a function each |
| `menu_input_set()` | the function that moves the cursor, which the program writes |
| `menu_update()` | once a frame: draws the menu and calls that function |
| `menu_cursor_down_move()` | what that function does with Down |
| `menu_action_call()` | and with A |

Start at `_entries`, and then at `_menu_input()`.

## The menu drawn by the program

`menu_rows` (`rows.c`) is a list of nine acts and Back in a view of five, in the program's own letters on NBG0, the
lit one in yellow and kept in the middle, around the ends, Up and Down repeating when held. A paints the screen with a
colour of the entry's place and B goes to Back. No dbgio is linked for it.

```
cmake --build build/sdk --target menu_rows_disc menu_rows_control_disc
py sdk/tests/framecheck.py build/sdk/samples/menu/menu_rows.cue sdk/samples/menu/expected-rows.json --input sdk/samples/menu/input-rows.json
py sdk/tests/framecheck.py build/sdk/samples/menu/menu_rows_control.cue sdk/samples/menu/expected-rows.json --input sdk/samples/menu/input-rows.json
```

`input-rows.json` presses Up twice and A: around the ends, that is Act 9. The second command must fail: its menu stops
at the ends, so A chooses Act 1.

## On the console

No console run of it is written down yet: what this page says is the emulator's.
