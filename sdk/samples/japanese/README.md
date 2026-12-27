# Japanese text, from a cache of glyphs

Twelve pages of Japanese with 645 different characters, which don't fit in VDP1 VRAM as a font. `loadFontCache` keeps
there the glyphs a page needs and changes them when the page does; the lines are broken by the Japanese rules. The text
comes from `ja.po`. It is written on libgame2d; `plane.c` does the same on a VDP2 plane with liblayer2d.

## On the screen

A page of text a second. The font the repository has isn't a typeface: it draws each character as its code in
hexadecimal, because no Japanese font that is CC0 is at hand. `make_font.py` and the variable `JAPANESE_FONT` put a real
one in its place. No button does anything.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/japanese/japanese.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target japanese_disc
py sdk/samples/japanese/japanese.py build/sdk/samples/japanese/japanese.cue
```

`japanese.py` reads each page's characters back from the frame. The target `japanese_plane_disc` is the pages on a
plane:

```
cmake --build build/sdk --target japanese_plane_disc
py sdk/samples/japanese/japanese.py build/sdk/samples/japanese/japanese_plane.cue --plane 240
```

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `loadFontCache()` | a font that keeps so many glyphs in VRAM at once |
| `text_wrap()` | breaks a page into lines, by the Japanese rules |
| `drawTextFont()` | draws the page, and loads the glyphs that are missing |
| `clearBackground()` | starts the frame |
| `endFrame()` | shows it |

Start at `main()`, and then at `CMakeLists.txt`: `saturn_string_characters` is what gives the font only the characters
used.

## On the console

No console run of it is written down yet: what this page says is the emulator's.
