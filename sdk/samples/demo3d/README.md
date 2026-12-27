# The 3D tech demo (#666)

A night valley drawn by libmic3d with our libraries alone (libmic3d, gamemath, libjanus; no libsgl): rolling hills,
obelisks, pyramids, rings standing across the path and crystals floating over the hills. Every face is lit flat by its
normal under a moon and a blue fill light, and fades with its depth toward the sky (#574's flat lighting and depth
cueing). The camera flies round the valley through the rings, one turn in 39 seconds. libmic3d leaves out
a model wholly outside the view before it transforms a point of it, by the sphere satasset writes with each
(`render_cull_set`, #870), and the big meshes are worked out by both SH-2s, half their points and half their faces each (`render_cpus_set(RENDER_CPUS_SPLIT)`,
mesh by mesh, #871).

| File | What it is |
|---|---|
| `main.c` | the demo: the scene, the camera, the readout, the record `demo3d.py` reads |
| `demo3d.h` | every value it uses, with where it comes from |
| `make_models.py` | writes `models/`: the ground's sixteen tiles, the obelisk, the pyramid, the ring and the crystal, as OBJ and MTL (CC0, `sdk/ASSETS.md`) |
| `models/` | the models; satasset's mesh format converts them at build time |
| `demo3d.py` | runs the disc on an emulator and prints the frame rate and the polygons a frame; `--cull` runs the cull's control, `--lists` the split's command lists check, `--ab` the split's A/B, `--layouts` the time over placements of the functions |
| `check/` | its `janus check`: the frame and how many frames in |

## On the screen

- The first 8 seconds (480 fields) the camera holds still under the title; Start flies at once.
- `FPS` is the frames drawn a second over the last second, `POLYS` the polygons the last frame gave the VDP1
  (`render_cmdt_count_get`: the faces drawn, each cut face's pieces, not the culled ones). In the hold they read
  `--.-`, as the frame rate doesn't belong in the checked frame.
- `SPLIT` or `MASTER` says which CPUs work the meshes out: split, the meshes of 36 points or more (the ground's tiles
  and the rings) give the slave half their points and half their faces, the rest stay on the master.
- `LOOP  1 US  M 15446  S  1855  FR 1190`, under it from the hold's end (#871): the render's mean time a frame in
  microseconds, on the master (`M`, from the first mesh to `render_end`, so its wait for the slave's share too) and on
  the slave (`S`, a dash with the master alone), over the camera's last whole turn of the path (`LOOP`, from 1), from
  the path's start, and the frames (`FR`) it took. A turn is 2341 fields, 39 s at 60 Hz: the row shows dashes until
  the first one is whole. One frame's time swings 15-20 ms on the console and one second's mean up to 14 % along the
  path, so neither can tell the two ways apart; the same whole path can, one photo of each. A drops the turn under
  way (dashes) and starts at the next path's start, so a mean after A takes up to two turns. `demo3d.py` checks the
  row against the record.
- **A** turns the slave's share off and on, to see what the second SH-2 gives.
- **Y** shows and hides libmeter's rows (`perf_meter.h`): where each frame's time goes on both SH-2s and the VDP1,
  and the memory.

## Building and running

```
cmake --build build/sdk --target demo3d_disc
py sdk/samples/demo3d/demo3d.py build/sdk/samples/demo3d
```

The second line runs it and prints the frames a second and the polygons. The build makes more discs, all described below: `demo3d_frames` and `demo3d_frames_nocull` (the cull's control);
in the SDK's tree only, since they need libmic3d's sources, `demo3d_lists`, `demo3d_lists_master`,
`demo3d_lists_control` and `demo3d_lists_stale` (the split's lists check) and `demo3d_pad1` to `demo3d_pad5` (the
A/B's placements).

In the SDK's tree it is one of the samples: `cmake --build build/sdk --target demo3d_disc`, and the
disc is `build/sdk/samples/demo3d/demo3d.cue`. On its own, against an installed Janus: copy this folder, give it the
template's `CMakePresets.json` and a `CMakeUserPresets.json` naming your Janus (`janus new` writes both), then
`cmake --preset saturn` and `cmake --build --preset saturn`.

`make_models.py` writes `models/` again (`py make_models.py models`); the files it writes are byte for byte the ones
in the repository.

## What to read

| call | what it does here |
|---|---|
| `render_cpus_set()` | whether the slave takes half of a mesh, mesh by mesh |
| `render_mesh_xform()` | transforms a model and lists its faces |
| `render_end()` | sorts them and gives the list to the VDP1 |
| `render_cull_set()` | what leaves out a model outside the view |
| `vdp1_sync_interval_set()` | one drawing for each list |
| `light_dir_set()` | the moon and the blue fill light |

Start at `demo3d.h`, which has every value and where it comes from, and then at `main()`.

## On the console

Seen on a US Model 2 with a SAROO, several times: the last rates read there are 30.0 frames a second both split and on the
master alone (#891; 20.0 on the disc before it). The sections below say what each run changed. Not run there yet:
`demo3d_area`, and the sort and the rings' height of #893.

## Its check

`janus check` runs the disc 1200 frames, in the hold, and compares the frame with `check/expected.png`: the title,
the readout (`FPS --.-  POLYS 114  SPLIT`) and the valley under it. On the native (`chevoz_headless`, US BIOS 1.01a,
the console's drive) frame 1200's FNV-1a hash (`--frame-hashes`) is `96f9a825`. The control: the same check on
`demo3d_frames.cue`, whose hold prints no readout, fails (7104 pixels differ). The frame was judged off our own emulator
only, not beside the console or Mednafen. It was taken again for #893 (the frame before, `89e2b51d`, #666): #889's back
face test fills the faces the old one dropped at the right of the valley (1994 pixels, and `POLYS 118`), and the rings
at `DEMO_RING_HEIGHT` put the near ring 20 units higher, its top past the top of the screen, and 4 faces fewer drawn
(`POLYS 114`; whether off the screen or turned away at the new angle wasn't told apart); the disc of #889's back face test alone fails the new frame (8514 pixels differ).

## What it does on the native

`py sdk/samples/demo3d/demo3d.py build/sdk/samples/demo3d [--alone] [--config sdk/tests/emulator.ini]` runs the disc
4800 frames on the emulator and reads the record `main.c` keeps in VDP2 VRAM from the dump: every frame of the flight
from the hold's end (about 1755 frames, a turn and a half of the path).

libmic3d's split gives the slave a mesh's last faces as well as half its points (#871): the slave runs each face's
tests, light, shade and command table and keeps a record, and the master joins the records after its own faces, in
face order (the sort, the command table, the Gouraud table), so the VDP1's list is the master alone's. A face the slave
can't finish by itself (cut by the near or a guard plane, drawn as pieces, or an unlit Gouraud face the clip turns) is
worked out by the master in its place. On the native (17-12-2026), the mean of the six placements of `--ab` (below):

| CPUs | Frames a second | Polygons a frame (mean) | Master a frame | Slave a frame |
|---|---|---|---|---|
| split, the big meshes' points and faces | 33.79 (33.10 to 34.46) | 109.6 | 14.73 ms | 5.24 ms |
| master alone (`--alone`, A in the hold) | 30.55 (30.14 to 30.86) | 110.1 | 15.88 ms | - |
| split, the points only (before #871, round sdk01-r11's build, one placement) | 31.36 | 109.9 | 15.50 ms | 1.34 ms |
| master alone, that build | 32.25 | 109.8 | 15.18 ms | - |

Split is faster in 6 of 6 placements, by 9.8 to 12.2 % rep by rep. The two ways' polygons differ a little because a
different rate draws the flight at other camera positions; `--lists` draws the same frames. The master's time is
`render_mesh_xform` and `render_end` for every model, the cull's test included; the VDP1's drawing is not in it. The
demo starts split; A shows the master alone.

The master alone is slower than before #871 on the native: main's libmic3d gave 15.08 to 15.46 ms a frame on the same
six placements, this one 15.72 to 16.21. Where the code falls moves these times (a build that differed from main only
in comments gave 32.63 frames a second against 32.25), and the pads move the whole library together, so they
don't sample where its functions fall against each other. With the master's cache off, where code placement costs
nothing, the master alone does the same work as before: 71.27 ms a frame against main's 71.69 on the same 120
frames (`docs/decisions.md`, #871). The 4 % is where the code falls in the instruction cache; the console says what
it is there.

The A/B, `demo3d.py <build folder> --ab [--out <folder>]`: `demo3d` and `demo3d_pad1` to `demo3d_pad5` (the code after
`main.c`'s moved by 104 instructions a step), each split and alone, interleaved and counterbalanced (split first on
the even reps, alone first on the odd), and each rep's sign and the means. About 50 minutes on the native.

The pads move the whole library together. `demo3d.py <build folder> --layouts N [--split]` moves its functions against
each other (#880): `sdk/tests/placement.py` links `demo3d_lists_master` (`demo3d_lists` with `--split`) again N times,
its functions in N orders, 0 the linker's own, and each run draws the same 120 frames, whose lists must be the build's
own. On the native (24-12-2026) the master alone takes 9.225 ms a frame, the mean of 12 orders, 9.137 to 9.472, 3.7 %
from the best to the worst, and 9.257 as the linker leaves it: a change of the code that gives less than that in one
build of each side says nothing. So an A/B of the code goes on the same orders:
`--variant NAME=SOURCE:DEFINE[,...]` builds the demo with that source of libmic3d or of the demo compiled with those
defines, on every order, its turn first or last every other one, and prints the sign against the build's own code rep
by rep (`--base-variant` gives another side to compare with):

```
py sdk/samples/demo3d/demo3d.py build/sdk/samples/demo3d --layouts 12
py sdk/samples/demo3d/demo3d.py build/sdk/samples/demo3d --layouts 6 --split --variant few=render.c:CONFIG_MIC3D_SPLIT_FACES_COUNT=12
```

About a minute a run.

The slave's share of a split mesh (#883), of its points and of its faces, by that A/B on the native (24-12-2026), 4
placements, the same 120 lists in every run. Half of each is the best: every other share is slower in all its placements.

| The slave's share | Points, the faces at half | Faces, the points at half |
|---|---|---|
| 96 of 256 | 8.738 ms (+2.77 %) | 8.558 ms (+0.65 %) |
| 112 | 8.591 ms (+1.04 %) | 8.527 ms (+0.29 %) |
| **128** | **8.502 ms**, the slave 3.528 | the same |
| 136 | 8.541 ms (+0.45 %) | - |
| 144 | 8.601 ms (+1.16 %) | 8.607 ms (+1.23 %) |
| 160 | 8.792 ms (+3.41 %), 2 placements | 8.748 ms (+2.89 %) |

How much of the master's time at each share is its wait for the slave wasn't measured apart.

```
py sdk/samples/demo3d/demo3d.py build/sdk/samples/demo3d --layouts 4 --split --variant f144=render.c:CONFIG_MIC3D_SPLIT_FACES_SHARE=144 --variant p144=render.c:CONFIG_MIC3D_SPLIT_POINTS_SHARE=144
```

The meshes that split (`DEMO_SPLIT_POINTS`, #885), the same way, now that their faces split too: the tiles and the rings,
as before.

| Split from | Meshes that split | The master | The slave | On 36 |
|---|---|---|---|---|
| 50 points | none | 9.231 ms | 0 ms | +8.57 % |
| 49 | the tiles | 8.725 ms | 2.586 ms | +2.62 % |
| **36** | **and the rings (48)** | **8.502 ms** | 3.528 ms | |
| 9 | and the obelisks | 9.037 ms | 4.013 ms | +6.29 % |
| 6 | and the crystals | 9.038 ms | 4.013 ms | +6.30 % |
| 5 | and the pyramids | 9.168 ms | 4.120 ms | +7.82 % |

Each is slower than 36 in 4 of 4 placements. The crystals change nothing in these 120 frames. No mesh of the demo has
from 10 to 47 points, so where between them the split starts to pay isn't said here.

```
py sdk/samples/demo3d/demo3d.py build/sdk/samples/demo3d --layouts 4 --split --variant t9=main.c:DEMO_SPLIT_POINTS=9
```

The slave drops its whole cache before a mesh's faces. Purging by area what they read instead (#882: libmic3d's state,
the lights' matrices, the master's points and the mesh's faces, `demo3d_lists_area` and, for a console, `demo3d_area`)
keeps its code's lines, and doesn't pay: on the native (24-12-2026), 4 placements, the slave takes 3.622 ms a frame
against 3.518, slower in 4 of 4, and the master 7.617 against 7.676, faster in 2 of 4. On a console, read the `S` of the
`LOOP` row of `demo3d_area` beside `demo3d`'s.

```
py sdk/samples/demo3d/demo3d.py build/sdk/samples/demo3d --layouts 4 --split --against demo3d_lists_area
```

The lists check, `demo3d.py <build folder> --lists`: `demo3d_lists` (split) and `demo3d_lists_master` (the master
alone) draw the same 120 frames (their clock counts frames drawn, 4 fields each) and keep each frame's VDP1 list's
FNV-1a hash in the record (the four fixed tables and the commands, 32 bytes each). They must be the same frame by
frame, with VDP1 VRAM and the last pictures: 120 of 120 are, 13193 polygons, first hash 606C8B97 (4807DF3F before
the rings' height, FD8B2B57 before #893's sort, 12587 and C570A725 before #889's back face test). Its controls must differ: `demo3d_lists_control`, the
slave's faces joined last to first (a copy of `render.c` made at configure time), differs in 120 of 120 frames (first
hash A96947C3);
`demo3d_lists_stale`, the slave without its cache purge before its faces (a copy of `slave.c`), differs in 120 of 120
(first hash 4AA77111, 13228 polygons; what the stale cache reads depends on the timing). About 5 minutes.

The cull's control, `demo3d.py <build folder> --cull`: `demo3d_frames` and `demo3d_frames_nocull` draw the same 120
frames of flight (their clock counts frames drawn, 4 fields each), with libmic3d's cull (#870) and with
`render_cull_set(RENDER_CULL_NONE)`. Their polygons (13193 in all, 98 to 121 a frame) and their last pictures are the
same; on the native the master takes 7.57 ms a frame against 17.53 ms and the slave 3.47 against 8.33, and the frame
rate is 1.16 times the other's (37.89 against 32.58 frames a second: the VDP1's drawing holds it now). The demo's own
cull, which libmic3d's replaced, took no account of a matrix that stretches a model and took the master 7.32 ms;
libmic3d's cost 1.1 ms more until #698, 0.25 since. In #871's run, before the faces drew faster (#928, #931), a cull too narrow (the
sides at tan 24.6 degrees instead of 30) failed it, 12455 polygons against 12587; `sdk/tests/mic3d/cull.py` has the
library's controls.

The console's numbers are measured on the console: #871's disc.

## The VDP1's interval (#889)

The demo takes the variable interval (`vdp1_sync_interval_set(-1)`, `DEMO_VDP1_INTERVAL`): the VDP1 draws each list
once, the frame buffers change at the first V-blank after it ends, and the next list is sent after that change.
Janus's default, the 1-cycle mode, draws the list in VRAM again every field and fetches it as it draws, and
libmic3d's `render_end` sent the next list as soon as it was made: the console showed faces near the camera gone for
a field and back (#889, the phone videos of #871's discs). The native showed it too, the same disc, every field of
the flight from field 1340 to 2400 as a picture (save states every 25 fields): 41 fields had faces gone, doubled or
out of place, and 39 of them came from a drawing during which the list's DMA started (the native's `--events`:
V-blank out, the sprite end at 4DH, the SCU's level 0 started for VDP1 VRAM 80H), against 2 of the 792 drawings with
no DMA in them (the camera's motion, which the test reads as ghosts too). With the variable interval: 0 in 1061.

It cost the overlap the 1-cycle mode gave by accident, the CPUs working out a frame while the VDP1 drew the last one
again: on the native, split 34.46 frames a second before and 26.32 after, the master alone 30.71 and 23.76; the console
read 20.0 split on the disc of #889. #891 brings it back without the mix: the loop works out the meshes
(`render_mesh_xform`, which writes only work RAM) while the VDP1 draws the last list, then waits for that list's change
(`vdp1_sync_wait`), and only then calls `render_end`, which sends the list and writes VDP1 VRAM. The master's time is
the meshes and `render_end`, without the wait. On the native, fields 1340 to 2400 with `--events`, a list's DMA that
started with no sprite draw end since the last one (so into a drawing VDP1): 0 of 772 with #891's loop, 0 of 482
before it; its control, the same loop with `render_end` before the wait, 438 of 934, and the disc before #889 (the
1-cycle mode) 55 of 617.

| Disc (native, one run of 4800 frames, 3460 fields of flight) | Split | Master alone | Polygons a frame (split) |
|---|---|---|---|
| before #889 (the 1-cycle mode, lists mixed) | 34.46 | 30.71 | 109.5 |
| #889's interval (the console's T-889 disc) | 26.32 | 23.76 | 110.0 |
| #891's loop, the old back face test | 41.10 | 38.15 | 109.7 |
| #891's loop and the quad's back face test (below) | 37.98 | 35.85 | 112.5 |

The back face test's faces cost the VDP1 the 3 frames a second: they are big ground faces, and the faster the CPUs the
more the VDP1's drawing is the frame. The table at the top was measured before both; the console's rates are read on
the console.

## The back face test (#889)

Part of what the console still showed with the interval (the phone video of T-889), the dark holes in the ground and
faces that came and went, was libmic3d's back face test. It took the triangle of a quad's first three corners, and the ground's
quads have a height at each corner, so they are not flat: seen low, that triangle turned away while the quad the VDP1
draws from all four corners faced the camera, and the face was left out, the dark blue behind showing, or drawn for one
frame when the triangle turned back. libmic3d now takes the whole quad's signed area, the cross product of its
diagonals, the test it already took for a cut face (`render.c`'s `_face_backface_cull_test`, `projection.py`'s
`_back_facing`); a triangle gives the same as before.

Measured on the native. A face log (an experiment's `render.c`, each face's way through `_face_run` a frame, written to
the native's debug port), 617 frames of the flight: 83 faces drawn in the frames before and after and culled by the
back face test in between, 53 of them quads whose whole area faced the camera, and 12149 times, about 20 a frame, a quad
facing the camera was culled. `demo3d_frames` (the same 120 pictures whatever the speed), each frame against the ones
before and after (8x8 blocks that differ from both by over 40): before, 17 frames with 3 blocks or more, the worst 102
(a ground face gone for one frame); after, 12, the worst 13, each of them the same in both builds (the ring passing by
the camera, motion the test reads as ghosts too). Fields 1340 to 2400 of the flight: 34 frames before (the worst 101
and 59 blocks, ground faces gone for one frame), 22 after.

## The obelisks' and rings' sort (#893)

What the back face test left was the sort: libmic3d draws a frame's faces far to near by one depth each, and satasset
gives every face its centre's. An obelisk's side (220 units high) and the flat valley face in front of its foot (100
wide) cross in depth, and frame to frame either came first, so the ground covered the foot in one frame and not the
next: the console's T-889 and J-889 runs, the obelisk on the right as the flight reaches it. A ring dips 9 units into
the valley and its lowest segment swapped with it the same way. The obelisks and the rings are now sorted by their
nearest corner (`DEMO_STANDING_SORT` in `CMakeLists.txt`, given to satasset with their assets' `SORT`, #894), so the
ground they stand on never sorts in front of them; the pyramids, the crystals and the ground keep the centre.

Measured on the native, the same check as above (8x8 blocks that differ from the frames before and after by over 40),
against the disc before it:

| Sort | `demo3d_frames`, frames with 3 blocks or more | demo3d, fields 1340-2400, frames | field 2391 (the right obelisk) |
|---|---|---|---|
| every face by its centre (before) | 12 | 22 | 33 blocks |
| the ground by its farthest corner | 6 | 4 | gone |
| the obelisks and pyramids by their nearest corner | 11 | 20 | gone |
| the ground's flat faces alone by their farthest corner | 13 | 20 | 33 |
| the obelisks and rings by their nearest corner (taken) | 6 | 13 | gone |

The ground by its farthest corner flickers least, but it is wrong where the others are right: a hill's big face went
behind a far ring and the ring showed through the hill (`demo3d_frames`' first frame). The flat faces alone don't reach
the obelisks' feet (the valley is flat to 80 units from the path, the obelisks stand at 75, and the cells round them
rise at a corner). The pyramids stand on the hills, which must still cover what is behind them. With the obelisks and
rings by their nearest corner, besides the flicker, the ground no longer cuts their feet or the rings' lowest segments
in frames where it did every frame. Frames a second, one run of 4800 frames: 38.32 split and 36.18 master alone,
112.5 and 112.3 polygons a frame (37.98 and 35.85 before).

The rings went 9 units into the valley (their centres at the path's height, 70; a ring reaches 79 from its centre), and
a face that crosses another can't be sorted right by one depth: the ring's lowest segment and the valley face under it
took turns in front, whichever sort (the console's J-889, "one ring flickers"; on the native, fields 1652, 2141, 2181
and 2225 with the sort above). The rings now stand at `DEMO_RING_HEIGHT`, 90, their lowest point 11 over the ground:
those four are gone, fields 1340-2400 have 10 frames left against 13, and none at a ring's foot. The frames disc counts
13 against 6, all the near ring's edges moving across the screen, which the test reads as flicker too: with the rings
higher the camera sees their lowest segments pass (frames 20-24 and 90-93, looked at one by one). What is left: two
hill faces swapping (fields 2026-2030, the same with every sort tried), 9 and 6 blocks at an obelisk's foot (fields
1836-1838) and a hill face behind a passing ring (field 2042). Frames a second: 38.31 split and 35.94 alone, 111.8 and
111.6 polygons a frame. The console's run is read on the console.
