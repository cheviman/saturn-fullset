# Your 3D model on the Saturn

Shows an OBJ model with its colours and textures, and the pad turns it. Put your `model.obj`, `model.mtl` and
`model.png` in the place of these, build, and look at it. It is written on libmic3d.

## On the screen

The model, a crate until you put yours, on black.

- The D-pad turns it.
- B with the D-pad moves the camera.
- L and R move it away and closer.
- START goes back to the first view.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/viewer/viewer.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target viewer_disc
py sdk/samples/viewer/viewer.py build/sdk/samples/viewer/viewer.cue
```

`viewer.py` presses the pad to five views and compares each one's commands with its own projection of the OBJ. The other
one changes the model in a copy, builds, and checks that the frame follows:

```
py sdk/samples/viewer/rebuild.py build/sdk --frame
```

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `mic3d_init()` | libmic3d, with the memory the program gives it |
| `render_perspective_set()` | the field of view |
| `camera_lookat()` | where the camera looks; `camera_moveto` puts it in its place |
| `render_mesh_xform()` | transforms the model and lists its faces |
| `render_end()` | sorts them and gives the list to the VDP1 |
| `vdp1_sync_interval_set()` | one drawing for each list |

Start at the loop of `main()`. `view.h` has the camera, the steps and their limits.

## On the console

No console run of it is written down yet: what this page says is the emulator's.
