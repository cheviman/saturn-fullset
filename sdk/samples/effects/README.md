# Sound effects kept as QOA

Four effects and an engine play over a song that comes from the disc. The effects are QOA files in memory, a fifth of
their samples: three and the engine in work RAM, and the largest in a RAM cartridge when there is one. The program
decodes each into sound RAM as it plays. It is written on libcodec.

## On the screen

- `played`: the effects played. `from the pool, whole` are those that were still in sound RAM, with nothing to decode.
- `refused`: plays that found no room, or no place in the driver's queue. It should stay at 0.
- `late`: frames in which a slot got past what was decoded, heard as a gap. It should stay at 0.
- `update`: the time of the pool's call each frame, and the longest.
- The effects play by themselves until a button is pressed. A is the shot, B the coin, C the blast, X four at once, and Y
  the engine, on or off. Up and down change the engine's pitch.
- If a file can't be read the screen turns red.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/effects/effects.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target effects_disc
py sdk/tests/effects_sample.py build/sdk/samples/effects/effects.cue
```

`effects_sample.py` takes the music out of the sound that comes out and compares what is left with the files, sample by
sample: one effect alone, four together, one again and the engine.

It needs the 68000 toolchain, for the sound driver: without it the SDK's build leaves this sample out.

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `CODEC_QOA_POOL_DEFINE()` | the pool: its sound RAM, how many sounds it holds, what it decodes a frame, and who decodes |
| `codec_qoa_pool_init()` | takes the sound RAM, after `scsp_sound_init()` |
| `codec_qoa_pool_pitch_get()` | the pitch of a file's rate |
| `codec_qoa_pool_play_together()` | plays one, or several at the same sample |
| `codec_qoa_pool_update()` | once a frame: decodes what comes next |
| `codec_qoa_pool_pitch_set()` | the engine's pitch while it plays |
| `codec_qoa_pool_stop()` | stops it |

Start at `main()`. `_file_load()` puts the blast in the cartridge. When to keep an effect like this and when as PCM is in
[the sound guide](../../docs/guides/sound.md#many-effects-kept-as-qoa).

## On the console

Not run on a console yet.
