# Maps and sprites from their editors' files

A village drawn in Tiled, a cave drawn in LDtk and a hero drawn in Aseprite, converted from the files those programs
save: no PNG is exported by hand. The places of the things, the cells that are solid and the animations come from the
same files. It is written on libgame2d.

## On the screen

- The village: ground and houses, the hero, a guard who looks at who it watches, coins and zones drawn as lines. Left
  and Right move the camera.
- The cave: gems, the hero, who jumps twice and rests, and a walker by a gem.
- One takes the other's place every 360 frames, or with A.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/editors/editors.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target editors_disc
py sdk/samples/editors/editors.py build/sdk/samples/editors/editors.cue
```

`editors.py` checks that the hero's pictures change when the file's milliseconds say. The target `editors_png_disc`
makes the same program from PNGs, and every frame of the two discs must be the same:

```
cmake --build build/sdk --target editors_png_disc
py sdk/samples/editors/editors.py build/sdk/samples/editors/editors.cue --same build/sdk/samples/editors/editors_png.cue
```

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `loadTileMap()` | loads a map made from a layer of the village or a level of the cave |
| `loadSprite()` | loads the hero's frames, made from the Aseprite file |
| `drawTileMap()` | draws a map at the camera's place |
| `drawAnimation()` | draws the frame of an Aseprite tag that is due |
| `updateAnimation()` | advances it by the durations the file has |
| `isAnimationOver()` | tells when the two jumps end |

Start at `CMakeLists.txt`, whose `saturn_add_asset` lines name the layer, the level and the table wanted, and then at
`_village_draw()`, which goes through the table of things.

## On the console

No console run of it is written down yet: what this page says is the emulator's.
