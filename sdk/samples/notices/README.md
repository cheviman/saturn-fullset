# The screens every game needs

A game looks at its cartridge, its disc, its data and its saved game as it starts, and tells the player what is wrong.
It is `notice.h`, of liblayer2d, in two discs: `notices` with the letters and the background Janus brings, and
`notices_styled` with a game's own, in Spanish.

## On the screen

With nothing wrong, only the game: slanted bands of colour, `LEVEL 1` and a line under it.

With something wrong, a text over a background that moves. The cartridge's, the disc's and the game's own error stay until
the console is reset or turned off. The backup memory's three, full, unformatted and failing, end with `Press A to
continue`, and the game's screen comes back as it was.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
the `.cue` files in `build/sdk/samples/notices` and the second makes each thing go wrong on the emulator and compares the
screens:

```
cmake --build build/sdk --target notices_disc notices_styled_disc
py sdk/tests/notices.py build/sdk
```

To look at one by hand, give the emulator what is wrong: `chevoz_headless --cart none` leaves the slot empty, and
`--unformatted` the backup memory with no format. On a console, take the cartridge out, or fill the memory.

## What to read

| call | what it does here |
| --- | --- |
| `notice_cartridge_need()` | goes on with a 4 MB cartridge; without it, says so and doesn't return |
| `notice_stop()` | shows a text and never returns: the disc that can't be read, the data that make no sense |
| `notice_save_ask()` | takes the status of `save_read()` or `save_write()`, and says which problem it is, if there is one |
| `notice_text_get()` | one of the texts Janus brings |
| `notice_style_set()` | the game's letters and background, in `notices_styled` |
| `notice_text_set()` | the game's words, or another language |

Start at `main()`, which is the order a game looks at things in. `make_art.py` writes the letters, the background and the
level.

## On the console

It hasn't run on a console yet.
