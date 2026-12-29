# libmic3d

3D for the VDP1: a program gives meshes, a camera and lights, and libmic3d works out the frame's commands, on the
master alone or shared with the slave. Its header is `mic3d.h`, where each call says what it does and what it costs.
The guide to start from is [`sdk/docs/guides/mic3d.md`](../../docs/guides/mic3d.md), and the reasons behind it are in
[`docs/decisions.md`](../../../docs/decisions.md).

## How a face gets to the VDP1

1. The mesh's points go to the screen (`render.c`), each with what it is past: a side of the screen, the near or the
   far plane, or the coordinates a command holds.
2. A face that can't be seen is left out. One that crosses the near plane, or that has a corner a command can't hold,
   is cut in space, and what is left goes out as quads (#112).
3. A face with a corner past the program's limit, `render_guard_set`, is cut to it on the screen (#1124).
4. Its command goes to the list of its depth, and the frame's lists go out from the back to the front.

## Models of bones

`mic3d/bones.h` (#1162) is apart from the rest: it reads none of libmic3d's state, and writes commands in the program's
memory. `bones.c` turns the bones and the points and sorts one model's faces in a row, or links them; `bones_scene.c` has a
scene of many, whose items both SH-2s take one after another, the cut at the near side, and the links that put both CPUs'
commands in one order; `bones_faces.sx` is the scene's loop over the faces, whose C twin the PC runs
(`BONES_FACES_IN_C` builds it for the SH-2 too). A model alone gets to libmic3d's list by `render_cmdts_insert`. A quad
or a sprite of the program's own is placed by the same camera and projection, so it meets the models (#1190). Points
that many quads share are turned and projected once (`bones_points_project`) and added to a scene four at a time.

## The limit at the sides

The VDP1 goes over all of a command's lines, on the screen and off it. By default a face is cut only where a command
can't hold it, 1,022 dots from the middle of the screen, so a long face beside the camera can have most of its lines
where nobody sees them. `render_guard_set(dots)` brings that limit in, down to the screen's own sides on each axis
(`RENDER_GUARD_SCREEN`), where the VDP1 goes over nothing that isn't seen.

- It saves the VDP1's time and costs the CPU's: each face past the limit is cut, and is up to three commands. It pays
  in a scene with long faces beside the camera, and does nothing for faces that end inside the limit.
- A face past the limit is written as any other and noted, and a mesh's noted commands are cut one after another when
  its faces are done (`_inner_notes_cut`): the cut's code goes into the SH-2's 4 KB cache once for all of them, not
  once a face in turns with what works a face out.
- The faces drawn, their order and their depth cue don't change. The texture of a cut face slides, because the VDP1
  maps the whole character onto each quad: it shows on a pattern, and not on an even surface.
- It holds from the next mesh on, so only the road can have it.

`sdk/tests/mic3d_guard` measures both sides of it on a road of its own.
