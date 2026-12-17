# The 3D tech demo (#666)

A night valley drawn by libmic3d with our libraries alone (libmic3d, gamemath, libjanus; no libsgl): rolling hills,
obelisks, pyramids, rings standing across the path and crystals floating over the hills. Every face is lit flat by its
normal under a moon and a blue fill light, and fades with its depth toward the sky (#574's flat lighting and depth
cueing). The camera flies round the valley through the rings, one turn in 39 seconds. A model wholly outside the
view is not given to libmic3d at all (`_model_seen`: its bounding sphere against the view's planes), and the big
meshes' points are transformed by both SH-2s (`render_cpus_set(RENDER_CPUS_SPLIT)`, mesh by mesh).

| File | What it is |
|---|---|
| `main.c` | the demo: the scene, the camera, the readout, the record `demo3d.py` reads |
| `demo3d.h` | every value it uses, with where it comes from |
| `make_models.py` | writes `models/`: the ground's sixteen tiles, the obelisk, the pyramid, the ring and the crystal, as OBJ and MTL (CC0, `sdk/ASSETS.md`) |
| `models/` | the models; satasset's mesh format converts them at build time |
| `demo3d.py` | runs the disc on an emulator and prints the frame rate and the polygons a frame; `--cull` runs the cull's control |
| `check/` | its `janus check`: the frame and how many frames in |

## On the screen

- The first 8 seconds (480 fields) the camera holds still under the title; Start flies at once.
- `FPS` is the frames drawn a second over the last second, `POLYS` the polygons the last frame gave the VDP1
  (`render_cmdt_count_get`: the faces drawn, each cut face's pieces, not the culled ones). In the hold they read
  `--.-`, as the frame rate doesn't belong in the checked frame.
- `SPLIT` or `MASTER` says which CPUs transform the points: split, the meshes of 36 points or more (the ground's tiles
  and the rings) are shared with the slave, the rest stay on the master.
- **A** turns the slave's share off and on, to see what the second SH-2 gives.
- **Y** shows and hides libmeter's rows (`perf_meter.h`): where each frame's time goes on both SH-2s and the VDP1,
  and the memory.

## Building it

The build makes two more discs, `demo3d_frames` and `demo3d_frames_nocull`: the cull's control (below).

In the SDK's tree it is one of the samples: `cmake --build build/sdk --target samples/demo3d/demo3d_disc`, and the
disc is `build/sdk/samples/demo3d/demo3d.cue`. On its own, against an installed Janus: copy this folder, give it the
template's `CMakePresets.json` and a `CMakeUserPresets.json` naming your Janus (`janus new` writes both), then
`cmake --preset saturn` and `cmake --build --preset saturn`.

`make_models.py` writes `models/` again (`py make_models.py models`); the files it writes are byte for byte the ones
in the repository.

## Its check

`janus check` runs the disc 1200 frames, in the hold, and compares the frame with `check/expected.png`: the title,
the readout (`FPS --.-  POLYS 117  SPLIT`) and the valley under it. On the native (`chevoz_headless`, US BIOS 1.01a)
frame 1200's FNV-1a hash (`--frame-hashes`) is `89e2b51d`. The control: the same check on `demo3d_frames.cue`, whose
hold prints no readout, fails (7104 pixels differ). The frame was judged off our own emulator only, not beside the
console or Mednafen.

## What it does on the native

`py sdk/samples/demo3d/demo3d.py build/sdk/samples/demo3d [--alone] [--config sdk/tests/emulator.ini]` runs the disc
4800 frames on the emulator and reads the record `main.c` keeps in VDP2 VRAM from the dump: every frame of the flight
from the hold's end (about 1755 frames, a turn and a half of the path). On the native (17-12-2026):

| CPUs | Frames a second | Polygons a frame (mean, least, most) | Master a frame | Slave a frame |
|---|---|---|---|---|
| split, the big meshes | 31.36 (1.91 fields a frame) | 109.9, 90, 130 | 15.50 ms | 1.34 ms |
| master alone (`--alone`, A in the hold) | 32.25 (1.86 fields a frame) | 109.8, 90, 130 | 15.18 ms | - |
| split, every mesh (an earlier build, before the big-mesh rule) | 30.42 | 110.1, 90, 129 | 15.90 ms | 1.57 ms |

The first two rows are this disc. The native moves these times with where the code falls: the master alone was
32.63 frames a second (14.99 ms) on a build that differed only in comments. The master's time is `render_mesh_xform` and `render_end` for every model, the cull's test included; the VDP1's
drawing is not in it. On the native the split is still slower than the master alone: with flat lighting a mesh's
points are a small part of its work, and libmic3d gives the slave only the points (the faces' tests, projection and
sorting stay on the master). The demo starts split because it shows both SH-2s; A shows the other way.

The cull's control, `demo3d.py <build folder> --cull`: `demo3d_frames` and `demo3d_frames_nocull` draw the same 120
frames of flight (their clock counts frames drawn, 4 fields each), with the cull and without. Their polygons (12587
in all, 90 to 119 a frame) and their last pictures are the same, and the cull's frame rate is 2.12 times the other's
(31.86 against 15.00 frames a second; master 15.25 ms against 49.31 ms). Its control: a cull too narrow (the sides
at tan 24.6 degrees instead of 30) fails it, 12455 polygons against 12587. That run's last pictures were the same,
so the polygons are what catch it.

The console's numbers are measured on the console.
