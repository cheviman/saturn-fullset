# satmodel, the model editor

A model as its file has it beside what the Saturn draws of it: the conversion is `satasset mesh`'s own code, and the
picture is the VDP1's, chevoz's, in the order of libmic3d's list. `sdk/tests/model_editor/model_editor.py` holds that
picture against the emulator's dot by dot.

```
satmodel [options] <model.obj|model.gltf|model.glb|model.dae> [satasset mesh's options]
satmodel sdk/samples/viewer/model.obj
satmodel sdk/samples/walker/walk_0.dae --frame sdk/samples/walker/walk_1.dae --frame sdk/samples/walker/walk_2.dae
```

## Building

It is off by default: SDL 3 takes longer to build than all the other tools, and on Linux needs a desktop's headers.
SDL, Dear ImGui and the VDP1 are the ones in the `emu` submodule; nothing is downloaded by the build.

```
git submodule update --init emu
git -C emu submodule update --init third_party/SDL third_party/imgui
cmake -S tools -B build/editor -DSATURN_MODEL_EDITOR=ON
cmake --build build/editor --config Release --target satmodel
```

- **Windows**: Visual Studio's compiler, from its developer prompt or with CMake's default generator.
- **Linux**: a C++17 compiler and the headers SDL builds its windows with; on Debian and Ubuntu, `sudo apt install
  build-essential cmake libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev
  libxkbcommon-dev libwayland-dev libegl-dev libgles-dev`. With `-DSDL_UNIX_CONSOLE_BUILD=ON` it builds without them, for
  a machine with no desktop, where the command line and `--shot` work.
- **macOS**: Xcode's command line tools.

The program with its parts is under the GPL v2 or later, chevoz's licence, since the VDP1 is linked into it; the files in
this folder are MIT, as the rest of `tools/`. SDL is zlib, Dear ImGui MIT, and the fonts OFL (`emu/third_party`).

## The window

- **The two pictures.** The file's, with a depth buffer and its pictures in all their colours, and the Saturn's, enlarged.
  The panel on the right has the Saturn's a dot a pixel. Dragging turns the model, dragging with the right button moves it,
  the wheel brings it nearer, and Home shows it whole.
- **Marks** over them: the faces' sides (W), triangles left alone (T), quads that are concave or twisted (Q), and faces
  with no dot in this frame's picture (U). The list of faces shows the ones no frame shows from any side: every frame is
  drawn from 112 directions. That is a sample, and from inside or up close the model may still show one.
- **A click** selects a face, with Ctrl or Shift one more; Escape none.
- **Picture**, in the Edit tab with one quad selected, puts a material's picture in the left view, where a drag gives the face
  its rectangle and the Saturn's picture beside it shows it. The width the drag gives is rounded to the nearest multiple of 8
  and held to what the VDP1 takes; *Turn picture* turns it on the face and *Mirrored* mirrors it. Each change is a step of
  Undo.
- **The Edit tab** (E) changes the model. The picture on the left is then of the model with its decisions, whose faces and
  points the tools take: what each does is in its tooltip, and in the table of the decisions below, which each action
  adds lines to. With points selected, dragging one moves them on the picture's plane, and typing a coordinate moves
  them all by as much. Undo and Redo go a step at a time, and Save writes the file; closing with changes asks. A
  decision's right button forgets it, and those the model has no place for any more are in red with why.
- **What it takes** is the panel's first table. The lines that say *Estimated* are `satasset mesh`'s (`asset/mesh_cost.c`),
  worked out again at each change, saved or not. The times are from where a `--view` file in the options puts the camera, not
  from where the window's is; without one, and wherever nobody has measured, they are *not known*.
- **satasset's options** are a line of the panel, as on its command line; Enter converts the model again.
- **Export** writes the C file and the header `satasset mesh` writes with the same model and options.

A face that crosses the near plane is cut in the console by libmic3d. The editor says how many there are and leaves them
out of the picture.

## The decisions file

What is changed in the editor isn't written into the model, which its modelling tool would write over: it goes into a
text file beside it, `<model file>.decisions` (`model.obj.decisions`), that can also be written by hand. `satasset mesh`
reads it by itself and applies it once it has read the model, before it works out the light, pairs the triangles and
orders the faces, so the build needs nothing else. `--decisions <file>` names another file and `--no-decisions` leaves it
out. With no file, or one that decides nothing, the conversion's bytes are the same as before.

```
janus-model-decisions 1
# The floor in one quad, and the lid gone.
point 1 -8 0 -8
point 2 8 0 -8
point 3 8 0 8
point 4 -8 0 8
join 1 2 3 4
```

The first line is always that one. Then a decision a line, applied in their order, each over what the ones before left;
`#` starts a comment. Numbers are decimal, a colour's 0 to 255, and names go in double quotes, with `\"` and `\\` for those
two characters.

A point is a place, named by a number of the file's own, 1 to 1000000: every vertex the model has there. The model's
own numbers aren't used, since they change each time it is exported. A face is its three or four points, in the order the
file has them, from any of them.

