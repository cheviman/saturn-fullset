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

## The rows the erase doesn't reach

The VDP1's erase in the V blank reaches the first rows of the screen only, and each list starts with a polygon over the
others. A program whose own faces cover the lower part of the screen says from which row with
`render_clear_end_set(row)`, and the polygon ends there (#1177): at 320x240 it is 320x135 dots that nobody sees. The V
blank's erase stays, which `RENDER_FLAGS_NO_CLEAR` takes out with the polygon.

## Sprites in the scene

`render_sprites_xform()` draws pictures that stand in the scene and face the camera (#1176): each is a point, its four sides
in the scene's units and a command with its picture, and it is a scaled sprite of its size there, sorted at its depth. One
point is worked out for each, not a mesh's four, and an instance of a list of meshes can be sprites, which the slave does in
a posted list. A program that makes its own commands has `render_points_xform()` for where they go and
`render_cmdts_depths_take()` for a table each at its depth.

`sdk/tests/mic3d_sprites` compares them with a mesh of faces as large, and times each way.
