# Music from the disc while the game runs

A song plays from the disc, with an introduction and a loop, while the program goes on. The file is QOA, which the CPU
decodes a little each frame, so the drive is free for the game's own files between reads. The build encodes `music.wav`
(`saturn_qoa_file`). It is written on libcodec.

## On the screen

- The back screen's blue goes up and down, a step a frame: a stop in it is a frame that was late.
- The figures of the stream, every 30 frames: what is read ahead, `underruns` (0 if the music never ran dry) and the
  time of the update.
- A stops the music, or starts it again. B reads another file of the disc while the music goes on.
- If the file can't be played the screen turns red.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/music/music.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target music_disc
py sdk/tests/music_sample.py build/sdk/samples/music/music.cue
```

`music_sample.py` compares the sound that comes out with the file, past the point where it loops. The target
`music_control_disc` loops to a wrong place, and its own check must find where:

```
cmake --build build/sdk --target music_control_disc
py sdk/tests/music_sample.py build/sdk/samples/music/music_control.cue --control
```

It needs the 68000 toolchain, for the sound driver: without it the SDK's build leaves this sample out.

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `scsp_sound_init()` | loads the sound driver |
| `codec_stream_init()` | the stream's slot and its buffers |
| `codec_stream_file_open()` | finds the file and reads what it is |
| `codec_stream_play()` | starts it, with the sample it loops to |
| `codec_stream_update()` | once a frame: decodes a piece and asks the drive for more |
| `codec_stream_stats_get()` | the figures of the screen |

Start at `main()`. The target `music_voice_disc` is the same program with a voice over the music, on C.

## On the console

Seen on a US Model 2. Through a SAROO on 23-12-2026, with the voice: 14 loops, 0 underruns, and 32 plays of the voice.
From a CD-R in the console's own drive an earlier version (16-12-2026) played on, with three frames read again; the one
of today was not measured there.
