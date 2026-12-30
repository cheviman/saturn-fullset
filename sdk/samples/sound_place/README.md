# Sounds with a place

Three sounds move round you in 3D: each is heard from its side, quieter with distance, and higher while it comes closer.
You are the white block, and the posts show you turning and walking. It is written on `scsp/place.h` and libmic3d.

## On the screen

- The red block circles you: a buzz.
- The green one passes by along a line: a whistle that drops as it goes past.
- The blue one stands far off and beats.
- On port 1's pad, Left and Right turn you, Up and Down walk, and B turns Doppler off and on.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)):

```
cmake --build build/sdk --target sound_place_sample_disc
```

It makes `build/sdk/samples/sound_place/sound_place_sample.cue`. To look at it and hear it, open the `.cue` in the emulator
(`janus run --disc <cue> --window`). It needs the 68000 toolchain, for the sound driver.

The numbers are checked by a test of their own, not by this sample: `py sdk/tests/sound_place.py build/sdk` reads the
levels of both sides and the pitch in what the emulator records.

## What to read

| call | what it does here |
| --- | --- |
| `scsp_place_source_play()` | plays a source's sound on its slot, from where it is |
| `scsp_place_sources_update()` | once a frame: every slot's level, pan and pitch, in one command to the sound driver |

Start at `main()`. The program only gives each source its place and velocity. The waves are made by the program, so there
are no sound assets.

## On the console

Not run on a console yet.
