# A video from the disc

A cutscene: the program opens a file and calls one function a field, and the picture and its sound come from the disc.
The codec is Janus's, and the sound is the clock: a picture that comes late isn't shown, so the two don't drift apart.
The build makes the file from any video (`saturn_video_file`). It is written on libcodec.

## On the screen

- Eight seconds of a zoom into the Mandelbrot set, with the music sample's sound, and a line at the bottom with the
  frame.
- B or START stops it, and A plays it again.
- At its end the figures of the play: frames shown, late and not shown, underruns, and `complete!`. A play that went
  well has 0 late and 0 underruns.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/video/video.cue` and the second plays it in a window:

```
cmake --build build/sdk --target video_disc
build/tools/janus run --disc build/sdk/samples/video/video.cue --window
```

This sample has no check of its own: the player's is `sdk/tests/video_play.py`, with a video of its own.

It needs ffmpeg on `PATH` and the 68000 toolchain: without either the SDK's build leaves this sample out.

## What to read

| call | what it does here |
| --- | --- |
| `codec_video_play_init()` | the player and the plane it draws on |
| `codec_video_play_file_open()` | finds the file and reads its size and rate |
| `codec_video_play_memory_get()` | how much work RAM that video needs |
| `codec_video_play_start()` | starts it, with that memory |
| `codec_video_play_update()` | once a field |
| `codec_video_play_stats_get()` | the figures |

Start at `main()`, and at `CMakeLists.txt` to see where `INTRO.SVD` comes from.

## On the console

This disc has no run written down. The player was seen with the test's video, 20 seconds at 170 KB/s: on a console's own
drive no frame came late, and on 23-12-2026, on a US Model 2 with a SAROO, a phone's film has every picture in its
order.
