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
- **satasset's options** are a line of the panel, as on its command line; Enter converts the model again.
- **Export** writes the C file and the header `satasset mesh` writes with the same model and options.

A face that crosses the near plane is cut in the console by libmic3d. The editor says how many there are and leaves them
out of the picture.

## Without a window

`satmodel --draw`, `--original`, `--list` and `--export` need no display, and `--shot` draws the window itself to a file.
`satmodel` with a wrong option prints them all. `--view`, `--scale`, `--fov`, `--near`, `--far` and `--lists` are the
numbers a program gives libmic3d, so a scene of a game gives here the picture it gives there.

```
satmodel --draw saturn.png --enlarge 3 --original file.png model.obj
satmodel --list model.obj --colors 16
satmodel --shot window.png --frames 0,3 --show triangles,quads model.glb
```

## How it is made

`satmodel_core` is a library with no SDL and no window: `document` converts (`model_run`, the function behind `satasset
mesh`), `view` gives libmic3d's command list, in its integers, `draw` gives that list to chevoz's VDP1 and draws the
file's model, and `commands` is the command line. `window` is the only file that knows of a window.

```
python3 tools/tests/satmodel_test.py <satmodel> <satasset>
python3 sdk/tests/model_editor/model_editor.py --build build/sdk --satmodel <satmodel> [--control]
```
