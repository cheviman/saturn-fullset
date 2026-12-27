# EMBER TIDE

The SDK 0.1's 2D game (#664): a small horizontal shooter written with libgame2d alone, as a programmer outside the
project would write it from `game2d.h`. A mechanical moth with a glowing lantern body flies at night over a stormy sea
towards a lighthouse-machine. Its pictures, sounds and songs are drawn and written by its own scripts, CC0 like the
rest of the SDK's assets (`sdk/ASSETS.md`).

## On the screen

| Button | |
|---|---|
| D-pad | fly |
| A or C (held) | ember bolts |
| B (held, then let go) | the charged shot: a full gauge throws an orb that burns through what it meets |
| START | start; pause and go on |
| START with Z held, on the title | practice: the lighthouse-machine at once |

The stage is a minute of gulls, mines (they burst into bullets) and rays (they aim), then the lighthouse-machine: fans
of bullets, its arm, and its beam, which lights the fog. Embers raise the bolts to two and three. Three lives; the
stage loops, faster, after the machine falls.

## What to read

| | libgame2d |
|---|---|
| title | the emblem on the rotation screen, turned and breathing (`loadRotationMap()`, `drawRotationMap()`), the logo sprite, the built-in font |
| stage | four tile maps on NBG0-NBG3 at their own pace; the sea's lines each at its depth's (`setTileMapLineScroll()`); the fog over the sprites, blended (`setTileMapFront()`, `setTileMapBlend()`); the sky's gradient on the back screen (`clearBackgroundGradient()`); the mosaic when the moth is hit (`setTileMapMosaic()`) |
| sprites | sheets of 16 colours and one of 256, animations, turned mines and arm (`drawSpriteRotated()`), the charge growing (`drawSpriteScaled()`), smoke blended with what is under it (`drawSpriteBlend()`) |
| the beam | a window of one span a line (`setWindowLines()`), the fog shown only inside it (`setTileMapWindow()`) |
| the end | the water as a floor in perspective (`drawRotationFloor()`) |
| sound | five effects (`playSound()`, `playSoundEx()`) and three songs from MIDI files and one SoundFont (`loadMusic()`, `playMusic()`) |
| pad | `bindAction()`, `isActionDown()`, `isActionPressed()` |

Start at `main.c`, which loads the pictures, binds the pad and has the title and the end; `play.c` is the stage.

## Building and running

```
cmake --build build/sdk --target ember_tide_disc
py sdk/tests/game2d/ember_tide.py build/sdk/samples/ember_tide/ember_tide.cue
```

It is one of the SDK's samples: the SDK's build makes `ember_tide.cue` in `<build>/samples/ember_tide/`, when the 68000
toolchain is there (the sound driver). On its own, against an installed Janus (the package ships the 68000 toolchain):
copy this folder, give it the template's `CMakePresets.json` and a `CMakeUserPresets.json` naming your Janus (`janus
new` writes both), then `cmake --preset saturn` and `cmake --build --preset saturn`; the disc is
`build/saturn/ember_tide.cue`. The package's check builds it that way and its A.BIN must be the tree's
(`tools/package/clean_check.py`). `make_art.py` and `make_audio.py` write the pictures, sounds and songs again;
their output is committed, and each run writes the same bytes.

    py -3.14t sdk/samples/ember_tide/make_art.py
    py sdk/samples/ember_tide/make_audio.py

## On the console

Seen on 23-12-2026, on a US Model 2 with a SAROO: from the title to the game there is one dark stretch of some 0.35 s, with no flash
(#920). A whole game there isn't written down, nor how it goes from a CD-R in the console's own drive.

## Its checks

- `janus check sdk/samples/ember_tide --disc <build>/samples/ember_tide/ember_tide.cue`: its title after 1380 frames
  against `check/expected.png` (#658). The native's hash of that frame (`--frame-hashes`, its line 1380, BIOS
  1.01a (U)): `1e2e9245`.
- `py sdk/tests/game2d/ember_tide.py <build>/samples/ember_tide/ember_tide.cue`: plays it with two scripts and
  measures its pace: every field the native shows during play is a new frame, 60 frames a second; the sounds key
  on, and the stage ends on the game over. `ember_tide_control.cue` waits a field more each frame, and must fail with `pace`.