| Decision | What it does |
| --- | --- |
| `point <n> <x> <y> <z> [<which>]` | Names a point by where it is once the lines before are applied, in the first frame, to a hundred-thousandth of the model's size. Where several points are together in that frame and part in another, `<which>` says which of them, from 1. |
| `add <n> <x> <y> <z>` | A new point, in the same place in every frame. |
| `move <n> to <x> <y> <z>` | Moves a point. In an animated model the place is the first frame's, and it moves as much in the others. |
| `weld <n> <m>...` | The points after the first go to where it is, and are one with it. Faces left with no area go. |
| `weld-near <distance>` | Welds all the points that are within that distance in every frame. |
| `join <a> <b> <c> <d>` | The two triangles between the four points in one quad, whichever diagonal they are cut by. It is kept as it is: not merged with others. |
| `flip <a> <b> <c> <d>` | The two triangles cut by the other diagonal. |
| `split <a> <b> <c> <d>` | A quad in two triangles, `a b c` and `a c d`, that stay apart. Not one with a picture, which the VDP1 would squash onto each. |
| `keep <a> <b> <c> [<d>]` | The face stays as it is: a triangle that isn't paired, a quad that isn't merged. |
| `turn <a> <b> <c> <d>` | The quad is drawn from the corner `a`: the VDP1 fills a quad line by line between its sides A-D and B-C, so the corner changes the dots of one that isn't flat or square. Not one with a picture. |
| `delete <a> <b> <c> [<d>]` | Takes a face out. |
| `face <a> <b> <c> [<d>] [material "<name>" \| color <r> <g> <b>]` | A new face, that stays as it is. With a material that has a picture it takes only its colour. |
| `color <a> <b> <c> [<d>] to <r> <g> <b>` | A face in one colour, its picture left out. |
| `material "<name>" to <r> <g> <b>` | The colour of a material with no picture. |
| `material "<name>" as "<other>"` | The faces of a material get another's. |
| `picture <a> <b> <c> <d> [material "<name>"] at <x> <y> <w> <h> [mirrored]` | The quad is drawn with the rectangle of the material's picture whose upper left dot is `x y`, `w` by `h`, `a` at its upper left and the others round it as the face goes: `b` lower left, `c` lower right, `d` upper right. Another point first turns it; `mirrored` puts `a` at the upper right and `b` at the lower right. Without `material` it is the face's picture, or that of the material it has the name of, for a face made with `face` or coloured. Below. |
| `extrude <a> <b> <c> [<d>] by <x> <y> <z> as <n>...` | Moves a face by that much and joins each of its edges to where it was with a quad. The new points take the numbers after `as`, one for each corner. |
| `mirror x\|y\|z at <v>` | Adds the model's other half, across the plane where that coordinate is `<v>`. The points on the plane are shared. |
| `warp <dots> [for <a> <b> <c>]` | `--warp`, for the whole model or for one triangle's pair. The command line's goes over the model's. |

A character, which is what the VDP1 draws on a face, is a rectangle of whole dots whose width is a multiple of 8 up to 504
and whose height is 1 to 255 (CMDSIZE, VDP1 User's Manual ST-013-R3 6.6, p. 104, and p. 124), and it is drawn whole on a
quad. So `picture` rounds nothing: a width that isn't such a multiple, a size past those, half a dot, a rectangle that
leaves the picture, a face of three points or a face with no picture to cut from doesn't fit, and `satasset` says which.
`x` and `y` can be any dot, since the rectangle is copied into a character of its own. A picture that two triangles should
share is given to their quad: `join` them first.

When the model is exported again and a decision has no place in it any more, `satasset` names it with its line and why, and
applies the rest; the conversion goes on. A line that isn't written as above is an error, and nothing is written.

## Without a window

`satmodel --draw`, `--original`, `--list`, `--export` and `--costs` need no display, and `--shot` draws the window itself to a file.
`satmodel` with a wrong option prints them all. `--camera`, `--scale`, `--fov`, `--near`, `--far` and `--lists` are the
numbers a program gives libmic3d, so a scene of a game gives here the picture it gives there.

```
satmodel --draw saturn.png --enlarge 3 --original file.png model.obj
satmodel --list model.obj --colors 16
satmodel --shot window.png --frames 0,3 --show triangles,quads model.glb
```

`--do` changes the model with the same actions the window has, in words. Faces and points go by the numbers `--parts`
lists, which are of the model after the actions before; `save` writes the decisions.

```
satmodel --parts model.obj
satmodel --do "join 3 4" --do "extrude 0 out 2.5" --do "move 7 8 by 0 1 0" --do save model.obj
satmodel --do "delete 5" --export model.c model.h model model.obj
```

A new model is made over the smallest one: a file with one face, and `add`, `face`, `extrude` and `mirror` for the rest.

## How it is made

`satmodel_core` is a library with no SDL and no window: `document` converts (`model_run`, the function behind `satasset
mesh`), `view` gives libmic3d's command list, in its integers, `draw` gives that list to chevoz's VDP1 and draws the
file's model, `edit` has the actions, each a function that writes lines of the decisions, and `commands` is the command
line. The decisions are read and applied by satasset (`asset/mesh_decide.c`), so what the editor shows is what the build
makes. `window` is the only file that knows of a window; `--input` gives `--shot` a mouse and keys, for its test.

```
python3 tools/tests/mesh_decisions_test.py <satasset>
python3 tools/tests/satmodel_test.py <satmodel> <satasset>
python3 sdk/tests/model_editor/model_editor.py --build build/sdk --satmodel <satmodel> [--control]
```

`-DSATURN_MODEL_EDITOR_ASAN=ON`, in a build folder of its own, checks every read and write of the memory: that is the
`satmodel` to give `satmodel_test.py` after a change to the window, whose state has to follow the model through each edit
and each file. On Windows it needs the compiler's folder in `PATH`, where the sanitizer's DLL is.
