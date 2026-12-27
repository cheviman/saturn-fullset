# A model that walks

A robot animated by its points: the modelling program saves a file a frame, the build makes one model of the eight, and
libmic3d draws it at any moment between two of them. It is written on libmic3d. For what a model may be and what it
costs see [models](../../template/.claude/skills/janus/reference/models.md).

## On the screen

The robot walking in its place, on a bluish grey.

- Left and Right take the camera round it, and Up and Down raise and lower it.
- B draws only the eight frames: the walk goes by steps.
- A draws it from the list satasset made for one side, while the camera is on that side.
- START stops the walk at its first frame, and starts it again.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/walker/walker.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target walker_disc
py sdk/samples/walker/walker.py build/sdk/samples/walker/walker.cue
```

`walker.py` checks each command of the list against the points `make_model.py` gives. Its control asks for another
file's:

```
py sdk/samples/walker/walker.py build/sdk/samples/walker/walker.cue --control
```

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `render_between_xform()` | draws the model part of the way from a frame to the next |
| `render_frame_fixed_xform()` | draws a frame from the list made for one side, with less work for the CPU |
| `mesh_fixed_camera_test()` | whether the camera is on that side |
| `light_dir_set()` | where the light comes from |
| `camera_lookat()` | the camera, which goes round the robot |

Start at the loop of `main()`, and at `CMakeLists.txt`, where `FRAMES` names the eight files and `VIEW` the side.

## On the console

No console run of it is written down yet: what this page says is the emulator's.
