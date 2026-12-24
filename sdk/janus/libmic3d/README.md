# libmic3d

Janus's 3D library. Its calls are documented in [`mic3d.h`](mic3d.h), and what the memory of its work area is sized for in
[`mic3d/config.h`](mic3d/config.h).

## The points on the SCU DSP

libmic3d can give a mesh's points to the SCU DSP, which multiplies them by the mesh's matrix while the SH-2 divides,
projects and clips the ones it has ready (`points_dsp.c`, `points_dsp.dsp`, #701). What it leaves is the SH-2's bit for
bit. It is off, and then nothing of it is in the library. To have it, configure the SDK with
`-DLIBJANUS_MIC3D_POINTS_DSP=ON`, and in the program:

```c
#include <mic3d/points_dsp.h>

render_points_dsp_set(true);
```

**When to turn it on.** For a scene that waits for the CPU, not for the VDP1, and draws large unlit meshes with one CPU:
a ground, a track or a room of 60 points or more. What the SH-2 itself does takes 46 cycles a point less, a third of the
points' time, and 320 more a mesh:

| points of the mesh | one CPU, SH-2 | one CPU, with the DSP | saved |
| ---: | ---: | ---: | ---: |
| 30 | 7,040 cycles | 5,908 | 1,132 |
| 60 | 10,996 | 8,452 | 2,544 |
| 120 | 18,992 | 13,548 | 5,444 |
| 480 | 66,960 | 44,520 | 22,440 |

Those are the native emulator's figures, which runs the DSP in no time: the most there is to gain, not what a console
gains. There the SH-2 also waits for the first 15 points, 1,100 cycles at the least, and then for any block the DSP hasn't
finished. The DSP's 401 commands a block are 53 cycles a point, and its DMA comes on top; the SH-2 takes 90 to use one.
`//?` What the console gives: `mic3d_dsp_points` of `sdk/tests/mic3d` shows it on one page.

**When not to.**

- Small meshes: under some 30 points nothing is left. `CONFIG_MIC3D_POINTS_DSP_MIN` (45) is the least the DSP is given,
  and `render_points_dsp_min_set` changes it. The benchmark's `cpu` scene, 62 meshes of 7 points, loses time.
- Meshes split between both CPUs (`RENDER_CPUS_SPLIT`): the DSP does the master's half, and the master then waits for the
  slave's, which takes what it took.
- A program that uses the DSP itself, or gives the job system jobs for it: while this is on, the DSP is libmic3d's.

**What stays on the SH-2** without being asked: a lit mesh, whose normals the DSP doesn't do; a mesh whose points, or a
work area whose matrices, are outside high work RAM, the only one its DMA reaches here; the slave's half of a split mesh;
and always the division, the clipping and the faces. It takes 9 KB of high work RAM for the results of
`CONFIG_MIC3D_POINTS_COUNT` points.
