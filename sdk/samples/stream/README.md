# A sound longer than a slot

A slot of the sound chip reaches 65,536 samples, and this WAV has 80,641. The sound driver plays it through a ring in
sound RAM that it fills as it goes, and the program does nothing for it but load and play. For music from the disc see
the music sample.

## On the screen

A blue screen and a sound that repeats without a gap. If it can't be loaded or played the screen turns red. No button
does anything.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/stream/stream.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target stream_disc
py sdk/tests/stream_sample.py build/sdk/samples/stream/stream.cue
```

`stream_sample.py` compares the sound that comes out with the WAV's samples, past the 65,536 a slot reaches.

It needs the 68000 toolchain, for the sound driver: without it the SDK's build leaves this sample out.

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `scsp_sound_init()` | loads the sound driver |
| `scsp_sound_sample_load()` | copies the sample to sound RAM; it is long, so it gets a ring |
| `scsp_sound_play()` | plays it on a slot, looped, at its own rate |

Start at `user_init()`.

## On the console

No console run of it is written down yet: what this page says is the emulator's.
