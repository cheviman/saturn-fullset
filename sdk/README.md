# Janus

To make a game with the SDK, start at [getting started](GETTING_STARTED.md): the package installed, a project of
your own and its disc in the emulator and on a SAROO. This page builds the SDK itself from the repository, and holds
the guides and measurements the documentation site cuts per library ([`docs/`](docs/README.md)). [The manual](docs/MANUAL.md)
is the table of contents of all of it.

The SDK. Its codename is Janus; why, in [`../docs/decisions.md`](../docs/decisions.md). For now it
is the base everything else stands on: libjanus (libyaul renamed) built with CMake, the disc build,
and the first sample checked in an emulator. The middle layer, the SGL face and the high-level API
come on top of this (the SDK milestone's issues).

| folder | what |
|---|---|
| `janus/` | the library: libyaul renamed by `rebrand.py`, the base, not redone ([`janus/README.md`](janus/README.md)) |
| `libyaul/` | libyaul, a submodule pinned to one commit, kept for the IP.BIN's codes and as the tests' reference |
| `toolchain/` | how the sh2eb-elf GCC is built, with `janus-build-scripts` (libyaul-build-scripts renamed) |
| `cmake/` | the toolchain file, libjanus's build in CMake, and `saturn_add_disc` |
| `samples/` | the samples, each one with its page (its `README.md`; [the list](docs/MANUAL.md#the-samples)) and the `expected*.json` its frame is checked against |
| `template/` | what `janus new` copies into a new project (`.in` files get the project's name, title and Janus's folder) |
| `template-2d/` | what `janus new --2d` puts over it: a sprite moved with the pad (#20) |
| `tests/` | the checks: `framecheck.py` runs a disc on the native emulator (`chevoz_headless`) or on htmlsaturn's headless (`frame.mjs`), checks its frame against `expected.json` with `janus framecheck` (#658) and can dump the chips' memories, with the emulator and the BIOS from `emulator.ini`; `layer2d/` is the 2D layer's test disc and its script, `fx/`, `planes/`, `rotation/`, `sprite_types/` and `modes/` its fades and windows, its scroll planes, its rotation planes, its sprites over planes and its display modes; `cc_ratio/` a colour calculation ratio sweep for the console (#169), `pn_timing/` the VDP2's pattern name reads in both banks of a pair, for the console (#648); `mm/`, `smpc/`, `wheel_force/`, `pc_link/`, `vdp2/`, `sprite_vram/`, `texture_cache/`, `texture_set/` and `plane_banks/` build parts of Janus on the PC and check them |

## From nothing to a disc

1. The toolchain: [`toolchain/README.md`](toolchain/README.md).
2. The submodule with the IP.BIN's codes: `git submodule update --init sdk/libyaul`.
3. The host tools and the SDK, the same commands on every platform, no shell:

   ```
   cmake -S tools -B build/tools
   cmake --build build/tools --config Release
   cmake -S sdk -B build/sdk -G Ninja --toolchain cmake/sh2eb-elf.cmake -DSATURN_HOST_TOOLS=build/tools
   cmake --build build/sdk
   ```

   The disc is `build/sdk/samples/hello/hello.cue`. On Windows `cmake` is the native one: in Git Bash with devkitPro or
   MSYS2 installed, `which cmake` may give theirs, which the toolchain file refuses.

4. The check, on the native emulator (`emu/`, the submodule saturn-chevoz: `git submodule update --init --recursive emu`,
   then built as its README says) or on
   [htmlsaturn](https://github.com/cheviman/htmlsaturn), with a Saturn BIOS. Which one, where it is and where
   the BIOS files are go in `sdk/tests/emulator.ini`, once per machine: copy
   [`tests/emulator.example.ini`](tests/emulator.example.ini) beside it and set its paths. Every check
   takes `--emulator native|htmlsaturn|<path>`, `--bios us|eur|jp|<path>`, `--bios-dir` and `--config`, which
   override the file. Both emulators give the same lines for every check below (#154):

   ```
   py sdk/tests/framecheck.py build/sdk/samples/hello/hello.cue sdk/samples/hello/expected.json
   ```

   `--report DIR` leaves there, when the frame fails, what someone who didn't see the run needs (#690):
   `expected.png`, `obtained.png`, `diff.png` (the wrong pixels in magenta over the frame darkened), `report.json`, how
   many pixels differ and the box they are in, and `check.json`, the check's name and the file that holds what it
   expects. Where the check has regions and no reference picture, the expected one is the frame with each wrong pixel
   in the colour its region asks for (the first of them, where a region allows several). `tests/ci_checks.py` runs the
   samples' frames that way, into `build/frame-report`, and [`tests/frame_comment.py`](tests/frame_comment.py) makes of
   it the comment a pull request gets:

   ```
   py sdk/tests/ci_checks.py --only "^frame " --bios-dir <the BIOS files>
   py sdk/tests/frame_comment.py <folder with a frame-report for each platform> --out comment.md
   py sdk/tests/frame_comment_test.py build/tools/janus
   ```

   On GitHub that is [`frames.yml`](../.github/workflows/frames.yml): one comment on the pull request, kept up to date,
   with each check whose frame changed, the three pictures, the count and the place, and the file to change when the new
   frame is right; none when no frame changed. **The console's BIOS is never uploaded to GitHub**, so on GitHub's own
   runners (Linux and macOS) the discs boot on chevoz's boot ROM for the checks (cheviman/saturn-chevoz#335), which the
   emulator's build makes beside its headless (`chevoz-bootrom.bin`), pong's test from a recording among them:

   ```
   py sdk/tests/ci_checks.py --only "^frame |control moved" --boot-rom build/emu/chevoz-bootrom.bin
   ```

   It is for these checks alone: the console's BIOS stays the judge of the start. The same frames run on it too on
   self-hosted runners that have one, which the repository's variable `JANUS_FRAME_RUNNERS` lists: the workflow's header
   has its form and what a runner needs. A pull request from a fork is never run on those machines by itself: read it,
   then run its frames here with the commands above.

   The slow checks run their discs, scenarios and controls in threads (#612, [`tests/pieces.py`](tests/pieces.py)):
   `--jobs N`, half the logical cores by default and never more than 16, and `--jobs 1` runs them one after
   another. Each piece works in its own folder and what it prints comes out whole, in the pieces' order, so the
   output is the one-thread output but for the `time: ` lines each stage ends with. A check that builds in the
   tree it is given (`compress.py`, `fs_load.py` and `nosys.py` build hello in it) holds that tree's lock while it
   builds and copies out, the file `.tests-build.lock` in the tree ([`tests/buildtree.py`](tests/buildtree.py)), so
   two checks at once never build in one tree together. Its test makes two builds of one tree race, and its
   control turns the lock off, which must let the second build read the first one's wrong disc:

   ```
   py sdk/tests/build_lock.py build/sdk
   py sdk/tests/build_lock.py build/sdk --control
   ```

   The checks that build a program of their own link the Janus of the tree they are given (#622), as a project links
   an installed one: `-DSATURN_JANUS_TREE=<tree>` makes the sdk link `<tree>/janus` and build no Janus of its own.
   `buildtree.janus_args` gives it, after building the tree's `janus_stage` under the tree's lock, so a Janus
   source changed since is compiled again, or its build fails and the check with it. A check whose project gets a
   configuration, compiler flags or a `LIBJANUS_` option other than the tree's links a Janus the tree builds once for
   that set of options, in `<tree>/janus-sets` and under the same lock (#675): `log.py`'s, `crash.py`'s and
   `cart_intback.py`'s builds. One with another sdk or toolchain file builds its own, as do the
   checks whose subject is that build (`relink.py`, `reproducible.py`, `subdir_project.py` and the ones that build
   an installed Janus); so does every check with `SATURN_JANUS_TREE=off` in the environment. `shared_janus.py`
   builds the SCI project both ways and must find the same A.BIN, and times them; its control puts an `#error` in a
   Janus source after the tree's build, which the check must fail on (run it alone: it changes the tree's sources
   until it ends):

   ```
   py sdk/tests/shared_janus.py build/sdk
   py sdk/tests/shared_janus.py build/sdk --control
   py sdk/tests/shared_janus.py build/sdk --option CMAKE_BUILD_TYPE=Debug
   py sdk/tests/shared_janus.py build/sdk --option LIBJANUS_DEBUG_RELEASE=0 --option LIBJANUS_LOG_LEVEL=debug
   ```

   The native emulator also boots the disc folder the build writes before the image (`hello.cd`, which holds
   its IP.BIN), so the loop is change, build, run, with no image step (#70):

   ```
   py sdk/tests/framecheck.py build/sdk/samples/hello/hello.cd sdk/samples/hello/expected.json --emulator native
   ```

   The timing sample is one disc checked twice, as an NTSC and as a PAL console, by the BIOS it boots:

   ```
   py sdk/tests/framecheck.py build/sdk/samples/timing/timing.cue sdk/samples/timing/expected-ntsc.json --bios us
   py sdk/tests/framecheck.py build/sdk/samples/timing/timing.cue sdk/samples/timing/expected-pal.json --bios eur
   ```

   Both pass since #73: the SH-2's FRT counts the cycles each instruction takes, on both emulators.

   The input sample draws a panel for each device Janus's input layer reads, on both ports and through a
   6P multitap (#36). It is checked once per case, with the input `--input` injects (`none` takes no
   `--input`): `none`, `pad`, `pad3d`, `wheel`, `mouse`, `keyboard`, `mission`, `mission6`, `md3`, `md6`,
   `gun`, `gun2`, `tap1`, `tap2` and `typing`. Each device is on port 1 in its own case, on port 2 in another (`pad`
   has the 6-button Mega Drive pad there, `pad3d` the keyboard, `wheel` the Mission Stick, `mouse` the
   six-axis one, `keyboard` the 3-button pad, `mission` the pad, `mission6` the mouse, `md3` the wheel, `md6`
   the 3D pad, and `gun2` has the Stunner on port 2), and through a 6P multitap in `tap1` or `tap2`.
   `typing` holds Shift and sends A in later reports (#1260): the keyboard's panel must show `A`.
   `make_expected.py` writes each case's `input-<case>.json` and `expected-<case>.json` from the manual's
   formats. The cases run on the native emulator: htmlsaturn's bus has no port 2 or multitap (#74).

   ```
   py sdk/tests/framecheck.py build/sdk/samples/input/input.cue sdk/samples/input/expected-tap2.json --input sdk/samples/input/input-tap2.json
   ```

   The wheel force sample plays a spring, a constant force and a shake on a wheel whose adapter makes them (#1071). The
   emulator has no such adapter yet, so its check is a wheel that has none, on port 1, and a pad; the control is the
   same disc with no input:

   ```
   py sdk/tests/framecheck.py build/sdk/samples/wheel_force/wheel_force.cue sdk/samples/wheel_force/expected.json --input sdk/samples/wheel_force/input.json
   py sdk/tests/framecheck.py build/sdk/samples/wheel_force/wheel_force.cue sdk/samples/wheel_force/expected.json
   ```

   The asset sample shows `picture.png`, converted by the build. Its `expected.json` is written from the
   PNG itself by `make_expected.py`, with a PNG reader of its own; `asset_rebuild.py` checks that changing
   an asset and building converts it again:

   ```
   py sdk/tests/framecheck.py build/sdk/samples/asset/asset.cue sdk/samples/asset/expected.json
   py sdk/tests/asset_rebuild.py <installed Janus>
   ```

   The reload sample (#28) shows the same picture, which `janus reload` changes while it runs: its frame is the asset
   sample's.

   ```
   py sdk/tests/framecheck.py build/sdk/samples/reload/reload.cue sdk/samples/asset/expected.json
   ```

   The tiles sample (#129) shows two pictures cut into tile sets and their maps, one of 8x8 16-colour
   tiles and one of 16x16 256-colour tiles, both with repeated and flipped cells, and a sprite sheet cut
   into three VDP1 characters. Its `expected.json` is written from the three PNGs by `make_expected.py`:

   ```
   py sdk/tests/framecheck.py build/sdk/samples/tiles/tiles.cue sdk/samples/tiles/expected.json
   ```

   The split sample (#1097) moves a water line over two planes and holds a status bar under them. `split.py` works out the
   picture of every field, line by line, and compares each one the emulator shows; its control, whose water starts at line 0,
   must not pass. `vdp2_split.py` has the corners: several splits in a frame, up to 31 registers in one, interrupts held over
   the line, and libgame2d's two frame syncs. Both need an emulator with cheviman/saturn-chevoz#339:

   ```
   py sdk/tests/split.py build/sdk/samples/split
   py sdk/tests/vdp2_split.py build/sdk/tests/vdp2_split
   ```

   The examples of three of the optional libraries' guides (#738) are samples with a frame check each. tga decodes a
   TGA held in the program with libtga and shows it as a bitmap. fiber has the program and two fibers take turns
   painting the back screen's bands, and its control disc never yields to them. menu is a libmenu menu of three
   colours: the check presses Down and A, and its controls are the same disc with no input and the disc whose menu
   lacks `MENU_INPUT_ENABLED` (#768). Each control must fail:

   ```
   py sdk/tests/framecheck.py build/sdk/samples/tga/tga.cue sdk/samples/tga/expected.json
   py sdk/tests/framecheck.py build/sdk/samples/fiber/fiber.cue sdk/samples/fiber/expected.json
   py sdk/tests/framecheck.py build/sdk/samples/fiber/fiber_control.cue sdk/samples/fiber/expected.json
   py sdk/tests/framecheck.py build/sdk/samples/menu/menu.cue sdk/samples/menu/expected.json --input sdk/samples/menu/input.json
   py sdk/tests/framecheck.py build/sdk/samples/menu/menu.cue sdk/samples/menu/expected.json
   py sdk/tests/framecheck.py build/sdk/samples/menu/menu_control.cue sdk/samples/menu/expected.json --input sdk/samples/menu/input.json
   ```

   menu_rows is a menu the program draws itself (#1166), in its own letters on NBG0, a list of ten in a view of five:
   the check presses Up twice, around the ends, and A, and its control, whose menu stops at the ends, must fail:

   ```
   py sdk/tests/framecheck.py build/sdk/samples/menu/menu_rows.cue sdk/samples/menu/expected-rows.json --input sdk/samples/menu/input-rows.json
   py sdk/tests/framecheck.py build/sdk/samples/menu/menu_rows_control.cue sdk/samples/menu/expected-rows.json --input sdk/samples/menu/input-rows.json
   ```

   `tests/vdp1_srca` is a console probe, not a check (#352): the target `vdp1_srca_disc` builds a disc that draws
   one staircase character with CMDSRCA at its address / 8 plus 0, 1, 2, 3, 4 and 8. The top bar of each sprite has
   one dot more for each 8 bytes the VDP1 started further on: 1, 5 and 9 dots at +0, +4 and +8 are its controls,
   and +1 to +3 are the question (the manual fixes those two bits at 0, ST-013-R3 6.5, p. 103). A US Model 2 gave
   1, 2, 3, 4, 5 and 9 dots on 21-12-2026, as the native does: it reads from CMDSRCA * 8 whatever its low bits.

   `tests/vdp1_transp` is a console probe too (#282): the target `vdp1_transp_disc` builds a disc that fills
   every case's dots with 0123H, draws polygons in colour mode 000 with CMDCOLR 8000H, FC00H and 0000H, MSB-on
   polygons and an RGB sprite with words without the MSB, SPD 0 and 1, and prints the words read back from the
   frame buffer. A colour with its low bits set, MSB on over the fill, RGB 0000H and a case nothing draws are its
   controls on the same screen.

   The model viewer (#86) draws `samples/viewer/model.obj`, with its `model.mtl` and `model.png`, as the
   build converts them (`saturn_add_asset FORMAT mesh`), and the pad turns the model (the D-pad), moves the
   camera (B with the D-pad) and zooms (L and R); START goes back to the first view, where the front is
   drawn one texel a pixel. Replace the three files with your own model to view it; `view.h` holds the
   camera and the steps. `viewer.py` presses the pad on the emulator with `--input` to five known
   views and checks each against its own projection of the OBJ, as `model.py` does, and the front's
   pixels against the PNG; `--control` takes model.py's five, `press_dropped` (a press the program never
   gets) and `picture_shifted`. `rebuild.py` changes a vertex of the OBJ and a colour of the PNG in a copy,
   builds, and checks the disc and the frame follow them; its control skips the builds:

   ```
   py sdk/samples/viewer/viewer.py build/sdk/samples/viewer/viewer.cue
   py sdk/samples/viewer/viewer.py build/sdk/samples/viewer/viewer.cue --case turned --control texel_changed --out build/sdk/samples/viewer/texel_changed
   py sdk/samples/viewer/viewer.py build/sdk/samples/viewer/viewer.cue --control press_dropped --out build/sdk/samples/viewer/press_dropped
   py sdk/samples/viewer/viewer.py build/sdk/samples/viewer/viewer.cue --case start --control picture_shifted --out build/sdk/samples/viewer/picture_shifted
   py sdk/samples/viewer/rebuild.py build/sdk --frame
   py sdk/samples/viewer/rebuild.py build/sdk --control stale
   ```

   The walker (#1047) is a model animated by its points: a robot's walk that `make_model.py` writes as eight COLLADA files,
   a frame each, and `saturn_add_asset(... FORMAT mesh FRAMES ...)` makes one model of. The pad's Left and Right take the
   camera round it, Up and Down raise and lower it, B draws the eight frames alone, with none between them, A draws them from
   the lists satasset made for the side of `walk.view` (#1048) while the camera is there, and START stops
   and starts the walk. `walker.py` checks that the files are the script's and that each command of the list is a face of
   the robot, from the points the script gives, stopped at the first file and at a moment between two; that the robot from
   its list is the same picture but for a dot in 20, and with the camera out of that side the usual commands. Its control
   asks for another file's:

   ```
   py sdk/samples/walker/walker.py build/sdk/samples/walker/walker.cue
   py sdk/samples/walker/walker.py build/sdk/samples/walker/walker.cue --control
   ```

   The pcm sample (#84) converts two WAVs with satasset, 16 bits at 22050 Hz and 8 bits at 11025 Hz
   (`make_tones.py` writes them), copies them into sound RAM and plays them on SCSP slots 0 and 1, from
   the SH-2 alone. `pcm_sample.py` reads the WAVs with Python's `wave` module and checks that sound RAM
   holds them in the SCSP's format and that each slot, as htmlsaturn's engine decodes it, points at them,
   steps them at the WAV's rate and is sounding; the control disc touches nothing, and must fail:

   ```
   py sdk/tests/pcm_sample.py build/sdk/samples/pcm/pcm.cue
   py sdk/tests/pcm_sample.py build/sdk/samples/pcm/pcm_control.cue --expect-fail "slot 0" --expect-fail "slot 1"
   ```

   The fade sample (#69) blends eight VDP1 quads with an NBG by the VDP2's colour calculation, each at its
   own ratio, 28 down to 0, from mostly the NBG to the quad: the effect Sonic R fades its far track in with.
   A quad's colour word carries the colour calculation bits that pick one of the eight sprite ratio
   registers, and the program sets them, the condition and the mode with Janus's setters alone
   (`vdp2_sprite_cc_ratio_set`, `vdp2_sprite_cc_condition_set`, `vdp2_scrn_cc_mode_set`,
   `vdp2_scrn_cc_set`; `vdp2/scrn_funcs.h` and `vdp2/sprite.h`). `make_expected.py` writes `expected.json`
   from `fade.h` and the manual's rule; the manual doesn't say which end of the 32 steps a ratio of 0 is,
   nor how the blend rounds (#169), so a quad's colour may lie anywhere between those readings, a range
   narrower than a step. The control leaves the sprite's colour calculation off and must fail; the
   blend is NBG0 under a sprite only, as the VDP2 blends the top image with the second and nothing more:

   ```
   py sdk/tests/framecheck.py build/sdk/samples/fade/fade.cue sdk/samples/fade/expected.json
   py sdk/tests/framecheck.py build/sdk/samples/fade/fade_control.cue sdk/samples/fade/expected.json
   ```

   The high-resolution sample (#417) draws a scene of textured polygons in depth with libmic3d at 704 x 224
   (a floor of tiled quads to the horizon, two walls, arches overhead, small pyramids), with translucent
   boxes over it. At 704 dots the VDP1 draws into its 8-bit frame buffer, where it can only replace
   (ST-013-R3 p. 93), and the VDP2 blends a sprite dot only with the screen under the sprite, never with
   another VDP1 dot (ST-058-R2 p. 234), so the boxes are a cell plane, NBG0, over the sprite, blended half
   and half with the scene by its colour calculation (ratio 15, 16 : 16, p. 384). `hires.h` holds every
   number. `hires.py` runs five discs: `hires`; `hires_opaque`, the control, the plane's colour calculation
   off; `hires_bare`, the scene alone; and at 352 x 224 `hires_low`, the same boxes as VDP1 polygons with
   half-transparency (p. 94), and `hires_low_bare`. It checks, pixel by pixel, that nothing outside the
   boxes changes, that each box has the scene's edges and colours behind it, that `hires` and `hires_low`
   blend their boxes half and half with what `hires_bare` and `hires_low_bare` draw there, and that
   `hires_opaque` draws them opaque and fails the blend. `hires_auto` and `hires_low_auto` are the two
   scenes in Janus's automatic interval, whose frame buffers change before the VDP1 ends the list (28.1 ms at 704 dots
   and 21.6 at 352, on the native): the nearest polygons are missing there, and flickered on the console. At 352 the VDP1 replaces where no polygon is behind
   a box (the back screen shows there, p. 94), and the check expects that there. It also
   prints the load: the polygons in the VDP1's list and the frames a second the program holds on the
   emulator, counted over 1200 fields. For the console, where no dump is read, every disc shows its load on
   its top line, about once a second: the commands libmic3d gave the VDP1 in the last frame
   (`render_cmdt_count_get`) and the frames drawn in the fields since the last time. `hires.py` leaves that
   line out of the comparison and checks the two numbers against its own: the list has at most libmic3d's
   clear polygon more, and the rate is within a frame a second; each disc's number against the other's list
   is their control. Each `--control` must fail:

   ```
   py sdk/samples/hires/hires.py build/sdk/samples/hires
   py sdk/samples/hires/hires.py build/sdk/samples/hires --control opaque
   py sdk/samples/hires/hires.py build/sdk/samples/hires --control low_bare
   ```

   The 3D tech demo (#666) flies through a night valley drawn by libmic3d (`samples/demo3d/README.md`).
   `demo3d.py --cull` checks libmic3d's cull of the models outside the view (#870): with it and without it, the same 120 frames
   (the demo's clock counts frames drawn) give the same polygons and the same last picture. `demo3d.py --lists`
   checks libmic3d's split of a mesh's faces between the SH-2s (#871): the same 120 frames, split and on the master
   alone, give the same VDP1 command list frame by frame, and its two controls must differ from it: the slave's
   faces joined last to first, and the slave without its cache purge before its faces:

   ```
   py sdk/samples/demo3d/demo3d.py build/sdk/samples/demo3d --cull
   py sdk/samples/demo3d/demo3d.py build/sdk/samples/demo3d --lists
   ```

   The stream sample (#175) plays `long8.wav` (`make_long.py` writes it), 80,641 samples at 11025 Hz, longer than
   a slot reaches, looped through the sound driver; the SDK's build adds it when the 68k toolchain is there, which
   the driver needs. `stream_sample.py` runs it on the native emulator and checks the audio against the WAV's
   samples read with Python's `wave` module and interpolated as the manual says (ST-077-R2 p. 11, #376), and that the
   same play without interpolation is refused; the control disc plays the first 65,536 samples only, and must fail
   first at the block they end in:

   ```
   py sdk/tests/stream_sample.py build/sdk/samples/stream/stream.cue
   py sdk/tests/stream_sample.py build/sdk/samples/stream/stream_control.cue --expect-fail "block at output" --expect-fail "(source 64518)"
   ```

   The music sample (#17) plays `music.wav` (`make_music.py` writes it) from the disc while the screen moves: 13 s of
   stereo at 22,050 Hz, encoded as QOA by the build, with an introduction and a loop to the sample after it. It needs
   the 68k toolchain too. B reads a file meanwhile, and A stops and starts the music. `music_sample.py` holds the
   sound that comes out against the disc's file, decoded apart, past the point where it loops; the control disc's
   loop begins in the wrong place, and its check must fail at the first sample of it. The MAC control (#424) sets
   the SMPC's handler straight in the BIOS's table, without Janus's entry that keeps MACH and MACL, and the sound
   must leave the music somewhere (it did at its start, 03-12-2026):

   ```
   py sdk/tests/music_sample.py build/sdk/samples/music/music.cue
   py sdk/tests/music_sample.py build/sdk/samples/music/music_control.cue --control
   py sdk/tests/music_sample.py build/sdk/samples/music/music_mac_control.cue --mac-control
   ```

   The effects sample (#1096) plays sounds kept as QOA, in work RAM and in a RAM cartridge, over the music sample's
   song. `effects_sample.py` takes the music out of the sound and holds what is left against the effects' files; it has
   its own control, a file with one sample changed:

   ```
   py sdk/tests/effects_sample.py build/sdk/samples/effects/effects.cue
   ```

   The video sample (#400) plays `INTRO.SVD` from the disc: 8 s of a zoom into the Mandelbrot set, which ffmpeg
   draws, with the music sample's sound, encoded by the build (`saturn_video_file`). B or START stops it, A plays it
   again, and when it ends the figures of the play are on the screen: frames shown, late, not shown, underruns and the
   least read ahead. It needs ffmpeg on PATH and the 68k toolchain.

   The SCU interrupt entries' test (#424): the BIOS's trampoline calls an SCU interrupt's handler as a function and
   keeps neither MACH nor MACL, which a handler in C may change, so `scu_ic_ihr_set()` gives the BIOS an entry of
   Janus's that keeps them, for the SCU's own vectors and the A-Bus's external ones, 50H-5FH (#425). `scu_mac`'s main
   loop sums 64 products with MAC.L again and again while a handler multiplies, SCU timer 0's once a frame and then
   external interrupt 0's (the CD block's Q subcode updates), and must have no wrong sum in either; the control sets
   the handlers with the BIOS's call alone and must have some in each. The refuse discs set 4EH, which is no
   interrupt, and get 60H, past the table, and must stop with the crash's "Vector refused" report, in a libjanus
   built with `-DLIBJANUS_DEBUG_RELEASE=0` (NDEBUG) too, where no assert is left (#425). External interrupt 00's
   handler also reads IST, without writing it (the SCU bulletin's item 07 prohibits that), and its bit must be the
   one `SCU_IC_IST_EXTERNAL_00` names, bit 16 (SCU User's Manual Table 2.1, p.27), and no other external bit; the IST
   control names it as libyaul did, bit 31, and must fail run as `scu_mac` is, and pass with `--ist-control` (#434).
   It reads the native's `--mednafen-debug` and, for the refusals, `--sci-out`:

   ```
   py sdk/tests/scu_mac/scu_mac.py build/sdk/tests/scu_mac/scu_mac.cue
   py sdk/tests/scu_mac/scu_mac.py build/sdk/tests/scu_mac/scu_mac_control.cue --control
   py sdk/tests/scu_mac/scu_mac.py build/sdk/tests/scu_mac/scu_mac_ist_control.cue --ist-control
   py sdk/tests/scu_mac/scu_mac.py build/sdk/tests/scu_mac/scu_mac_refuse_set.cue --refused set
   py sdk/tests/scu_mac/scu_mac.py build/sdk/tests/scu_mac/scu_mac_refuse_get.cue --refused get
   ```

   The 2D layer's test (#119) draws `tests/layer2d/scene.h`: sprites and shapes through the layer's
   command list (#120: every colour mode, flip, zoom point, form, shape and colour calculation) and two
   cell planes by hand, their cycle patterns worked out by the layer (#123). `layer2d.py` works out from
   `scene.h` alone, by the VDP1 and VDP2 manuals' rules (`rules.py`, `sprites.py`, `plane_banks.py` for the
   cycle patterns), the VDP1 command list, the VDP2 registers, VRAM, colour RAM and the frame,
   exact where the rules are and by regions inside scaled and distorted sprites, slanted edges and
   Gouraud gradients; it runs the disc with `--dump` and compares, naming each table, register or
   pixel that differs, and fails on an assert's message on the screen. The control discs change one
   thing each, and the script must fail naming it; the last one, one table fewer than the overflow, must
   pass:

   ```
   py sdk/tests/layer2d/layer2d.py build/sdk/tests/layer2d/layer2d.cue
   py sdk/tests/layer2d/layer2d.py build/sdk/tests/layer2d/layer2d_sprite_moved.cue --expect-fail "VDP1 table 9 (item 6) CMDXA" --expect-fail frame:
   py sdk/tests/layer2d/layer2d.py build/sdk/tests/layer2d/layer2d_plane_scrolled.cue --expect-fail "VDP2 SCXIN0" --expect-fail frame:
   py sdk/tests/layer2d/layer2d.py build/sdk/tests/layer2d/layer2d_priorities_swapped.cue --expect-fail "VDP2 PRINA" --expect-fail frame:
   py sdk/tests/layer2d/layer2d.py build/sdk/tests/layer2d/layer2d_depths_swapped.cue --expect-fail "VDP1 table 42 (item 18) CMDXA" --expect-fail frame:
   py sdk/tests/layer2d/layer2d.py build/sdk/tests/layer2d/layer2d_order_swapped.cue --expect-fail "VDP1 table 43 (item 20) CMDXA" --expect-fail frame:
   py sdk/tests/layer2d/layer2d.py build/sdk/tests/layer2d/layer2d_overflow.cue --expect-fail "draw_list: more tables than the command table region holds"
   py sdk/tests/layer2d/layer2d.py build/sdk/tests/layer2d/layer2d_fill.cue --fill 2001
   ```

   The high-level layer (#46, libgame2d, below) has two samples and its tests, in `tests/game2d`. They are built
   when the 68k toolchain is there, as they play sounds. `primitives.py` reads the calls of the primitives
   sample's `drawScene` and checks every dot of its frame against the ones they must draw (`reference.py`), with
   A up and down, and the sound A plays. `pong.py` plays a match of the Pong sample with a script of buttons and
   compares it with the same match worked out by its rules: the native's hash of each frame (`--frame-hashes`),
   and a sound for each bounce and point. `features.py` checks the tile maps, cameras and animations, the scenes,
   actions and collisions, liblayer2d's shapes and registers beside the layer's, the music, the text that runs
   off the screen and past -1024..1023 (#373, with the commands each part adds), the same text with a font drawn from
   a cache of the characters it shows (`loadFontCache`, #1009), and a tile map loaded in the
   middle of a frame, in a scene's enter and after `unloadTileMaps` (#374), with its control discs: each control
   must fail with the text `features.py` names for it, so one that asserts or doesn't start fails the script. `limits.py` runs two discs for each limit, one past it, which must stop on the assert that names it, and
   one at it, which must run; `sheet_align`'s past disc is a sheet padded to 8 bytes, as satasset padded one before
   #352, whose frame 1 the draw list refuses. `cost.py` prints the cycles of `game2d.h`, with a loop of known cycles as its
   control. `ember_tide.py` plays EMBER TIDE, the SDK's small game (#664, `samples/ember_tide`), with two scripts of
   buttons: the stage to its game over, and the practice that starts at the lighthouse-machine. Every field the
   native shows during play must be a new frame (`--frame-hashes`: 60 frames a second), the title's music and the
   bolts must key on, the screen must go dark once from START to the stage (#920), and the stage must end on GAME OVER;
   its control waits a field more each frame. In the
   controls below, one value changes and the check must fail on what it moves. The music, the Pong, EMBER TIDE and
   the sounds are checked on the native only:

   ```
   py sdk/tests/game2d/primitives.py build/sdk/samples/primitives/primitives.cue
   py sdk/tests/game2d/primitives.py build/sdk/tests/game2d/primitives_rectangle.cue --expect-fail "from (8, 16) to (56, 39)"
   py sdk/tests/game2d/primitives.py build/sdk/tests/game2d/primitives_line.cue --expect-fail "1 dots differ, from (152, 16) to (152, 16)"
   py sdk/tests/game2d/primitives.py build/sdk/tests/game2d/primitives_circle.cue --expect-fail "from (79, 73) to (113, 107)"
   py sdk/tests/game2d/primitives.py build/sdk/tests/game2d/primitives_text.cue --expect-fail "from (129, 76) to (236, 90)"
   py sdk/tests/game2d/primitives.py build/sdk/tests/game2d/primitives_sprite.cue --expect-fail "from (73, 129) to (82, 136)"
   py sdk/tests/game2d/primitives.py build/sdk/tests/game2d/primitives_camera.cue --expect-fail "from (7, 171) to (138, 190)"
   py sdk/tests/game2d/pong.py build/sdk/samples/pong/pong.cue
   py sdk/tests/game2d/pong.py build/sdk/tests/game2d/pong_control.cue --expect-fail "frame 147 of the match differs"
   py sdk/tests/game2d/pong.py build/sdk/samples/pong/pong.cue --replay sdk/tests/game2d/pong_replay.jsonl
   py sdk/tests/replay_check.py build/sdk/samples/pong/pong.cue sdk/tests/game2d/pong_replay.jsonl sdk/tests/game2d/pong_replay.hashes
   py sdk/tests/replay_check.py build/sdk/samples/pong/pong.cue sdk/tests/game2d/pong_replay_moved.jsonl sdk/tests/game2d/pong_replay.hashes --expect-fail "frame 1084:"
   py sdk/tests/game2d/ember_tide.py build/sdk/samples/ember_tide/ember_tide.cue
   py sdk/tests/game2d/ember_tide.py build/sdk/samples/ember_tide/ember_tide_control.cue --expect-fail pace
   py sdk/tests/game2d/features.py build/sdk/tests/game2d
   py sdk/tests/game2d/limits.py build/sdk/tests/game2d
   py sdk/tests/game2d/priority.py build/sdk/tests/game2d
   py sdk/tests/game2d/cost.py build/sdk/tests/game2d/game2d_cost.cue
   ```

   `priority.py` checks the sounds with every slot taken (#1243): the slots' registers against the rule (its control,
   every priority the other way round, must fail), and the output of 30 takes of one slot for a click (its control
   plays over the slot, and clicks).

   A game's test can come from a recording of its input (cheviman/saturn-chevoz#261): `chevoz_headless --record
   <file>` writes what the pads set each frame and what the SMPC hands the program for it, and `--replay <file>`
   plays it back, checking those bytes every frame. `replay_check.py` is a project's test from one: the disc, the
   recording, and the hashes at the frames the project chose (`--write F1,F2,...` writes them from a run, once the
   frames are judged right, and the frames' pictures beside them). With the pictures, `--report DIR` leaves for the first
   frame that changed what `framecheck.py --report` leaves of a sample's (#690, #1002): the expected, obtained and diff
   pictures, and how many dots differ and where. `--control-dot 1200,123,45` is its control. `pong.py --replay` plays the Pong match from `pong_replay.jsonl`, its script's match
   recorded, and judges it by its rules as it does the script; `pong_replay_moved.jsonl`, with START one frame later,
   is `replay_check.py`'s control.

   `tile_map_example.py` compiles each of `game2d.h`'s load examples (`loadTileMap`, `loadSprite`, `loadSound`,
   `loadMusic`, `loadFont`) as written, at file scope, beside an asset satasset converted with the symbol its
   `#include` names, with the include folders a program with `LIBRARIES game2d` gets from the Janus stage
   (`build/sdk/janus`); the song needs a program's sound driver image. It also checks that `TileMapAsset`'s comment
   lists every name satasset's header for a tile map declares and that no tile map example passes one of them (#855,
   #875). Its controls are `game2d.h` before #875, whose sprite, sound, song and font examples loaded at file scope (a
   call is no constant initializer), and before #855, whose example named its `TileMap` `level_map`, satasset's array
   of the map's pattern names:

   ```
   py sdk/tests/game2d/tile_map_example.py <satasset> <sh2eb-elf-gcc> build/sdk/janus build/sdk/samples/music/music_sound_driver.m68k/music_sound_driver.bin
   git show c394fb72:sdk/janus/libgame2d/game2d.h > <folder>/game2d.h
   py sdk/tests/game2d/tile_map_example.py <same four> --header <folder>/game2d.h --expect-fail "initializer element is not constant"
   git show 49602450:sdk/janus/libgame2d/game2d.h > <folder>/game2d.h
   py sdk/tests/game2d/tile_map_example.py <same four> --header <folder>/game2d.h --expect-fail "conflicting type"
   ```

   The fades and windows test (#127) draws one scene of `tests/fx/scenes.h` a disc, `fx_0` to `fx_28`: a
   striped cell plane with a sprite over it, and in each scene a step of a fade to black or to white
   (`fade.h`), W0, W1, the sprite window or the line window hiding the plane or the sprite, inside or
   outside, joined by OR or AND (`window.h`), or the back screen a colour a line (`back_lines.h`).
   `fx.py` works out each frame from `scenes.h` alone, by the VDP2 manual's rules, and compares it dot by
   dot, 8 bits a channel. The control disc draws scene 9 with W0 one dot wider, and the script must fail
   on that column only:

   ```
   py sdk/tests/fx/fx.py build/sdk/tests/fx
   py sdk/tests/fx/fx.py build/sdk/tests/fx --control wider --expect-fail "columns 200, lines"
   ```

   The gradation test (#308) draws one scene of `tests/gradation/scenes.h` a disc, `gradation_0` to
   `gradation_2`: three cell screens one over another, as Figure 12.4 of the VDP2 manual (p. 239) has them,
   their colour calculation on in add mode, and the gradation calculation (`gradation.h`) on the lowest one,
   off, or on the middle one. `gradation.py` works out each frame from `scenes.h` alone, by pp. 238-239, and
   compares it dot by dot; the dots whose shading reads a dot off the line or a transparent one, which the
   manual leaves open, are not compared. The two controls must also differ from scene 0's frame:

   ```
   py sdk/tests/gradation/gradation.py build/sdk/tests/gradation
   ```

   The scroll planes test (#122) draws one scene of `tests/planes/scenes.h` a disc, `planes_0` to
   `planes_21`, through the layer's planes (`liblayer2d/scroll_plane.h`): every NBG at every colour count it
   takes, 8x8 and 16x16 tiles, one- and two-word pattern names, flips, two maps larger than the plane
   scrolled past its edge both ways, bit maps on NBG0 and NBG1, a fractional scroll on NBG0 and NBG1; and
   #125's per-line effects, `planes_7` to `planes_14`: line scroll tables of each field and interval (the
   vertical increment between read lines), a horizontal increment a line, the vertical cell scroll, fixed
   increments up to 1/4 reduction (with the screens Table 5.2 takes off left out), the mosaic at 3 x 5 and 16 x 16,
   and single- and double-density interlace; and #309's colour RAM mode 2, `planes_16` and `planes_17`: palettes
   of 32-bit colours, 8 bits a channel, over cells of 16 and 256 colours (one 16-colour plane on palettes 16 and
   17, so the one-word names' supplement holds palette bits) and bit maps of 256 and 16 colours, with the same
   two scenes in mode 0 as their control, `planes_18` and `planes_19`; and #1143's planes of two pages across,
   `planes_20` at 640 x 448 (a 256-colour map of 88 x 60 cells scrolled past both pages' edges, a tile set of 337,920
   bytes the program writes, boxes of the map written with `plane_map_update`) and `planes_21` at 704 x 448 (16
   colours, 16x16 tiles, one-word names). Every frame is also compared at 8 bits a channel. `scenes.h` is written by `make_scenes.py`. `planes.py` works out
   from `scenes.h` alone, by the VDP2 manual's rules (`planes_rules.py`, `layer2d/plane_banks.py` for the cycle
   patterns), the registers, VRAM (with the line scroll and vertical cell scroll tables), colour RAM and the
   frame, exact at whole dots and decided where a fraction can't change a dot, and compares. `names.py` (#944)
   checks the pattern names the streaming writes: random maps in every format, hashed after each move of a path on the
   disc `planes_names` and worked out again from the maps and the rules. The palette
   control changes one map entry's palette, and the script must fail on that entry's dots and page word only;
   the assert control gives NBG2 2048 colours, which the layer refuses. #125's: the line control moves one line
   scroll entry a dot, and the script must fail on that row and that table only; the zoom control asks NBG0 a
   reduction past its ZMCTL designation, the screen control NBG2 beside NBG0 reduced at 256 colours, and the
   layer refuses both; #309's gives NBG0 2048 colours in mode 2, which 3.4 takes off and the layer refuses; and
   #1143's skips one box's `plane_map_update`, and the script must fail on that box's dots and NBG0's page only. The disc
   `planes_update` (`update.py`) times `plane_map_update` on the plane of `planes_20`:

   ```
   py sdk/tests/planes/planes.py build/sdk/tests/planes
   py sdk/tests/planes/names.py build/sdk/tests/planes/planes_names.cue
   py sdk/tests/planes/planes.py build/sdk/tests/planes --control palette
   py sdk/tests/planes/planes.py build/sdk/tests/planes --control assert --expect-fail "plane: NBG2"
   py sdk/tests/planes/planes.py build/sdk/tests/planes --control line
   py sdk/tests/planes/planes.py build/sdk/tests/planes --control zoom_past --expect-fail "plane: a horizontal reduction past"
   py sdk/tests/planes/planes.py build/sdk/tests/planes --control screen_off --expect-fail "NBG2 is taken off the display by NBG0"
   py sdk/tests/planes/planes.py build/sdk/tests/planes --control cram2_2048 --expect-fail "plane: 2048 colours in colour RAM mode 0 or 2"
   py sdk/tests/planes/planes.py build/sdk/tests/planes --control wide
   py sdk/tests/planes/update.py build/sdk/tests/planes/planes_update.cue"
   ```

   The sprites-over-planes test (#126) draws one scene of `tests/sprite_types/scenes.h` a disc, `sprite_types_0` to
   `sprite_types_22`: two planes with holes (NBG0 at priority 3, NBG1 at 5) and a sprite at each priority level a
   sprite type holds, with the type, priority numbers and palette of `liblayer2d/sprite_format.h`: types 0 to 7 at
   320 x 224 with a 16-bit frame buffer, 8 to F at 640 x 224 with an 8-bit one, RGB beside palette, colour RAM
   mode 0, and a normal shadow on each. Scenes 18 and 19 add the MSB shadow (#307, ST-058-R2 Figure 14.5, p. 259)
   on types 2 and 7: sprite shadows, drawn and darkened themselves, and transparent shadows (the word 8000H) with
   SDCTL's TPSDSL at 1, darkening NBG0, NBG1 and the back screen. Their controls: 20, TPSDSL 0; 21, NBG1's SDCTL
   bit off (each must differ from scene 18's frame); 22, type 0, whose MSB is a priority bit, drawn whole.
   `sprite_types.py` works out from `scenes.h` alone, by the VDP2 manual's
   sprite types (`sprite_types_rules.py`; the planes by `planes_rules.py`), SPCTL, the priority registers, CRAOFB,
   SDCTL, each sprite's colour word in its command table, the sprites' palette and the frame dot for dot. The
   controls: one sprite a level higher must fail on its own dots and colour word only; a request no type holds
   stops with the layer's assert:

   ```
   py sdk/tests/sprite_types/sprite_types.py build/sdk/tests/sprite_types
   py sdk/tests/sprite_types/sprite_types.py build/sdk/tests/sprite_types --control level
   py sdk/tests/sprite_types/sprite_types.py build/sdk/tests/sprite_types --control none_fits --expect-fail "no sprite type holds"
   ```

   The display modes test (#128) draws one scene of `tests/modes/scenes.h` a disc, `modes_0` to `modes_63`, one a
   display mode the VDP2 manual allows (TVMD, pp. 16-17): 320, 352, 640 and 704 dots by 224 and 240 lines on an
   NTSC console and by 224, 240 and 256 on a PAL one, each non-interlaced, single- and double-density interlaced,
   and the exclusive monitor's four 480-line modes. Each has two planes with holes and, but on the exclusive
   monitor (no VDP1 mode for it, VDP1 Table 4.2), sprites, a polygon and a line at the display's corners, edges and
   centre, with an RGB sprite where the frame buffer is 16 bits. `modes.py` runs the PAL scenes with `--bios eur`
   and works out each frame from `scenes.h` alone (`modes_rules.py`: the size from TVMD, the frame buffer the width
   takes, the sprite type sprite_format picks), dot for dot, both fields in double-density interlace. The controls
   must stop with the layer's assert: an RGB sprite in an 8-bit frame buffer, the list on the exclusive monitor, 256
   lines on an NTSC console:

   ```
   py sdk/tests/modes/modes.py build/sdk/tests/modes
   py sdk/tests/modes/modes.py build/sdk/tests/modes --control rgb
   py sdk/tests/modes/modes.py build/sdk/tests/modes --control exclusive
   py sdk/tests/modes/modes.py build/sdk/tests/modes --control pal256
   ```

   The rotation planes test (#124) draws one scene of `tests/rotation/scenes.h` a disc, `rotation_0` to
   `rotation_14`, through the layer's rotation planes (`liblayer2d/rotation_plane.h`): RBG0 turned about all three
   axes at several angles, scales and centres, parameter A and B, the four screen-over processes, one- and two-word
   names, a floor in perspective from a coefficient a line, floor and sky by the coefficient's MSB, A and B by the
   rotation parameter window, RBG0 over RBG1 and RBG0's bit map; and #131's two, `rotation_10`, where parameter A
   reads Xst again every line (RPRCTL) and the SCU's timer 0 moves it at line 112, and `rotation_11`, a floor whose
   coefficients carry a line colour a line (KTCTL RAKLCE), added as it is to the plane; and #309's three in colour
   RAM mode 2, palettes of 32-bit colours: `rotation_12` (RBG0 over RBG1, 16 colours), `rotation_13` (the bit map,
   256 colours) and `rotation_14` (16x16 tiles of 256 colours), scenes 8, 9 and 1 again, which are their control in
   mode 1. Every frame is also compared at 8 bits a channel. `scenes.h` is written by `make_scenes.py`.
   `rotation.py` works out from `scenes.h` alone, by the VDP2 manual's rules (`rotation_rules.py`), the registers,
   the tiles, pattern names and palettes, the rotation parameter tables and coefficients within one step of each
   field's last bit, and the frame by regions (inside tiles and bit map blocks, away from their edges by what the
   fields' last bits can move a dot; the rows next to the line where Xst moves are left undecided). The controls:
   parameter A's matrix transposed must fail on B, D and the frame; scene 10 without RAXSTRE and scene 11 without
   RAKLCE on their register and the frame:

   ```
   py sdk/tests/rotation/rotation.py build/sdk/tests/rotation
   py sdk/tests/rotation/rotation.py build/sdk/tests/rotation --control transposed --expect-fail "rotation table A B" --expect-fail "rotation table A D" --expect-fail frame:
   py sdk/tests/rotation/rotation.py build/sdk/tests/rotation --control reread_off --expect-fail "VDP2 RPRCTL" --expect-fail frame:
   py sdk/tests/rotation/rotation.py build/sdk/tests/rotation --control lines_off --expect-fail "VDP2 KTCTL" --expect-fail frame:
   ```

   The camera planes test (#1108), `tests/rotation_camera`, draws a floor and a ceiling through `rotation_camera_set`
   with libmic3d's walls standing on them, under a camera that turns and tilts a pose a field. `camera.py` checks the
   dots of six pictures against a ray cast of its own (the picture's pose is a counter the VDP1 draws), but for those
   that span over 32 dots of the map. The two controls, the floor of the version before and tables written at once,
   must fail:

   ```
   py sdk/tests/rotation_camera/camera.py build/sdk/tests/rotation_camera
   py sdk/tests/rotation_camera/camera.py build/sdk/tests/rotation_camera --wide
   py sdk/tests/rotation_camera/camera.py build/sdk/tests/rotation_camera --control old_floor --expect-fail
   py sdk/tests/rotation_camera/camera.py build/sdk/tests/rotation_camera --control at_once --expect-fail
   ```

   The debug console's text test (#38) prints the cases of `tests/dbgio_utf8/cases.h`, one a console row:
   accents written in UTF-8, characters code page 437 lacks, and bytes that are not UTF-8 (overlong forms,
   a surrogate, a broken sequence, a lead byte cut short by a flush). `dbgio_utf8.py` reads the cells back
   from VDP2 VRAM and works out each glyph from the case's bytes alone, with Python's UTF-8 decoder and its
   code page 437 codec (Unicode's `CP437.TXT`). The control disc prints `ä` where the case says `ã`, and the
   script must fail on that cell only. On both discs the VDP2's cycle patterns must hold dbgio's reads and no
   other. The scripts of the assert controls above (layer2d, planes, sprite_types, modes) check the same on the
   assert's screen, and a control fails on any other read (`chipcheck.py`'s `check_dbgio_reads`, by
   `plane_banks.py`'s rules, #344). Without the fix, the five whose assert comes after the planes are set fail
   it: `zoom_past`, `layer2d_overflow`, `none_fits`, `rgb` and `exclusive`. Only `zoom_past`'s planes had given
   NBG3 reads, from A1; the other four's were for screens that are off:

   ```
   py sdk/tests/dbgio_utf8/dbgio_utf8.py build/sdk/tests/dbgio_utf8
   py sdk/tests/dbgio_utf8/dbgio_utf8.py build/sdk/tests/dbgio_utf8 --control --expect-fail "missing: column 0: glyph 0x84, expected 0x3F"
   ```

   The test of dbgio beside a program's own planes (#345), [`tests/dbgio_planes`](tests/dbgio_planes): three
   planes made by formulas and dbgio's text over them. dbgio starts before the planes or after them, at
   320x224, in hi-res (640x224) and on the exclusive monitor (320x480). `dbgio_planes.py` checks the cycle
   patterns by `plane_banks.py`'s rules, with dbgio's NBG3 as one screen more. It also checks BGON, the text in
   dbgio's page, and every dot of the frame, worked out from `scene.h` and dbgio's font. On the `after` discs,
   none of the planes' reads may have moved. `after_in_b1` and `first_in_b1` have two planes in VRAM-B1, with a
   read in T3, where dbgio has its own when it is alone. `first_keep_a0` keeps VRAM-A0 whole, so the planes
   planned alone read their pattern names from A1. Planned with dbgio they don't. `again_normal` closes dbgio and
   starts it again beside its planes. `closed_normal` closes it, and NBG3 and its reads must be gone. The `alone`
   discs change the TV mode after dbgio starts, so its read in T7 moves.

   The 16 controls must stop on the assert that says why, with dbgio's reads alone on its screen (#344). Three
   have pattern names in A1: fixed there before and after dbgio starts, and put there by a plan made without
   dbgio. The others are NBG3 as a plane, VRAM-B1 with no two timings free, RBG0 in VRAM-B1 and RBG1, each in
   both orders; dbgio after a plan that gives the CPU VRAM-B0 (#1039; `first_cpu_b0` is the other order, and
   works); NBG1 at 2048 colours; cycle patterns cleared under dbgio; and the two sets whose
   `plane_banks_screens_t.dbgio` is wrong. With no `--disc` or `--control`, it runs all 30:

   ```
   py sdk/tests/dbgio_planes/dbgio_planes.py build/sdk/tests/dbgio_planes
   ```

   Where dbgio puts its two reads is also checked on the PC, with no disc (#1039):
   [`tests/dbgio_reads.py`](tests/dbgio_reads.py) runs the device's own functions on every combination of what
   VRAM-B1 and VRAM-B0 can have in their eight timings, when dbgio starts and at a flush, with five controls:

   ```
   py sdk/tests/dbgio_reads.py --cc gcc
   ```

   The test of two planes that read the same characters (#1057), [`tests/planes_shared`](tests/planes_shared): NBG0 and
   NBG1 over one set of 1,024 tiles of 16x16 dots and 256 colours, two whole VRAM banks of it, each plane with its own
   map. `planes_shared.py` checks both planes' reads by the manual's rules and every dot of the frame, worked out from
   `scene.h`. One control has the same sizes with nothing shared, and must stop on the assert that says NBG1's data fits
   in no bank; the other leaves NBG1's character reads out, and its frame must fail. Then the same two planes through the
   2D layer (`plane_layer_set`, #1067), NBG1's saying that its tiles are NBG0's: the frame, the reads and the tile set in
   VRAM once, with that set and with one that ends in the middle of a bank, where the planes' names go after it. The same
   planes with a set each, and a set shared with a later plane, must stop on their asserts. And the scene as two of
   libgame2d's tile maps whose assets name the same tiles (`loadTileMap`, #1074), by the same checks; with the second
   map's at another address, the load must stop on the assert:

   ```
   py sdk/tests/planes_shared/planes_shared.py build/sdk/tests/planes_shared
   ```

   The test of two pictures converted into one tile set (`MAPS`, #1077), [`tests/map_pictures`](tests/map_pictures): two
   of libgame2d's maps, a screen of hills and trees drawn apart, over one set. `map_pictures.py` checks every dot of the
   frame against the PNGs (`make_pictures.py` draws them), the set's tiles against the different ones the pictures have,
   and that VDP2 VRAM has those and no other. The control, an asset for each picture, must show the same frame with more
   tiles in VRAM:

   ```
   py sdk/tests/map_pictures/map_pictures.py build/sdk/tests/map_pictures
   ```

   The console's erase in line (#383), [`tests/dbgio_erase`](tests/dbgio_erase): each case of `cases.h` writes
   a line, puts the cursor in a column and sends `ESC [ Ps K`, with Ps 0, 1, 2 or none, from column 0 and from
   others. `dbgio_erase.py` reads the cells back and works out the ones left from ECMA-48's EL (8.3.41): 0 erases
   from the cursor to the end of the line, 1 from its start to the cursor, both included, and 2 the whole line.
   Before the fix the first erase past column 0 jumped to address 0, and the script says the program stopped
   before its end. The control writes a character into one erased cell and must fail there only:

   ```
   py sdk/tests/dbgio_erase/dbgio_erase.py build/sdk/tests/dbgio_erase
   py sdk/tests/dbgio_erase/dbgio_erase.py build/sdk/tests/dbgio_erase --control --expect-fail "el0_col5: column 7"
   ```

   dbgio on a wide screen (#444), [`tests/dbgio_wide`](tests/dbgio_wide): its text at 352, 640 and 704 dots, and
   on a screen that goes from 320 to 640, or from 352 to 704, with dbgio started. `dbgio_wide.py` checks that each text shows
   once, every dot of the frame, NBG3's four planes, and the 8 KB under dbgio's 16: the program's at 352, a blank
   page on a wide screen. The control puts the four planes back on the text's page and must fail:

   ```
   py sdk/tests/dbgio_wide/dbgio_wide.py build/sdk/tests/dbgio_wide
   py sdk/tests/dbgio_wide/dbgio_wide.py build/sdk/tests/dbgio_wide --control
   ```

   dbgio's opaque background (#445), [`tests/dbgio_background`](tests/dbgio_background): its text over light
   stripes with the background on, off, and set and cleared, and on in colour RAM mode 2. `dbgio_background.py`
   checks every dot. The control judges the disc with the background off as the one with it on, and must fail:

   ```
   py sdk/tests/dbgio_background/dbgio_background.py build/sdk/tests/dbgio_background
   py sdk/tests/dbgio_background/dbgio_background.py build/sdk/tests/dbgio_background --control
   ```

   dbgio started with nothing printed (#1110), [`tests/dbgio_blank`](tests/dbgio_blank): on both devices, at 224 and at
   448 lines, every dot must be the back screen's. The discs that print a word are its controls:

   ```
   py sdk/tests/dbgio_blank.py build/sdk/tests/dbgio_blank
   ```

   dbgio's flush of the changed rows (#952), [`tests/dbgio_rows`](tests/dbgio_rows): on both devices, the flush
   must send the rows written since the last one and no other, and text printed after the flush must show in the
   same V blank. The program writes sentinels into the page in VRAM and reads them back. `dbgio_rows.py` builds it
   from a build of the SDK; `--control`, with a build of a libjanus that sends the whole page, checks that the
   sentinel cases fail there:

   ```
   py sdk/tests/dbgio_rows.py build/sdk
   py sdk/tests/dbgio_rows.py <build of the old libjanus> --control
   ```

   The default font by its public name (#1028), [`tests/dbgio_font`](tests/dbgio_font): a program that never starts
   dbgio draws a line of it in a VDP2 bitmap; `dbgio_font.py` compares the picture with two letters drawn in the
   script and with the bytes of `font/default_font.c`, whose bit 0 is the left dot, as hello's expected frame shows it
   in dbgio's own text, and the program must hold the font once:

   ```
   py sdk/tests/dbgio_font.py build/sdk
   ```

   dbgio's colours (#355), [`tests/dbgio_colours`](tests/dbgio_colours): in colour RAM modes 0, 1 and 2, with
   NBG3's colour RAM address offset left where a plane had it, the text's dots must read the font's colours by
   the VDP2's rules (RAMCTL, CRAOFA, PNCN3 and the pattern names, ST-058-R2 pp. 43-45 and 217), and the three frames
   must be the same. Two discs put a plane's palette over dbgio's colours, one after dbgio starts and one before,
   and must stop on the assert that says why. The control puts the offset back after dbgio starts:

   ```
   py sdk/tests/dbgio_colours/dbgio_colours.py build/sdk/tests/dbgio_colours
   py sdk/tests/dbgio_colours/dbgio_colours.py build/sdk/tests/dbgio_colours --control --expect-fail N3CAOS --expect-fail dot
   ```

   The preamble's command tables (#356), [`tests/draw_list_heap`](tests/draw_list_heap): every word of the three
   tables `vdp1_env_preamble_populate` writes must be set, whatever the memory under them held. Two discs draw
   the same polygon through `draw_list`, one with the heap block `draw_list_init` takes filled first, and their
   tables and frames must be the same; a third fills its own array. The control sets a jump bit by hand:

   ```
   py sdk/tests/draw_list_heap/draw_list_heap.py build/sdk/tests/draw_list_heap
   py sdk/tests/draw_list_heap/draw_list_heap.py build/sdk/tests/draw_list_heap --control --expect-fail "draw_list_heap_control: table 1 CTRL"
   ```

   `draw_list`'s windows and its refusing mode (#572), [`tests/draw_list_windows`](tests/draw_list_windows): two
   windows in a frame, each with its own user clip and local coordinates, sprites across each clip, each window
   sorted alone, one sprite past the first window's far limit, a sprite, a line and a window that must be refused, and the
   list filled until it refuses. The script works out every table, the calls' results and every dot of the frame
   from `scene.h` and the VDP1 manual. The control's `draw_list.c` writes no user clip for the second window, which
   is then clipped by the first one's:

   ```
   py sdk/tests/draw_list_windows/draw_list_windows.py build/sdk/tests/draw_list_windows
   py sdk/tests/draw_list_windows/draw_list_windows.py build/sdk/tests/draw_list_windows --control
   ```

   `--ndebug` runs the program over a `draw_list.c` without its asserts (`LIBJANUS_DEBUG_RELEASE=0`'s build), which must
   refuse and count the same; its control leaves out the check of a refused sprite (#929):

   ```
   py sdk/tests/draw_list_windows/draw_list_windows.py build/sdk/tests/draw_list_windows --ndebug
   py sdk/tests/draw_list_windows/draw_list_windows.py build/sdk/tests/draw_list_windows --ndebug --control
   ```

   `draw_list`'s memory (#1152), [`tests/draw_list_memory`](tests/draw_list_memory): the same frame through a list from the
   heap, from an array of the program's that holds it exactly and with the sort's arrays in low work RAM must leave the same
   command tables and picture, and the last two link no `malloc()`; with no room in the heap, with `draw_list.c`'s asserts
   and without them, every call refuses and no table is written. A list given back 512 times (`draw_list_deinit`, #1153)
   leaves the heap its room; after it no table is written, or, with the list taken once more, the frame is the same:

   ```
   py sdk/tests/draw_list_memory/draw_list_memory.py build/sdk/tests/draw_list_memory
   py sdk/tests/draw_list_memory/draw_list_memory.py build/sdk/tests/draw_list_memory --control
   ```

   A kept run of tables (#1144), [`tests/draw_list_kept`](tests/draw_list_kept): 673 tables kept in VDP1 VRAM, written
   three times and drawn at a depth among other sprites in two windows, against a disc that adds the same tables one by
   one: the pictures must be the same, the run's words the other list's, and it prints what each costs. The control sorts
   the run's call as the nearest, and must fail on the picture:

   ```
   py sdk/tests/draw_list_kept/draw_list_kept.py build/sdk/tests/draw_list_kept
   py sdk/tests/draw_list_kept/draw_list_kept.py build/sdk/tests/draw_list_kept --control
   ```

   The program's own command tables at a depth (#1180), [`tests/draw_list_cmdts`](tests/draw_list_cmdts): two windows,
   each with a model of 440 polygons (one in order, one linked by CMDLINK and made by the second SH-2) between other
   polygons, against a disc that writes its whole list itself: the pictures must be the same with the models copied
   into the list (`draw_list_cmdts_add`) and in called runs (`draw_list_run_t`), and it prints what each costs. The
   control draws the first model at another depth, and must fail on the picture:

   ```
   py sdk/tests/draw_list_cmdts/draw_list_cmdts.py build/sdk/tests/draw_list_cmdts
   py sdk/tests/draw_list_cmdts/draw_list_cmdts.py build/sdk/tests/draw_list_cmdts --control
   ```

   Called runs of several arrays and in parts (#1181), [`tests/draw_list_run_arrays`](tests/draw_list_run_arrays): a
   `bones_scene_t` of the two SH-2s as one chain, an array appended in three, one model cut in two parts and two in one
   run of parts, each with a polygon through them, against a disc that writes its whole list itself: the pictures must
   be the same, and it prints what each way of sending costs. The control draws the polygon that goes through the first
   model over it, and must fail on the picture:

   ```
   py sdk/tests/draw_list_run_arrays/draw_list_run_arrays.py build/sdk/tests/draw_list_run_arrays
   py sdk/tests/draw_list_run_arrays/draw_list_run_arrays.py build/sdk/tests/draw_list_run_arrays --control
   ```

   The frame's list beside the one the VDP1 has (#1182), [`tests/draw_list_frames`](tests/draw_list_frames): a list that
   takes the VDP1 most of a field, made by a CPU that takes half of one, in the variable and automatic intervals and
   changing with the VDP2 commit, against a disc that writes it at table 0 and waits: every picture taken while the
   lists change must be one whole list, the still one the hand-written one's, and the lists must take one field each
   where the hand-written ones take two. The control sends each list over the one being drawn, and must fail on a
   picture:

   ```
   py sdk/tests/draw_list_frames/draw_list_frames.py build/sdk/tests/draw_list_frames
   py sdk/tests/draw_list_frames/draw_list_frames.py build/sdk/tests/draw_list_frames --control
   ```

   In the automatic interval, where `draw_list_show` returns at once, [`tests/draw_list_auto`](tests/draw_list_auto): a
   list and a VDP2 register a field, with some 80 % of it in the CPU and in the VDP1: every picture must have the
   sprites and the back screen of one list, and the lists must take a field each. The control writes table 0's CMDLINK
   itself in the V blank that sends the register, and must show them out of step. With `--fade` the back screen is a fade
   by mix's (#1186), and every picture must be one step from the first line to the last; its control gives the fade two
   places of VRAM:

   ```
   py sdk/tests/draw_list_auto/draw_list_auto.py build/sdk/tests/draw_list_auto
   py sdk/tests/draw_list_auto/draw_list_auto.py build/sdk/tests/draw_list_auto --control
   py sdk/tests/draw_list_auto/draw_list_auto.py build/sdk/tests/draw_list_auto --fade
   py sdk/tests/draw_list_auto/draw_list_auto.py build/sdk/tests/draw_list_auto --fade --control
   ```

   Called runs that share the list's region (#1183), [`tests/draw_list_region`](tests/draw_list_region): frames of 200
   and 1,300 tables by turns in a region of 1,600, then of 1,300 each, against a disc that writes them at table 0 and one
   with the run in two fixed places: every picture must be one whole list, the lists must take the fields they take with
   fixed places, and a run longer than the region must be refused. The control lays one frame over the other, and must
   fail on a picture:

   ```
   py sdk/tests/draw_list_region/draw_list_region.py build/sdk/tests/draw_list_region
   py sdk/tests/draw_list_region/draw_list_region.py build/sdk/tests/draw_list_region --control
   ```

   The screens a program writes (#1146, `layer2d/page_plane.h`), [`tests/page_planes`](tests/page_planes): NBG0 and NBG1 over
   the same characters, in two copies, with line and column tables. A frame that rewrites a whole copy, one that changes a
   few cells, columns on and off, a changed map, and line tables whose fields change
   by frame (#1157): every frame the emulator shows must be one of the pictures the script
   works out, whole and in order. The variants run it with one copy, with one screen and with 3 pages a copy; the controls
   write into the copy on the screen, give a plane of two pages an odd one, and leave out the gap before the second copy:

   ```
   py sdk/tests/page_planes/page_planes.py build/sdk/tests/page_planes
   py sdk/tests/page_planes/page_planes.py build/sdk/tests/page_planes --variant one_copy
   py sdk/tests/page_planes/page_planes.py build/sdk/tests/page_planes --variant nbg1_alone
   py sdk/tests/page_planes/page_planes.py build/sdk/tests/page_planes --variant three_pages
   py sdk/tests/page_planes/page_planes.py build/sdk/tests/page_planes --variant line_fields
   py sdk/tests/page_planes/page_planes.py build/sdk/tests/page_planes --control shown
   py sdk/tests/page_planes/page_planes.py build/sdk/tests/page_planes --control map
   py sdk/tests/page_planes/page_planes.py build/sdk/tests/page_planes --control old_stride
   py sdk/tests/page_planes/page_planes.py build/sdk/tests/page_planes --control kept_fields
   ```

   Its options (#1163), [`options.c`](tests/page_planes/options.c): three planes of 1,024 x 1,024 dots of 16 x 16
   characters in 256 colours, two with line tables and one that moves whole, over one set of 1,024 characters, and a text of
   8 x 8 cells on NBG3 with a set of its own; the special priority by character; NBG2 and NBG3 hidden and shown; the planes
   of NBG0 and NBG1 exchanged; NBG0's line table off and on again. The variants run it with two copies,
   and write three line tables while the frame before waits for its commit. The controls say NBG0's characters are 8 x 8, show NBG2 without its reads, exchange the maps without
   the line tables, leave the special priority off and write into the table on the screen:

   ```
   py sdk/tests/page_planes/page_plane_options.py build/sdk/tests/page_planes
   py sdk/tests/page_planes/page_plane_options.py build/sdk/tests/page_planes --variant copies
   py sdk/tests/page_planes/page_plane_options.py build/sdk/tests/page_planes --variant lines3
   py sdk/tests/page_planes/page_plane_options.py build/sdk/tests/page_planes --control char_size
   py sdk/tests/page_planes/page_plane_options.py build/sdk/tests/page_planes --control bgon
   py sdk/tests/page_planes/page_plane_options.py build/sdk/tests/page_planes --control maps
   py sdk/tests/page_planes/page_plane_options.py build/sdk/tests/page_planes --control priority
   py sdk/tests/page_planes/page_plane_options.py build/sdk/tests/page_planes --control lines3_screen
   ```

   A map with more different cells than VRAM holds (#1223, `layer2d/cell_cache.h`),
   [`tests/cell_cache`](tests/cell_cache): 3 x 3 and 6 x 6 character cells at 320 and 640 dots on one and two planes,
   256 colours, scrolls, jumps, late and changed cells, every picture compared with the map drawn whole; its controls
   (a place taken while on the screen, the edge's cut cells left out) must fail.

   ```
   py sdk/tests/cell_cache/cell_cache.py build/sdk/tests/cell_cache
   ```

   The fade by mix (#1161, `layer2d/fade.h`), [`tests/fade_mix`](tests/fade_mix): NBG0, NBG1, two sprites and the back
   screen of one colour, two groups fading to white and then from another colour, by their own amounts. Every frame the
   emulator shows must be one of the pictures the script works out, whole and in order, so the back screen and the sprites
   go with the planes to the bit. The variant runs it in colour RAM mode 2; the controls fade by offset and give NBG1 a
   mix of its own first, which must stop on the fade's assert:

   ```
   py sdk/tests/fade_mix/fade_mix.py build/sdk/tests/fade_mix
   py sdk/tests/fade_mix/fade_mix.py build/sdk/tests/fade_mix --variant rgb888
   py sdk/tests/fade_mix/fade_mix.py build/sdk/tests/fade_mix --control offset
   py sdk/tests/fade_mix/fade_mix.py build/sdk/tests/fade_mix --control taken
   ```

   What a see-through sprite covers, drawn again inside it (#1164),
   [`tests/draw_list_see_through`](tests/draw_list_see_through): a shield, a beam and a water's surface over normal,
   scaled and distorted sprites, polygons, a line and a polyline, some out of their boxes and some in front, in two
   windows, against a disc that draws the same by hand, each see-through one's copies in a window of its own with the box
   as its clip: the two pictures must be the same. A third disc fills lists with no room for the copies, and a fourth
   prints what the call costs. Two more draw a see-through sprite over the rows the V blank's erase doesn't reach, with
   `draw_list_erase_cover_add()` and with no cover: the same picture. The control adds the see-through ones plainly, and
   the erase's cover as a plain polygon, and must fail on both pictures:

   ```
   py sdk/tests/draw_list_see_through/draw_list_see_through.py build/sdk/tests/draw_list_see_through
   py sdk/tests/draw_list_see_through/draw_list_see_through.py build/sdk/tests/draw_list_see_through --control
   ```

   What the call cost in SH-2 cycles on the native emulator, over the plain add, not measured on the console:

   | Tables looked at | Copied | Over the add |
   |---|---|---|
   | 10 normal sprites | 0 | 900 |
   | 100 normal sprites | 0 | 4,000 |
   | 300 normal sprites | 0 | 11,500 |
   | 100 normal sprites | 10 | 6,400 |
   | 100 normal sprites | 50 | 12,000 |
   | 300 normal sprites | 50 | 20,400 |
   | 100 normal sprites, added nearest first | 50 | 40,800 |
   | 100 distorted sprites | 0 | 15,800 |

   So about 37 cycles a normal sprite looked at, 155 a distorted one, 170 a table copied, and, for tables added with
   the nearest first, about 23 for each pair the copies have to swap. `draw_list_sprite_add()` takes the 157 cycles a
   sprite it took: its machine code is the same as before.

   High-speed shrink (#706), [`tests/draw_list_hss`](tests/draw_list_hss): characters 8, 16 and 32 dots wide, a colour a
   column, scaled and distorted, at 41 widths, as they are and flipped, with the bit off and on. The script works out
   the column each dot of the frame takes from the VDP1 manual's Figure 6.5 and compares every dot. The control disc
   leaves the bit off, and must fail in the sprites the bit changes and in no other:

   ```
   py sdk/tests/draw_list_hss/draw_list_hss.py build/sdk/tests/draw_list_hss
   py sdk/tests/draw_list_hss/draw_list_hss.py build/sdk/tests/draw_list_hss --control
   ```

   A string's glyphs (#929), [`tests/text_run`](tests/text_run): the same strings through `text_vdp1_draw` and a
   sprite at a time, with a character the font hasn't, two lines, glyphs past the vertices' range on either side, a
   string past the far limit and a list without room for a whole one. The script works out every table and the calls
   refused from `scene.h` and the VDP1 manual. A control's `draw_list.c` takes the next character, the other's doesn't
   look at the corner's range:

   ```
   py sdk/tests/text_run/text_run.py build/sdk/tests/text_run
   py sdk/tests/text_run/text_run.py build/sdk/tests/text_run --control character
   py sdk/tests/text_run/text_run.py build/sdk/tests/text_run --control range
   ```

   `draw_list_work`, the list in the program's memory (#579), [`tests/draw_list_work`](tests/draw_list_work), on
   the PC: each option (the entry size and the halves, the SCU's table and its length, the words sent, the head
   tables written word by word, the near limit as a shift of the program's distance and the shifts taken, the
   command and point limits, a window's far limit and its tables, a later window refused, the records drawn at the
   close in call order, or before it by the slave or at a finish, in parts, and in the same place in the order (#1043,
   #1044), a work run in parts, the refusals counted, the corner a command starts at, the command over the screen at
   each frame's start and the modes that skip it, a longword's words, the screen's window and a command over the
   screen) against what the script works out from the options, every word written to VDP1 VRAM
   and every transfer with its words. `--controls` breaks each option in a copy of `draw_list_work.c` (or its
   header): each of the 51 must differ, and its object must not be the original's. libsgl's list runs over it
   (`sgl_list.py`):

   ```
   py sdk/tests/draw_list_work.py --cc gcc
   py sdk/tests/draw_list_work.py --cc gcc --controls
   ```

   `sprite_command`, a sprite's words (#587), [`tests/sprite_command`](tests/sprite_command), on the PC: a
   sprite's character from an entry of the program's texture table (PMOD, COLR, SRCA, SIZE, GRDA), a 16.16
   position's dot, a scaled size from a scale and a texture's size, the zoom point a code gives or the one given in
   its place, the limits a corner must be inside (the window's edges and the program's margins, both ends in), a
   table copied with its 16th word left, and the four-corner, scaled and turned sprites, the turned one with each
   start, against what the script works out from `sprite_command.h`'s arithmetic, 13995 lines. `--controls` breaks
   one rule at a time in a copy of liblayer2d: each of the 29 runs must differ, and its objects must not be the
   original's. libsgl's sprite.c runs over it (`sgl_list.py`):

   ```
   py sdk/tests/sprite_command.py --cc gcc
   py sdk/tests/sprite_command.py --cc gcc --controls
   ```

   liblayer2d's turned sprite (#573), [`tests/sprite_turn`](tests/sprite_turn): the corners `sprite_turn_corners`
   gives over 18432 cases (every 256th angle, the nine zoom points, four scale pairs, two sizes) against
   `sprite_turn.h`'s rounding worked out in Python and the true rotation, and six sprites drawn through
   `sprite_turn_add` whose command tables and frame dots are at those corners; and the same with
   `sprite_turn_fine.h`'s other rule (#577), A and the sides walked, every product taken to 16.16, against
   that header's arithmetic. `--controls` also runs the two control discs (each product rounded on its own; the sprites a dot
   right), the apart rule against the real dump, and the other rule's dump against the default rule, which must
   fail:

   ```
   py sdk/tests/sprite_turn/sprite_turn.py build/sdk
   py sdk/tests/sprite_turn/sprite_turn.py build/sdk --controls
   ```

   Janus's default VDP1 environment in each TV mode (#384), [`tests/vdp1_env_modes`](tests/vdp1_env_modes): one
   disc a clock sets its modes and records MODR and the TVMR, EWLR and EWRR Janus wrote (`vdp1_env_regs_get`, the
   registers are write-only). On the exclusive monitor the VDP1 must be in HDTV with the erase area of its own
   320x240 or 352x240 screen (ST-013-R3 Table 4.2, p. 37, and p. 48's X3 limit); in the other modes the registers
   must be the earlier ones. The controls set the earlier default and must fail at 640 and 704 dots:

   ```
   py sdk/tests/vdp1_env_modes/vdp1_env_modes.py build/sdk/tests/vdp1_env_modes
   py sdk/tests/vdp1_env_modes/vdp1_env_modes.py build/sdk/tests/vdp1_env_modes --control --expect-fail exclusive_640x480 --expect-fail exclusive_704x480
   ```

   RAMCTL as Janus's start leaves it (#389), [`tests/ramctl`](tests/ramctl): colour RAM mode 1, both VRAMs
   divided and every rotation data bank select at 0, where the code before left 0301H (mode 0, RDBSA0 01B). The
   control sets mode 0 itself and must fail on CRMD only:

   ```
   py sdk/tests/ramctl/ramctl.py build/sdk/tests/ramctl
   py sdk/tests/ramctl/ramctl.py build/sdk/tests/ramctl --control --expect-fail CRMD
   ```

   The text test (#38) draws the strings of `tests/text/en.po` or `es.po` in `font.png`'s 8x16 glyphs
   (`make_font.py` writes the sheet from dbgio's default font, with Á, Í, Ó and Ú made), as VDP1 sprites at
   whole pixels with each glyph's width, a line built at run time among them, and one string as cells of
   NBG0's map (liblayer2d's `text.h`). `text.py` draws the frame from the sheet, `font.txt`, the PO files and
   `scene.h` alone and compares it pixel for pixel. The controls: `text_moved`, built from `font_moved.png`
   (one dot of 'A' moved), differs in those two pixels; each disc fails in the other language. `text_console`
   takes the console's language from SMEM (`--smem`, the native's): Spanish with 3, English with 0 and with 1
   (German, which the test lacks). `po_build.py` builds the test as a project: a string with a character the
   font lacks fails the build naming it, and with the string fixed the build passes:

   ```
   py sdk/tests/text/text.py build/sdk/tests/text/text_en.cue --language en
   py sdk/tests/text/text.py build/sdk/tests/text/text_es.cue --language es
   py sdk/tests/text/text.py build/sdk/tests/text/text_moved.cue --language en --expect-fail "FAIL frame: 2 of 71680 pixels differ"
   py sdk/tests/text/text.py build/sdk/tests/text/text_es.cue --language en --expect-fail "pixels differ from"
   py sdk/tests/text/text.py build/sdk/tests/text/text_console.cue --language es --smem 00000003
   py sdk/tests/text/text.py build/sdk/tests/text/text_console.cue --language en --smem 00000001
   py sdk/tests/text/text.py build/sdk/tests/text/text_console.cue --language en --smem 00000003 --expect-fail "pixels differ from"
   py sdk/tests/text/po_build.py build/sdk
   ```

   `text_width` (#1150): `text_width` draws each string up to the end of each of its lines with a glyph after it,
   and the farthest place `text_vdp1_draw` puts that glyph must be what `text_width` gives: a font with widths, one
   without, one with no `?`, LF, UTF-8 and characters the font lacks. Its control takes the glyph a dot right:

   ```
   py sdk/tests/text/width.py build/sdk/tests/text/text_width.cue
   py sdk/tests/text/width.py build/sdk/tests/text/text_width_control.cue --control
   ```

   The font file test (#695), [`tests/font_file`](tests/font_file): `font_file_bdf` draws the strings of
   `bitmap/en.po` in `fonts/PixelOperator-24.bdf` (made from `fonts/PixelOperator.ttf` by `make_bdf.py`) as
   satasset reads it, `font_file_sheet` in `sheet.png`, the sheet
   `make_sheet.py` made from the same BDF with its own reader (16x25 glyphs), and `font_file.py --mode bitmap` finds
   each frame equal to the BDF's bitmaps dot for dot, so the two frames are equal. `font_file_outline` draws
   `outline/en.po`'s string in `fonts/PixelOperator.ttf` at 16 and 24 dots to the em, each glyph with its advance, and
   each character alone under it; `font_file.py --mode outline` moves each glyph alone to the pen the advances
   `ttf_metrics.py` reads from the font file give and finds the line equal. The controls: `font_file_sheet_moved`
   (one dot moved) and `font_file_outline_control` (the pen one dot more a glyph). A character the font file lacks
   failing the build is in satasset's own test (`tools/tests/satasset_font.py`):

   ```
   py sdk/tests/font_file/font_file.py build/sdk/tests/font_file/font_file_bdf.cue --mode bitmap
   py sdk/tests/font_file/font_file.py build/sdk/tests/font_file/font_file_sheet.cue --mode bitmap
   py sdk/tests/font_file/font_file.py build/sdk/tests/font_file/font_file_sheet_moved.cue --mode bitmap --expect-fail "FAIL frame: 2 of 71680 pixels differ"
   py sdk/tests/font_file/font_file.py build/sdk/tests/font_file/font_file_outline.cue --mode outline
   py sdk/tests/font_file/font_file.py build/sdk/tests/font_file/font_file_outline_control.cue --mode outline --expect-fail "FAIL advances: font 0" --expect-fail "FAIL advances: font 1"
   ```

   The Japanese text sample (#696), [`samples/japanese`](samples/japanese): `ja.po`'s twelve pages, 645 different
   characters, in 16x16 glyphs (8x16 the half-width ones), each page broken into lines by `text_wrap` and drawn by
   libgame2d's `drawTextFont`, as any other font, from a cache of 240 glyphs in VDP1 VRAM (`loadFontCache`, #1009).
   `japanese.py` draws every page from the font file and `ja.po`, with line breaking rules of its own, and finds every
   frame of the run equal to its page's; it also finds in the font the build made the characters the pages use and no
   other. `japanese_sjis` is built from the same file in Shift-JIS and its program is the same bytes.
   `japanese_small` has a cache of 64: the four pages before the first that needs more are drawn, and that one stops the
   program on the assert that says so, with nothing of it drawn. `japanese_plane` shows the same pages, dot for dot, on a
   scroll screen with no VDP1 command, its VDP2 VRAM with room for 240 glyphs (`text_plane.h`, #1008):
   `japanese_plane_all` has room for all of them, and `japanese_plane_small` for 60, where a page that needs more isn't
   shown, not even in part, over a red screen. `japanese_plane_moved` is its control. `japanese_moved`, the control, has one dot of one glyph moved and must fail:

   ```
   py sdk/samples/japanese/japanese.py build/sdk/samples/japanese/japanese.cue --same build/sdk/samples/japanese/japanese_sjis.cue
   py sdk/samples/japanese/japanese.py build/sdk/samples/japanese/japanese_small.cue --small
   py sdk/samples/japanese/japanese.py build/sdk/samples/japanese/japanese_moved.cue
   py sdk/samples/japanese/japanese.py build/sdk/samples/japanese/japanese_plane.cue --plane 240
   py sdk/samples/japanese/japanese.py build/sdk/samples/japanese/japanese_plane_all.cue --plane 660
   py sdk/samples/japanese/japanese.py build/sdk/samples/japanese/japanese_plane_small.cue --plane 60
   py sdk/samples/japanese/japanese.py build/sdk/samples/japanese/japanese_plane_moved.cue --plane 240
   ```

   The editors sample (#691), [`samples/editors`](samples/editors): a village from a Tiled map, a cave from an LDtk level
   and a hero from an Aseprite sprite, each converted from the editor's file as it is, with its objects, what is solid and
   its tags. `editors_png` is the same program with its pictures from PNGs that `make_assets.py` draws apart: `editors.py`
   finds every one of 720 frames equal in both, and each frame of the hero's animations changing when the file's
   milliseconds say, at 60 Hz. Its two controls must fail: `editors_moved`, whose hero has one dot changed, and `--shift
   17`, which adds a frame's time to the first frame's:

   ```
   py sdk/samples/editors/editors.py build/sdk/samples/editors/editors.cue --same build/sdk/samples/editors/editors_png.cue
   py sdk/samples/editors/editors.py build/sdk/samples/editors/editors.cue --same build/sdk/samples/editors/editors_moved.cue
   py sdk/samples/editors/editors.py build/sdk/samples/editors/editors.cue --shift 17
   ```

   The repository's font for it, `fonts/codes.bdf`, isn't a typeface: it draws each character as its code point, as no
   Japanese font at hand is CC0. For the pages to be read, `make_font.py --hex <unifont.hex> --out <font.bdf>` makes a
   BDF of their characters from GNU Unifont (SIL OFL 1.1), and the build takes it, or any BDF or TTF, with
   `-DJAPANESE_FONT=<font.bdf>` (the check then needs `--font <font.bdf>`).

   gamemath's vec3 test (#136), [`tests/fix16_vec3`](tests/fix16_vec3): `fix16_vec3_normalize`,
   `fix16_vec3_normalized` and `fix16_vec3_length` on 21 vectors, from components of one step to +-32768 and
   lengths around 181, 1000 and 30000, printed through `--sci-out` (the native's). `fix16_vec3.py` checks each
   unit vector within one step of the float one, component by component, and each length within one step or one
   part in 2^19, and a length past fix16's largest as that largest. It runs on the emulator, not the PC, since
   the three are SH-2 code (`dmuls.l`, `mac.l`, the DIVU); libyaul's code, the control, fails 20 of the 21:

   ```
   py sdk/tests/fix16_vec3.py build/sdk
   ```

   Its C++ pair (#304), [`tests/fix16_vec3_cxx`](tests/fix16_vec3_cxx): `fix16_vec3_t::start_normalization`
   and `end_normalization`, the two halves of `fix16_vec3_normalize` around the DIVU's division, on the same 21
   vectors with other work between the halves. `fix16_vec3_cxx.py` checks each unit vector within one step of the
   float one, and the vector between the halves as a copy of itself scaled by a power of two, its largest
   component in [16, 32). The control disc runs libyaul's pair, 1.0 / `length()` in fix16, and must fail the unit
   check at every length around 181, 1000 and 30000:

   ```
   py sdk/tests/fix16_vec3_cxx.py build/sdk
   ```

   gamemath's vec2 test (#302), [`tests/fix16_vec2`](tests/fix16_vec2): `fix16_vec2_normalize`,
   `fix16_vec2_normalized`, `fix16_vec2_length` and `fix16_vec2_sqr_length` on 23 vectors, from components of one
   step to +-32768 and lengths around 181, 1000 and 30000, by the same method and checks as the vec3 test, plus the
   squared length within one step where it fits fix16 (a length under 181). libyaul's vec2 code is the control,
   which fails 22 of the 23, all but the zero vector:

   ```
   py sdk/tests/fix16_vec2.py build/sdk
   ```

   gamemath's fast unit vector (#588), [`tests/fix16_vec_newton`](tests/fix16_vec_newton):
   `fix16_vec3_normalize_table_newton2`, `fix16_vec2_normalize_table_newton2` and their `normalized` forms, the
   option beside the exact functions (a table's guess of 1 / length and two Newton steps), on the vectors at both
   ends of every entry of the table's range (88 for a 3-vector, 56 for a 2-vector), a sweep of 256 across fix16's
   range and the named ends, written to VDP2 VRAM and read from `--dump`. `fix16_vec_newton.py` checks each
   component and the unit vector's length against the exact unit vector worked out with Python's integers, within
   the errors `fix16_vec3.h` and `fix16_vec2.h` state, and each one the arithmetic `fix16_vec-internal.h` states;
   its controls, the same code with one Newton step fewer and with each index reading its neighbour's entry, must
   pass the stated error, and nm must find them in the ELF. It reports the cycles of one unit vector, exact against
   the option, in interleaved passes:

   ```
   py sdk/tests/fix16_vec_newton.py build/sdk
   ```

   gamemath's vector scale without libgcc's shifts by a count (#627), [`tests/fix16_vec_scale`](tests/fix16_vec_scale):
   the exact unit vectors, the fast ones (#588) and the lengths of `fix16_vec3` and `fix16_vec2` against a copy of
   them with the scale as it was before #627 (shifts by a count, which GCC calls `__ashrsi3` and `__ashlsi3` for),
   on a sweep that reaches every scale, from down by 2^11 to up by 2^20, vectors already in [16.0, 32.0) and the
   named ends, written to VDP2 VRAM and read from `--dump`. `fix16_vec_scale.py` checks that both give the same
   words; its control, the copy with its down scale rounded instead of cut, must differ. In the ELF's disassembly
   no library function the disc calls may reach a libgcc shift, and the copy must (the disassembly's control).
   It reports the cycles of each, before against after, in interleaved passes, and fails if after is not faster in
   every pair:

   ```
   py sdk/tests/fix16_vec_scale.py build/sdk
   ```

   The bound gamemath's exact unit vectors meet (#628), [`tests/fix16_vec_unit_bound`](tests/fix16_vec_unit_bound):
   `fix16_vec3_normalized`, `fix16_vec3_normalize`, `fix16_vec3_normalize_start`/`_end`, `fix16_vec2_normalized`
   and `fix16_vec2_normalize` on a sweep of 1024 vectors across fix16's range, 64 already in [16.0, 32.0) and the
   named ends (#588's two largest errors among them), written to VDP2 VRAM and read from `--dump`.
   `fix16_vec_unit_bound.py` checks each unit vector as `fix16_vec-internal.h`'s arithmetic gives it, and each
   component against the exact unit vector worked out with Python's integers, within the bound `fix16_vec3.h` and
   `fix16_vec2.h` state, which must be at least the one the script derives from the arithmetic's three parts; some
   vector must pass half a step. The same arithmetic, modelled, is swept over a million more vectors. Its control,
   the components cut instead of rounded, must pass the stated bound. A variant rounded exactly to the nearest step
   (each component near a tie checked in integers) must stay within half a step, and its cycles are reported
   against the library's in interleaved passes:

   ```
   py sdk/tests/fix16_vec_unit_bound.py build/sdk
   ```

   gamemath's cross magnitude test (#303), [`tests/fix16_cross`](tests/fix16_cross): `fix16_vec3_cross_mag`,
   the cross product's squared magnitude, on 32 pairs of vectors: results under 32768.0, some from products far
   past fix16 and some from nearly parallel vectors, the edge of fix16, and past it up to components of +-32768,
   printed through `--sci-out`. `fix16_cross.py` checks each result within half a step of the exact squared
   magnitude, worked out in integers, and a result past fix16's largest as that largest. libyaul's code, the
   control, fails 19 of the 32:

   ```
   py sdk/tests/fix16_cross.py build/sdk
   ```

   gamemath's 5-bit to 8-bit colour widening (#44), [`tests/rgb1555_rgb888`](tests/rgb1555_rgb888):
   `RGB1555_RGB888` and `rgb1555_rgb888_conv` on every 5-bit value of each channel (32 lines, red, green and blue
   each running through all 32), printed through `--sci-out`. `rgb1555_rgb888.py` checks each channel against
   `x << 3 | x >> 2` (1 to 8, 16 to 132, 31 to 255). libyaul's rule, the control, fails 62 of the 64 results; the
   script fails it offline before every run:

   ```
   py sdk/tests/rgb1555_rgb888.py build/sdk
   ```

   janus.h in a C++ program under C++20 and C++17 (#339), [`tests/fix16_mat33_cxx`](tests/fix16_mat33_cxx):
   `fix16_mat33_t` built from nine different values (at run time, at compile time and by `from_double`) and from
   three rows (#354, at run time and at compile time), two discs, `-std=c++20` and the SDK's `-std=c++17`, each
   compiled with `-Wsystem-headers` so janus.h's warnings show. `fix16_mat33_cxx.py` fails on any warning (none is
   known since #353), checks that each disc prints its `__cplusplus` and every value in its place, and that the
   controls fail to build: the constructor's old parenthesized form under C++20 on "could not convert" and under
   C++17 with `-Werror` on GCC's warning, `__noreturn` where #353 found it on both of its warnings, and the
   constructor from rows declared and never defined, as before #354, on its undefined reference:

   ```
   py sdk/tests/fix16_mat33_cxx.py build/sdk
   ```

   gamemath's cross product test (#338), [`tests/fix16_vec3_cross`](tests/fix16_vec3_cross): `fix16_vec3_cross`
   on 34 pairs of vectors, from whole steps through parts of a step, half-step ties of both signs and the look-at's
   two crosses, to the edges of fix16 (32767.99998 and -32768.0, a half step past each) and past them up to
   components of +-32768, printed through `--sci-out`. `fix16_vec3_cross.py` checks every component against the
   exact one worked out in integers, rounded to the nearest step (a half step away from zero) and saturated at
   fix16's ends, and v1 x v0 against -(v0 x v1). The control, libyaul's code on the same disc, must pass the 8 pairs
   of whole steps and fails 19 of the 34. It prints the cycles a call takes, the SDK's against the control's:

   ```
   py sdk/tests/fix16_vec3_cross.py build/sdk
   ```

   gamemath's square root test (#301), [`tests/fix16_sqrt`](tests/fix16_sqrt): `fix16_sqrt` of 22 named values
   (0, one to three steps, around 2^30 raw where libyaul's loop began to lose the remainder's top bit, 30000.0,
   181.0 squared and the step under it, 0x7FFFFFFF, and three negative values, read as unsigned) and of 64 values
   swept from 0 to 2^31, printed through `--sci-out`. `fix16_sqrt.py` checks each root against the exact floor,
   Python's `math.isqrt(value << 16)`, and prints the FRT ticks a pass over the 86 roots takes. Its control is the
   sdk before #301: a reference configured from that commit's `sdk/` builds the same disc with libyaul's loop, which
   fails 33 of the 86:

   ```
   py sdk/tests/fix16_sqrt.py build/sdk
   ```

   gamemath's 16-bit sine, cosine and tangent test (#576), [`tests/fix16_trig_trunc`](tests/fix16_trig_trunc): every
   one of the 65536 angles through `fix16_sin_trunc`, `fix16_cos_trunc`, `fix16_sincos_trunc`,
   `fix16_sincos_trunc_step` (a step of 2), `fix16_tan_trunc`, `fix16_tan_trunc_step4` (#623),
   `fix16_angle_table_nearest_get` (steps of 8, 256
   and a turn), `math3d_view_distance_tan_calc` (320 dots) and `math3d_view_distance_fov_calc` (320 dots, steps of
   8), hashed by blocks of 4096 and printed through
   `--sci-out`, with 15 named distances. `fix16_trig_trunc.py` works the same hashes out from the exact values
   (each sine and cosine from its series at the angle itself, in integers scaled by 2^256, truncated toward zero) and
   needs every block exact; each control, on the same disc, must miss: gamemath's older 1024-step `fix16_sin`,
   `fix16_cos`, `fix16_sincos` and `fix16_tan`, every angle for the step and for `fix16_tan_trunc_step4`, the table
   read at the step below, the
   distance rounded to the nearest, the field of view's half at the step below. It prints the cycles a call takes, the new functions' against the older ones':

   ```
   py sdk/tests/fix16_trig_trunc.py build/sdk
   ```

   gamemath's fine sine and cosine test (#1272), [`tests/fix16_sin_fine`](tests/fix16_sin_fine): every one of the 65536
   angles through `fix16_sin_fine`, `fix16_cos_fine` and `fix16_sincos_fine`, their hashes against the rule's values, the
   largest error against the true ones (1.96 steps, the table's entry 396.05), and the cycles of the three pairs, with the
   cache warm, shared with other data and purged:

   ```
   py sdk/tests/fix16_sin_fine.py build/sdk
   ```

   gamemath's division by a constant test (#1269), [`tests/fix16_div_const`](tests/fix16_div_const): `fix16_div_const`
   in C and C++ beside `fix16_div`, its constants proved exact by arithmetic, no call and no division unit in the object
   code at -O0, -Os and -O2, the divisors that must not build, the cycles, and on the PC all 2^32 dividends of each
   divisor (`--no-every` leaves those out; it needs a compiler for the PC):

   ```
   py sdk/tests/fix16_div_const.py build/sdk
   ```

   gamemath's vector length test (#1270), [`tests/fix16_vec_length`](tests/fix16_vec_length): the root of the 64-bit sum
   of the squares on the PC against the exact floor, with three broken copies that must fail, the largest error and the
   cycles of the three lengths by range, before and after, and the disc's words against the PC's (it needs a compiler for
   the PC):

   ```
   py sdk/tests/fix16_vec_length.py build/sdk
   ```

   gamemath's entries that take the sine and cosine from the caller (#590),
   [`tests/fix16_rotation_sincos`](tests/fix16_rotation_sincos): `fix16_mat33_x/_y/_z_sincos_rotate`,
   `fix16_mat33_x/_y/_z_rotation_sincos_create`, `fix16_mat33_rotation_sincos_create`,
   `fix16_mat43_x/_y/_z_sincos_rotate`, `fix16_quat_euler_sincos` and `fix16_quat_axis_sincos`, each over 4096 cases
   of its words (whole, and sign-extended from 18, 20 and 24 bits; in place and into another matrix), and the twelve
   angle functions that call them over the 65536 angles, hashed by blocks and printed through `--sci-out`.
   `fix16_rotation_sincos.py` works the same hashes out from the arithmetic the headers state, in Python integers
   (`fix16_mul`'s product bits 16 to 47, `mac.l`'s sum modulo 2^64; the angle functions with `fix16_sin.inc`'s 1024
   steps) and needs every block exact. Each control, on the same disc, must miss: the entry with its first sine one
   step larger, and the angle function's entry given `fix16_sincos_trunc`'s values; and, worked out on the PC, the
   products rounded to the nearest. `--angles-only` builds the angle sweep alone, so a tree before #590 checks the
   same arithmetic and their cycles compare:

   ```
   py sdk/tests/fix16_rotation_sincos.py build/sdk
   ```

   How many of SGL's sine, cosine and tangent entries gamemath's rule gives (#576), from `spec/sgl/math.md` and
   `records/slPerspective.txt` against gamemath's tables, on the PC (those that differ are SGL's errors, libsgl's
   `SGL exception:` lists over the call, gen_sine.py and gen_tan.py); `--list` prints every entry that differs:

   ```
   py sdk/tests/sgl_trig_count.py
   ```

   The four gamemath fixes taken from libyaul after 6012f79 (#496), [`tests/fix16_upstream_fixes`](tests/fix16_upstream_fixes):
   `fix16_overflow_add` and `_sub` (8 and 7 pairs, overflow at each end and the results at the edges that still
   fit), `fix16_lerp8` (4 pairs at 9 weights), `fix16_high_mul` (8 pairs) and `fix16_atan2` (19 points: every octant,
   the axes, a large, a small and an odd radius), printed through `--sci-out`. `fix16_upstream_fixes.py` checks each
   against the function's contract worked out in Python: the exact 32-bit overflow and sum, a + (b - a) * t / 255
   within |b - a| / 131072 + 2, the exact high word of the product, and `math.atan2` within the bound of the
   approximation #496 left (747 units of a 65536 turn; `fix16_atan2.py` checks #735's table within a unit). Its control is the sdk before #496, a reference configured from 165f7f9b's
   `sdk/`, which fails 57 of the 78 (add 5, sub 4, lerp8 31, high_mul 5, atan2 12):

   ```
   py sdk/tests/fix16_upstream_fixes.py build/sdk
   ```

   libfiber's deinit and header (#732, #733), [`tests/fiber_deinit`](tests/fiber_deinit): two fibers take their
   stacks from the disc's own allocator, one runs and yields back, and each is deinitialized twice; the lines on
   `--sci-out` give the block each got and the pointers the free callback was handed. `fiber_deinit.py` checks that
   the first deinit hands back that block once, clears the saved stack pointer and the stack, and that the second
   frees nothing; the disc's `header_only.c` includes `fiber.h` alone, so the build is #733's check. Its control is
   the sdk at 2909b5a0: its `fiber.h` stops the build (`unknown type name 'ssize_t'`), and with that header fixed its
   `fiber.c` fails 6 of the 10 checks (the callback got the saved stack pointer's address, every time):

   ```
   py sdk/tests/fiber_deinit.py build/sdk
   ```

   The SR a fiber starts with (#767), [`tests/fiber_sr`](tests/fiber_sr): one fiber made from a 0xFF-filled
   `fiber_t` on `main`'s stack at the program's level, one from a zero-filled `fiber_t` while the program holds its
   mask at the FRT's priority, each run while the FRT's compare match interrupt ticks; the lines on `--sci-out` give
   the program's SR, the SR each entry read first, the ticks each saw and how many of R0 to R14 init left not 0.
   `fiber_sr.py` checks the entry's interrupt mask and S against the program's, T, Q and M clear (SH7604 Hardware
   Manual, 2.1.2, figure 2.2, p.16), ticks seen where the mask lets them through and none where it doesn't, and R0 to
   R14 at 0. Its control is the sdk at ae7b17d9, which fails 7 of the 11: the 0xFF-filled fiber starts at SR H'3F3,
   every interrupt masked, and the zero-filled one at mask 0 under the program's 8:

   ```
   py sdk/tests/fiber_sr.py build/sdk
   ```

   The FRT's shared TEMP register (#837), [`tests/frt_temp`](tests/frt_temp): FRC, OCRA, OCRB and ICR are reached as
   two bytes through one TEMP register (SH7604 hardware manual, 11.3, p. 304), so Janus masks interrupts around each
   pair, and a handler may read FRC whatever the program is doing with them. The watchdog's handler reads FRC every
   384 to 512 cycles while the program reads FRC and ICR and writes FRC, OCRA and OCRB 32768 times each; `frt_temp.py`
   checks that no value comes out wrong and that the control disc, the same byte accesses with no mask, gets some in
   each of the five (13, 139, 174, 181 and 158 on the native emulator). The library before the fix got 9, 119, 173,
   163 and 232. An NMI can't be masked: a handler of it that reads FRC can still break an access.
   The same project's `frt_ocrs` (#854): OCRA and OCRB share one address and TOCR's OCRS picks the one it reaches
   (11.2.7, p. 303), so `cpu_frt_oca_set` and `cpu_frt_ocb_set` mask from the select to the write. The watchdog's
   handler calls `cpu_frt_ocb_set` while the program calls `cpu_frt_oca_set` 32768 times, and no count may land in
   the other register; `frt_ocrs_old`, the two functions as they were, put 1398 there on the native emulator.

   ```
   py sdk/tests/frt_temp.py build/sdk
   ```

   Who may divide with the DIVU in an interrupt (#765), [`tests/divu_handler`](tests/divu_handler): the program
   divides with `fix16_div` and `fix16_atan2` over 1024 pairs, four rounds, while the FRT's compare match handler
   divides every 1600 cycles, in four modes: no handler, a handler that divides with C's `/` (libgcc's DIV1
   routines), one that divides with `fix16_div`, and that one again with the program holding the mask over each of
   its divisions. `divu_handler.py` checks each quotient against the exact one (64-bit integer division) and each
   angle against the function's own with no handler: right in every mode but the third, the control, which breaks
   some, as `cpu/divu.h`'s rule says (15 quotients and 10 angles on the native emulator, whose quotient read doesn't
   wait for the division yet, #591). It prints what the mask costs: 6.2 cycles a division on the native emulator,
   against the 5 of the SH7604's instruction tables:

   ```
   py sdk/tests/divu_handler.py build/sdk
   ```

   gamemath's `fix16_atan2` over the circle (#735), [`tests/fix16_atan2`](tests/fix16_atan2): 23 named points (the
   origin, the axes, fix16's corners, equal sizes, the smallest ratios), 2048 points of a walk around a square (every
   angle) and 2048 of a known generator with sizes from fix16's largest to one step, the angles printed through
   `--sci-out` with a hash of the points. `fix16_atan2.py` builds the same points and checks each angle against
   `math.atan2` within the function's stated bound, 0.797 units of a 65536 turn (the sum of its roundings,
   worked out from `gen_atan.py`'s table), and prints the cycles a call takes against an empty call. Its control is
   the sdk at 2909b5a0, whose ratio times an eighth of a turn fails 3864 of the 4119 (743 units at worst, and a
   quarter turn where x + y overflowed):

   ```
   py sdk/tests/fix16_atan2.py build/sdk
   ```

   gamemath's `rgb888_hsv_conv` (#734), [`tests/color_hsv`](tests/color_hsv): every grey, a lattice of 216 colors
   (each component at 0, 51, ... 255) and 2048 colors of a known generator, each `hsv_t` printed through
   `--sci-out` with a hash of the colors. `color_hsv.py` checks each against Python's `colorsys.rgb_to_hsv`: the
   value exactly, the saturation (255 steps) and the hue (256 steps a turn) within half a step, a grey's hue and
   saturation 0. Its control is the sdk at 2909b5a0, whose empty body left every `hsv_t` as the disc filled it:
   2520 of 2520 fail:

   ```
   py sdk/tests/color_hsv.py build/sdk
   ```

   libtga's decode (#769, #770, #775, #776, #777), [`tests/tga_cmap`](tests/tga_cmap): colour maps of 16 and 17
   colours and of 15, 16 and 24 bits, a 3x3 image and 16-bit true colour, plain and run-length encoded
   (`make_images.py`), and a 320x224 image built on the disc, past 1024 cells, everything decoded printed through
   `--sci-out`. `tga_cmap.py` checks each pixel against the image file: its colour through the decoded palette, the
   transparent colour's pixels on entry 0, nothing written past the image. Its control is the sdk at ae7b17d9, which
   fails each of the five and stops on an address error at a 16-bit word at an odd address:

   ```
   py sdk/tests/tga_cmap.py build/sdk
   ```

   libmic3d's test (#109) draws `tests/mic3d/scene.h` with libmic3d: six meshes (untextured, textured,
   Gouraud, one past the far level, one off screen, one across the screen's side), one disc for each of
   the three frames in `scene_frames`. `mic3d.py` projects the scene in floating point
   (`tests/projection.py`, by libmic3d's rules: the culls, the sort lists, the vertex order) and checks the
   command list in VDP1 VRAM: the link order, each table's fields, the vertices within one pixel and the
   inside of each untextured face in the frame; it prints which faces each cull removed, and refuses a
   scene where fix16 and float could decide differently. `--control` puts a fault in the dumped list
   (one vertex moved two pixels, two faces swapped) and the script must fail naming it:

   ```
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_f0.cue --frame-index 0
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_f1.cue --frame-index 1
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_f2.cue --frame-index 2
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_f1.cue --frame-index 1 --control vertex_moved --out build/sdk/tests/mic3d/vertex_moved
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_f1.cue --frame-index 1 --control faces_swapped --out build/sdk/tests/mic3d/faces_swapped
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_lookat.cue --frame-index 1
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_lookat_control.cue --frame-index 1
   ```

   `mic3d_lookat` has its camera from `camera_lookat` alone (#1170), and its control the position itself in the matrix's
   translation, as `camera_lookat` left it: the script must fail on that one.

   The lit discs (#110), `mic3d_light0` to `mic3d_light4`, light the same scene with libmic3d's lights
   (`light_dir_set`, `light_color_set`, `light_toggle`), one row of `scene_light_cases` each: one, two and
   three lights, then the two controls, lighting on with no light on and lighting off, where libmic3d
   must write no Gouraud table of its own. `--light-case` checks each face's table against the
   projection's (the normals turned by the world matrix, each light's reach and colour, each channel
   kept in 0..31) within one step, and a corner turned away from every light must be 0;
   `--control gouraud_wrapped` puts a wrapped channel at such a corner and the script must fail naming
   the table:

   ```
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_light0.cue --light-case 0
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_light1.cue --light-case 1
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_light2.cue --light-case 2
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_light3.cue --light-case 3
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_light4.cue --light-case 4
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_light2.cue --light-case 2 --control gouraud_wrapped --out build/sdk/tests/mic3d/gouraud_wrapped
   ```

   The near discs (#112), `mic3d_near0` to `mic3d_near6`, add a floor of three quads (untextured, Gouraud,
   textured) just under the camera, one row of `scene_near_cases` each: at three depths the near plane
   cuts its quads, and libmic3d must send what is left of each, cut by the near plane and by the guard
   planes that keep it inside the VDP1's coordinates, as quads of their own; then lit by light case 0;
   then the two controls, the floor entirely in front of the plane, which comes out as before #112, and
   entirely behind it, culled; and (#142) the floor entirely in front but moved to the side, where a
   corner close to the eye projects past -1024 and the guard planes alone cut its quad. `--near-case` checks the cut quads as every other face (`projection.py`
   cuts in floating point) and the Gouraud tables libmic3d works out for a cut Gouraud face within one
   step:

   ```
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_near0.cue --near-case 0
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_near1.cue --near-case 1
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_near2.cue --near-case 2
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_near3.cue --near-case 3
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_near4.cue --near-case 4
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_near5.cue --near-case 5
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_near6.cue --near-case 6
   ```

   The orthographic discs (#145), `mic3d_ortho0` to `mic3d_ortho4`, draw the near floor alone with the
   orthographic camera, one row of `scene_ortho_cases` each. That camera divides by nothing, so its guard
   planes are `|x|, |y| <= G / s` beside the eye's axis, not the perspective's `G / d` slopes: at three
   depths the near plane cuts the floor, and its Gouraud quad reaches past -1024, where a guard plane cuts
   it too; then the floor entirely in front with that quad past -1024, cut by the guard plane alone; then
   the control, the floor entirely in front and inside the VDP1's coordinates at a smaller scale, which
   comes out byte for byte as before #145. `--ortho-case` checks them as `--near-case` does:

   ```
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_ortho0.cue --ortho-case 0
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_ortho1.cue --ortho-case 1
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_ortho2.cue --ortho-case 2
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_ortho3.cue --ortho-case 3
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_ortho4.cue --ortho-case 4
   ```

   A corner far from the eye (#964) is cut in 64 bits, past where a distance would not fit 32. `mic3d_clip.py`
   compiles render.c's cut on the PC and holds it to the same cut in exact integers, on the floor of #964 at
   both sides of the old limit and on random faces anywhere fix16 holds, and checks that under the limit the
   corners are as before, bit for bit. It also checks that a textured face's corners stay in their places when a
   plane passes two neighbouring ones (#1134) or three (#1193). `--control`, the cut without either, must fail:

   ```
   py sdk/tests/mic3d_clip.py
   py sdk/tests/mic3d_clip.py --control
   ```

   It also checks the cut to the program's limit (`render_guard_set`, #1124), on 16,000 quads at random, at eight limits
   with the screen's own sides among them, and every quad of a small grid: the corners left, their order and their
   colours are the ones a cut in exact integers leaves, no corner is past the limit, no dot inside it is lost or added
   but on an edge, two faces cut their shared side at the same dots, and a face cut across keeps its character the way
   round it was. `--control` breaks each of
   those in render.c's text, one at a time, and each must be seen.

   `mic3d_guard` measures what the limit gives, on a road with long faces beside the camera: the disc shows the master's
   time, the VDP1's, the slave's and the commands at 1022, 255 and 160 (the screen's own side), each limit in every
   position of the order, and
   `mic3d_guard_split` the same with the slave. The still discs draw one place of three scenes with a colour a face (the
   depth cue and half-transparency; the orthographic camera, Gouraud tables, pieces and `render_fixed_xform`; the
   lights), and `mic3d_guard.py` compares them: a nearer limit may change dots only on the faces' edges, and the slave
   must draw the master's commands in the master's order.

   ```
   py sdk/tests/mic3d_guard.py build/sdk/tests/mic3d_guard
   ```

   On the native (28-12-2026) the master took 2.7 ms, 3.3 and 3.4 at the three limits, and the VDP1 20.6, 12.8 and 11.9.
   `//?` Not measured on the console: `mic3d_guard.cue` and `mic3d_guard_split.cue` need nothing pressed, and what to write
   down is their table's three rows once the pass on top is 3 or more.

   The pool discs (#144), `mic3d_pool0` and `mic3d_pool1`, light the scene as `mic3d_light2` does but
   hand `light_gst_set` a pool of the size their row of `scene_pool_cases` says: one table short of the
   seven lit faces, where libmic3d must stop on its pool's assert, naming the pool's size and how many
   tables were asked, with nothing written past the pool; then the control, a pool of exactly seven,
   which must pass as a lit disc does, with no assert on the screen. `mic3d_pool2` (#148) never calls
   `light_gst_set`: it turns lighting on with the empty pool `__light_init` leaves, and libmic3d must stop
   at its first lit face on "light_gst_set's pool: 1 Gouraud tables asked, 0 held", with none of the
   program's tables written; its control is `mic3d_pool1`, the same disc with `light_gst_set` called:

   ```
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_pool0.cue --pool-case 0
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_pool1.cue --pool-case 1
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_pool2.cue --pool-case 2
   ```

   The field of view discs (#137), `mic3d_fov0` to `mic3d_fov2`, draw the scene with the field of view
   and far level of their row of `scene_fov_cases` instead of 90 degrees: 59.77, then the two ends of
   libmic3d's clamp, 20.39 and 119.53, where the scene can't reach the far cull and the off screen cull
   respectively (the row says so and `mic3d.py` checks the projection agrees). The view distance is
   `(width / 2) / tan(fov / 2)`, 352 being these discs' width, and the near and far planes are taken from it; every other disc
   draws at 90 degrees, where it is 176, and is the control. Built with the formula before #137,
   `(SCREEN_WIDTH / 2) * tan(fov / 2)`, all three fail:

   ```
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_fov0.cue --fov-case 0
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_fov1.cue --fov-case 1
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_fov2.cue --fov-case 2
   ```

   The turn discs (#143), `mic3d_turn0` to `mic3d_turn4`, add an unlit Gouraud face whose table gives each
   corner a colour of its own (red, green, blue, white), at the place of its row of `scene_turn_cases`: corner A
   past the screen's side, past the top, past both, where libmic3d turns the face so that A is on the screen,
   and the two controls, the face whole on the screen and with only another corner off it, where it turns
   nothing. The VDP1 gives table entry N to the vertex it is handed as N (VDP1 User's Manual ST-013-R3, Table
   8.2), so a turned face takes a table of libmic3d's own, light_gst_set's, with its entries turned too.
   `--turn-case` checks, besides everything a disc checks, a region near each corner on the screen, which must
   hold that corner's colour within what the Gouraud interpolation can move it there, and the table the face's
   CMDGRDA points at, entry by entry; `--control gouraud_unturned` puts that table back in the model's order and
   the script must fail naming it. Before #143 the three turned discs failed (each colour at another corner) and
   the controls passed; with it the controls' VDP1 VRAM is byte for byte what it was:

   ```
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_turn0.cue --turn-case 0
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_turn1.cue --turn-case 1
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_turn2.cue --turn-case 2
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_turn3.cue --turn-case 3
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_turn4.cue --turn-case 4
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_turn0.cue --turn-case 0 --control gouraud_unturned --out build/sdk/tests/mic3d/gouraud_unturned
   ```

   The command discs (#312), `mic3d_cmdt0` to `mic3d_cmdt4`, draw the scene at the turn discs' frame and then
   insert with `render_cmdt_insert` a command table of the program's own: a Gouraud polygon with the turn face's
   table (red, green, blue, white), its corners on the screen as its row of `scene_cmdt_cases` gives them: corner
   A past the screen's side, past the top, past both, where `render_cmdt_insert` turns it as it turns a face, and
   the two controls, every corner on the screen and only corner D off it, where it turns nothing. A turned
   Gouraud command takes a table of light_gst_set's pool with the program's entries turned, as a turned face
   does. `--cmdt-case` checks what `--turn-case` checks, the corners' regions in the frame and the table the
   command's CMDGRDA points at, and besides: the command's whole table, byte for byte the program's but for what
   libmic3d sets (jump mode and link, the pre-clipping bit, the flips, the corners' order and, turned, CMDGRDA),
   and the program's own Gouraud table, as the program put it. Without #312's fix the three turned discs must
   fail (each colour at another corner, and CMDGRDA the program's table) and the controls pass; with it all five
   pass, the controls' VDP1 VRAM and frame byte for byte what they were without it, and `--control
   gouraud_unturned` must fail naming the table:

   ```
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_cmdt0.cue --cmdt-case 0
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_cmdt1.cue --cmdt-case 1
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_cmdt2.cue --cmdt-case 2
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_cmdt3.cue --cmdt-case 3
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_cmdt4.cue --cmdt-case 4
   py sdk/tests/mic3d/mic3d.py build/sdk/tests/mic3d/mic3d_cmdt0.cue --cmdt-case 0 --control gouraud_unturned --out build/sdk/tests/mic3d/cmdt_gouraud_unturned
   ```

   `mic3d_insert` (#335) inserts with `render_cmdt_insert` the commands of `insert.h`: normal sprites, scaled
   sprites (by two vertices and by a zoom point) and lines, which don't have four vertices, with A off the
   screen or not, the words of the vertices they don't have set to mislead a cull or a turn that reads them, and
   as the controls distorted sprites, polygons and a polyline, which are turned. `insert.py` works out from the
   VDP1 User's Manual what each draws and checks each one's whole table, that the ones off the screen are not in
   the list, that `light_gst_set`'s pool is untouched, and the frame. Built with the `render.c` before #335, the
   24 commands without four vertices fail and the five controls pass:

   ```
   py sdk/tests/mic3d/insert.py build/sdk/tests/mic3d/mic3d_insert.cue
   ```

   The points discs (#396), `mic3d_points0` to `mic3d_points3`, draw `points.h`'s mesh of six points and mark
   each point with a polygon of the program's from `render_point_xform` and another from `render_points_xform`,
   with the perspective and the orthographic camera, at 352x224 and at 320x448 in double-density interlace,
   whose dots are half as tall as wide (#111); a line goes from point 0 to a point whose screen x is past
   int16_t. `points.py` checks that every mark is on its point's vertex in the mesh's faces, within the dot
   `mic3d.py` allows (#109), and that the line's far end is held at int16_t's end, as a mesh's vertex is (#142).
   `mic3d_points_control` negates the marks' y and must fail on every mark. Built with the `render.c` before #396,
   the perspective discs fail on every mark (y mirrored about the middle row) and all four on the far end (it
   wrapped):

   ```
   py sdk/tests/mic3d/points.py build/sdk/tests/mic3d
   ```

   The face shade disc (#574), `mic3d_face_shade`, draws `face_shade.h`'s faces, each a mesh of one quad with its
   own rotation, lights and render flags: 15 lit flat (`RENDER_FLAGS_FLAT_LIGHTING`, every rotation, one to three
   lights, channels kept at 0 and at 31, a palette code and a face with no light on left as they are, three with
   lighting by vertex on too, which flat lighting turns off), 9 depth cued (`render_depth_cue_set`, from before
   the cue's near distance to past its far one, two with a Gouraud table of their own that the level replaces), 3
   both, and a floor cut by the near plane, both; since #580 also 9 lit by one light's level
   (`light_flat_rule_set`, seen from the front and from the back, whole and cut by the near plane) and 4 depth
   cued by a shift (`render_depth_cue_shift_set`, below, inside and past its levels). `face_shade.py` works out
   each face's CMDCOLR, CMDPMOD and CMDGRDA from `mic3d.h`'s arithmetic in whole numbers, as libmic3d's fix16 is,
   and checks the command list. With `--control` it runs `mic3d_face_shade_unturned` (the light not turned into
   the face's axes), `mic3d_face_shade_unclamped` (the level not kept in the tables), `mic3d_face_shade_unsided`
   (every face's front seen) and `mic3d_face_shade_unkept` (the shift's levels kept below twice their count),
   each libmic3d's `shade.c` with that one line changed: each must fail the check and give its own rule's words.
   On the native (09-12-2026) the disc passes all 40 faces and the floor's quad, and the controls fail in 9, 6, 3
   and 2 places:

   ```
   py sdk/tests/mic3d/face_shade.py build/sdk
   py sdk/tests/mic3d/face_shade.py build/sdk --control
   ```

   libmic3d leaves out a whole mesh by its bounding sphere before it transforms a point of it (#870,
   `render_cull_set`), and a mesh left out is one that would have drawn nothing: `mic3d_cull` draws 400 steps of 24
   meshes at random round the view, perspective and orthographic, under matrices that turn, scale, stretch and shear,
   each step with the cull and without it, and the two command lists must be the same. `mic3d_cull_interlace` and
   `mic3d_cull_hires` do it where the dots are half as tall or half as wide. `cull.py` reads the disc's record: the
   lists that differ (0), the meshes left out of each kind of matrix and the points transformed. The controls must have
   lists that differ: `mic3d_cull_control`, whose spheres are three quarters of their radius, and
   `mic3d_cull_unstretched`, a copy of `cull.c` that doesn't see a matrix stretch a mesh. On the native (24-12-2026),
   6,674 of 9,600 meshes left out at 352x224 and 35,112 points transformed of 115,200, no list different:

   ```
   py sdk/tests/mic3d/cull.py build/sdk/tests/mic3d/mic3d_cull.cue build/sdk/tests/mic3d/mic3d_cull_interlace.cue build/sdk/tests/mic3d/mic3d_cull_hires.cue
   py sdk/tests/mic3d/cull.py build/sdk/tests/mic3d/mic3d_cull_control.cue build/sdk/tests/mic3d/mic3d_cull_unstretched.cue --control
   ```

   A program can say what hides what (#702): `render_occluder_add` gives a flat face that hides what is behind it, and
   between `render_portal_enter` and `render_portal_leave` only what shows inside the rectangle of the screen an opening
   takes is transformed; portals go one inside another. `mic3d_hide` draws 200 steps of 40 meshes at random, behind two
   occluders square to the view or one at a slant, and through one portal or two, with both cameras, each step without
   the tests and with them, and reads both pictures from the VDP1's frame buffer: they must be the same dot for dot (a
   portal's, inside its opening). Of the meshes with a point on the eye's side of an occluder, worked out by the disc
   from their points, none may be left out. In `mic3d_hide_control` libmic3d is given occluders a quarter larger than
   they are drawn and portals a quarter smaller, and pictures of both must differ. On the native (24-12-2026), 0 of 200
   pictures different, 969 meshes left out by occluders and 1,569 by portals, 27,584 points transformed of 47,712; the
   control, 109. Outside the rectangles the portals take no dot may be drawn (#1016): 0, and 833,129 without the tests;
   the control, whose portals leave out no face, draws 330,574:

   ```
   py sdk/tests/mic3d/hide.py build/sdk/tests/mic3d/mic3d_hide.cue
   py sdk/tests/mic3d/hide.py build/sdk/tests/mic3d/mic3d_hide_control.cue --control
   ```

   A face that crosses the sides of that rectangle is drawn in the VDP1's user clipping, which was cheaper than cutting
   it (#1016). `mic3d_portal` measures it: a wall of 48 textured squares through an opening that shows 16 and crosses
   12, whole, clipped, and as squares the program already cut; and, for what the cut itself takes, 12 faces ahead and
   across the near plane, one of the four planes an opening would be. With the master alone and with the work split, the
   clipped squares must leave the same dots inside the opening as the whole ones and none outside, and so must a
   polygon of the program's in the portal, with every square left out. On the native, the master alone: whole, 1.26 ms
   of the master and 5.10 of the VDP1; clipped, 1.65 and 1.81; already cut, 1.60 of the VDP1, and the 12 cuts would
   take the master 1.39 ms more at the least. A program that enters no portal has neither the code nor the state of any
   of this (#1021):

   ```
   py sdk/tests/mic3d/portal.py build/sdk/tests/mic3d/mic3d_portal.cue
   ```

   A run of the program's commands goes at one depth, drawn in its order (#1145): `render_cmdts_take()` gives the tables
   to write and `render_cmdts_insert()` copies an array. Within a sort list what is inserted later is drawn first.
   `mic3d_runs0` to `3` draw a background, a figure and a HUD as runs with a face in the farthest sort list and one in the
   nearest: the right order, the control (the runs given in the other order), no mesh at all, with what a command costs
   each way, and in a portal:

   ```
   py sdk/tests/mic3d/runs.py build/sdk/tests/mic3d/mic3d_runs0.cue --case 0
   py sdk/tests/mic3d/runs.py build/sdk/tests/mic3d/mic3d_runs1.cue --case 1
   py sdk/tests/mic3d/runs.py build/sdk/tests/mic3d/mic3d_runs2.cue --case 2
   py sdk/tests/mic3d/runs.py build/sdk/tests/mic3d/mic3d_runs3.cue --case 3
   ```

   A model can have levels of detail (#705, `render_levels_xform`): several meshes, the finest first, each for as many
   dots across on the screen as it is told or more, with a margin on the way back to a finer one. `mic3d_level` takes a
   model of 64, 9 and 1 faces away from the camera and back, turned and twice as large, and with the orthographic
   camera; `level.py` works out from the projection which level each of the 360 frames takes, and each frame's command
   list must be the one that level's mesh gives drawn by itself. `mic3d_level_hires` does it at 640 dots, where the
   model is twice as many dots across. The control picks with no margin, and must be wrong in the frames the margin
   holds, 21. On the native (24-12-2026), no level wrong, and 8,185 points transformed where the finest mesh alone
   takes 29,160:

   ```
   py sdk/tests/mic3d/level.py build/sdk/tests/mic3d/mic3d_level.cue build/sdk/tests/mic3d/mic3d_level_hires.cue
   py sdk/tests/mic3d/level.py build/sdk/tests/mic3d/mic3d_level_control.cue --control
   ```

   A textured model can be in 16 or 256 colours instead of RGB (#704, `saturn_add_asset`'s `COLORS` and
   `COLORS_MATERIAL`; the program gives the lookup tables and the colour bank their places with `tlist_mesh_place`).
   `mic3d_texture_colors` draws one model four times, in RGB, in 16 colours, in 256 and with a material of each, a whole
   number of dots apart: `texture_colors.py` reads each face's character from the dump by its CMDPMOD and CMDCOLR, which
   must be the picture's dots, and the four must be the same in the frame. The control doesn't place the tables. On the
   native (24-12-2026) the characters take 4,096 bytes in RGB, 1,088 in 16 colours, 2,048 in 256 and 1,568 mixed, and
   the VDP1 the same time within its own spread; what it takes on a console, the disc's screen shows:

   ```
   py sdk/tests/mic3d/texture_colors.py build/sdk/tests/mic3d/mic3d_texture_colors.cue
   py sdk/tests/mic3d/texture_colors.py build/sdk/tests/mic3d/mic3d_texture_colors_control.cue --control
   ```

   A scene can have more textures than VDP1 VRAM holds (#700, `mic3d/texture_set.h`): they live in work RAM and are
   loaded while they are drawn, those that cover most of the screen first and up to so many bytes a frame, and what
   doesn't fit is drawn with a version of itself of 32 bytes. `mic3d_textures` draws a wall of 96 pictures, 768 KB where
   there are 431, from near one end of it to all of it on the screen, and then its first row forward. After each frame
   the words of every picture are read back from where its list says, and again once the next frame has loaded;
   `textures.py` checks that all of them were its own, the cap, that the loads stop, that the row that comes forward
   ends whole, and that two runs give the same pictures. The control keeps no picture of the last list, and its loads
   must go over some. On the native (24-12-2026), 60 loads of 480 KB, 53 of the 96 whole at the end, none wrong. A sweep
   ends the frame at 16 places of the field and looks at the dots drawn (#1264): none may be another picture's and none
   missing. Its own control, `mic3d_textures_order_control`, draws a load whole at once, before the DMA queue is sent.
   Choosing costs the master about 1,000 cycles for a mesh with one texture, the test of whether it is in view included:
   4.7 ms for the wall's 96 with 43 that don't fit, and 0.9 ms more than the bare `texture_cache` in the benchmark's
   texture scene, whose pictures are the same (`bench.py build/sdk --scene texture --define scenes.c:BENCH_TEX_SET=1`):

   ```
   py sdk/tests/mic3d/textures.py build/sdk/tests/mic3d/mic3d_textures.cue
   py sdk/tests/mic3d/textures.py build/sdk/tests/mic3d/mic3d_textures_control.cue --control
   py sdk/tests/mic3d/textures.py build/sdk/tests/mic3d/mic3d_textures_order_control.cue --order-control
   ```

   satasset puts a model in fewer VDP1 commands (#699, `saturn_add_asset`'s `OPTIMIZE`): triangles in pairs, flat quads
   of one plane merged. `mic3d_optimize` draws a box from its quads, a command each, over the same box from the
   triangles of a textured glTF, optimized, in four poses; `optimize.py` checks that the second takes fewer commands and
   that the two pictures are the same but for the dots of an edge. The control leaves out one face. On the native
   (24-12-2026), 74 commands and 24; the master's counts 8,148 and 3,900, the VDP1's 7,921 and 6,123:

   ```
   py sdk/tests/mic3d/optimize.py build/sdk/tests/mic3d/mic3d_optimize.cue
   py sdk/tests/mic3d/optimize.py build/sdk/tests/mic3d/mic3d_optimize_control.cue --control
   ```

   A model can carry its light in the Gouraud tables of its faces (#957): a glTF's vertex colours (`COLOR_0`, what
   Blender bakes), or a list of lamps that satasset lights it with, shadows included (`saturn_add_asset`'s `LAMPS`). The
   program copies `<name>_gourauds` to VDP1 VRAM and names the place with `gst_set`; a face cut at the edge of the screen
   takes its new tables from `light_gst_set`'s pool. `mic3d_baked` draws one room twice, lit each way, and `baked.py`
   works out the light itself and checks it on every corner of the list, in the tables and in the frame. The control
   changes the tables' colours. On the native (24-12-2026), 57 faces, 57 tables, 456 bytes: with the light and without it
   the master's counts are 3,986 and 3,984, the slave's 1,556 and 1,545, and the VDP1's 7,315 and 6,743:

   ```
   py sdk/tests/mic3d/baked.py build/sdk/tests/mic3d/mic3d_baked.cue
   py sdk/tests/mic3d/baked.py build/sdk/tests/mic3d/mic3d_baked_control.cue --control
   ```

   `OCCLUSION <distance>` darkens the lamps' ambient on each corner by how much of the model stands round it within
   that distance, in the model's units (#1247). Only the corners carry light, so a dark one fades across its whole
   face: a large face wants to be cut. A long distance on a model of thousands of faces takes minutes on the PC.

   A lamp of that list can name a group, and `lamp_group_set` gives the group a level while the program runs (#1010): it
   writes the lookup tables of the 16-colour faces the group lights, a table for each of 8 lights and each picture's table
   at most, however many the faces. `<SYMBOL>_LAMPS_<GROUP>_WORDS` is that number, and satasset prints it. A face follows
   the group that lights it the most: lamps that reach the same faces are best in one group. The program calls it between
   `vdp1_sync_wait()` and the next `vdp1_sync_render()`, when the VDP1 reads no table. `mic3d_lamps` draws a room as it was
   baked and beside it with one lamp off and another turned down; it switches the first every frame and reads each frame
   back from the frame buffer, which must be the lit room or the unlit one, whole. `lamps.py` works out every table and the
   light on every corner. The control switches the lamp by the other group's tables. On the native (24-12-2026) the lamp's
   256 words take the master 2,122 counts and the other's 80 take 687:

   ```
   py sdk/tests/mic3d/lamps.py build/sdk/tests/mic3d/mic3d_lamps.cue
   py sdk/tests/mic3d/lamps.py build/sdk/tests/mic3d/mic3d_lamps_control.cue --control
   ```

   `LIGHT_TABLES <count>` multiplies the light into the lookup tables of the 16-colour faces too (#1245), so their
   darker and brighter dots are right; `<count>` tables at most for the faces, 32 bytes each, and the groups' besides.
   `light_tables` draws a room both ways; the control makes both the same. `light_shade` is a room with `OCCLUSION`:

   ```
   py sdk/tests/light_tables/light_tables.py build/sdk/tests/light_tables/light_tables.cue
   py sdk/tests/light_tables/light_tables.py build/sdk/tests/light_tables/light_tables_control.cue   # must fail
   py sdk/tests/light_tables/light_tables.py build/sdk/tests/light_tables/light_shade.cue --look
   ```

   satasset makes a model's levels of detail from the model itself (#1015): `LEVEL_FACES 100 66 28` gives three more
   meshes of that many faces at most, over the same points, characters and tables, and `<name>_levels`, which
   `render_levels_xform` takes. A face with a picture is there with its four corners and its whole picture, on corners that
   moved, or it isn't there, so a wall of bricks has fewer and larger bricks. Each level takes its place at the size where
   it is `LEVEL_ERROR` dots off the model, 1 when not given; satasset prints the sizes, and a count the model can't get to
   fails the build, saying the fewest. `tlist_mesh_place` takes `<NAME>_LEVELS_POLYGONS` attributes. `mic3d_reduce` draws a
   cask at the three sizes where its levels change, whole above and by its level below: `reduce.py` checks that each
   shows the same materials within 2 dots and the rounding, and that each face is drawn as one of the model's. The control
   draws the last level at every size. With `--build` it asks the build for one face, which must fail. On the native
   (24-12-2026) the master's counts for the cask of 360 faces are 14,257, and for its levels of 92, 66 and 24 faces 4,382,
   3,507 and 1,978:

   ```
   py sdk/tests/mic3d/reduce.py build/sdk/tests/mic3d/mic3d_reduce.cue --build build/sdk
   py sdk/tests/mic3d/reduce.py build/sdk/tests/mic3d/mic3d_reduce_control.cue --control
   ```

   A model that is always seen from the same side (#1048) can have its faces, their order and their light worked out by the
   converter: `VIEW` names a file with the camera's distance, height and turn round the model's Y axis, each a value or a
   range, its field of view and up to three lights (`samples/walker/walk.view`; `tools/asset/mesh_view.c` says the lines), and
   `FIXED` writes for each frame the faces that show from anywhere in it, back to front and lit, in `<symbol>_fixed`.
   `render_fixed_xform` draws a still model from it and `render_frame_fixed_xform` an animated one: the points go to the
   screen and nothing is culled, sorted or lit. `mesh_fixed_camera_test` says whether the camera is in the range, and a
   debug Janus stops on its assert when it isn't. satasset says for each frame how many dots of the pictures from the
   range aren't the nearest face's: where faces cover each other in a ring no order is right. A wide range costs commands,
   because a face that shows from one end is drawn from the other too: what the lists save is the SH-2s' time, and the VDP1's
   only in a narrow one ("What a model costs", below). `mic3d_fixed` asks about 6,480 cameras, in the range and out of it,
   with the model moved and turned in the world, and `fixed.py` works the answers out again from `walk.view`; its control
   asks for a range 10 degrees on. The refused disc draws from 4 degrees past the end and must stop on the assert:

   ```
   py sdk/tests/mic3d/fixed.py build/sdk/tests/mic3d/mic3d_fixed.cue
   py sdk/tests/mic3d/fixed.py build/sdk/tests/mic3d/mic3d_fixed.cue --control
   py sdk/tests/mic3d/fixed.py build/sdk/tests/mic3d/mic3d_fixed_refused.cue --refused
   ```

   A model can be animated by its points (#1047): the same faces, and each frame's points and normals, from a file a frame
   (`FRAMES`), a glTF's animation of nodes, morph targets or bones (#1084; `ANIMATION`) or a COLLADA's of bones (#1088), in 16 bits a number or 8 (`FRAME_BITS`), with the
   normals the program reads (`FRAME_NORMALS`). `render_frame_xform` draws a frame and `render_between_xform` part of the way
   from one to another, in vectors of the program's that are free again when it returns. `mic3d_frames` draws the walker
   sample's eight files as one model and each as a still one: `frames.py` checks that in 16 bits every command is the still
   model's, word by word, but for a light one level of 32 away, and in 8 within a dot; and that half way between two frames
   each point is the middle of the two. The control compares each frame with the next file. On the native (26-12-2026), a
   frame of 288 points and as many normals takes the master 2,995 counts to work out from 16 bits and 2,814 from 8, on top
   of the 6,599 of drawing it, which a still model has too. A frame is 3,904 bytes with every normal, and 1,024 with the
   faces' alone:

   ```
   py sdk/tests/mic3d/frames.py build/sdk/tests/mic3d/mic3d_frames.cue
   py sdk/tests/mic3d/frames.py build/sdk/tests/mic3d/mic3d_frames_control.cue --control
   ```

   A light can have a place and a reach (#958, `light_mesh_init`), for the few that move: `light_mesh_update` adds up to 8
   of them to the Gouraud tables of a mesh, over its baked light or the directional lights', and `light_mesh_xform` draws
   it. It works out again only a light that moved or changed, on the meshes its sphere meets, and the program says which to
   look at, so several can take turns. `mic3d.h` says the sum, and what a mesh of each kind of colours does with it.
   `mic3d_point` lights a room, baked, of 16 colours and with lamps that change, and a ball under a sun, turned on the
   screen's edge: `point.py` works out every table again in floating point, for a light at four places and for three at
   once, and no channel may be more than a level off (0.78 at worst). With no light on, the command list must be the plain
   meshes'. The control's light is 4 units off; the refused discs ask for a light on a face of 256 colours, with
   `RENDER_FLAGS_LIGHTING` on and with the depth cue on, and must stop on the assert. On the native (24-12-2026), the
   room's 59 faces and the ball's 96, in FRT counts:

   | Lights that move | Master, the frame | Of it, `light_mesh_update` | Split: master | Split: slave |
   |---|---|---|---|---|
   | none, with `render_mesh_xform` | 7,769 | | 7,003 | 3,303 |
   | none, with `light_mesh_xform` | 7,926 | 118 | 7,154 | 3,307 |
   | 1 | 12,292 | 4,487 | 11,784 | 3,309 |
   | 3 | 22,936 | 15,110 | 22,251 | 3,301 |

   One light on one mesh, the room of 75 points and the ball of 86: 111 and 108 counts when its sphere misses the mesh's;
   117 and 146 when it hasn't moved; 885 and 1,286 when it reaches no point; 7,765 and 6,164 when it reaches them all, with
   56 and 40 tables written; and 4,001 and 3,510 when only its colour changed:

   ```
   py sdk/tests/mic3d/point.py build/sdk/tests/mic3d/mic3d_point.cue
   py sdk/tests/mic3d/point.py build/sdk/tests/mic3d/mic3d_point_control.cue --control
   py sdk/tests/mic3d/point.py build/sdk/tests/mic3d/mic3d_point_refused_palette.cue --refused
   py sdk/tests/mic3d/point.py build/sdk/tests/mic3d/mic3d_point_refused_lighting.cue --refused
   py sdk/tests/mic3d/point.py build/sdk/tests/mic3d/mic3d_point_refused_cue.cue --refused
   ```

   libmic3d's model (#586), [`tests/mic3d_model`](tests/mic3d_model), on the PC: `model_draw` draws a model given
   as points and faces, read from records where a layout says, each option against what the script works out
   from `mic3d/model_draw.h`'s arithmetic in Python's whole numbers: the points turned and moved by the matrix and
   projected by perspective (the distance whole or not) or by a shift, a face's back by its normal's z or by its
   normal times corner A, a face's depth the least, the greatest or the mean of its corners or the key before
   it, the near and far limits on its key with the near shifted for a near-clip face, and its command's words
   (the attribute's, the texture's, one light's level, the depth cue's shift), and the Gouraud tables a light and the
   points' normals give (#933): every point placed and every word of every command and table. Twenty runs of 915
   random models from a fixed seed, four of them with keys put on the limits, and one so far that a face's depths don't
   add up in 32 bits; each model is drawn again with its faces in parts and its commands in a row (#1044), which must
   give the same words. The SH-2's assembly of the points and the normals is checked against the C on the native, by
   `sgl_model.py`.
   `--controls` breaks each rule in a copy of `model_draw.c` or `mic3d/model_draw.h`: each of the 64 must differ, and its
   object must not be the original's. libsgl's models run over it (`sgl_list.py`), and `render_mesh_xform` doesn't
   use it, so the discs above are what they were:

   ```
   py sdk/tests/mic3d_model.py --cc gcc
   py sdk/tests/mic3d_model.py --cc gcc --controls
   ```

   libmic3d's models of bones (`mic3d/bones.h`, #1162), [`tests/mic3d_bones`](tests/mic3d_bones): a figure of 19 boxes and
   a ground made by the test, in a kept frame, a blended one, mirrored, wide, in part, split, linked, and in scenes with a
   near cut and slices. On the PC each command is compared with what the script works out in floating point from the
   header's text, and `--controls` breaks 16 rules, each of which must differ. `--disc` runs the disc: the SH-2's commands,
   by the assembly and with one CPU and both, must be the PC's word for word, and those of `mic3d_bones_control`, with one
   line of `bones.c` changed, must not. It prints the cycles. A loose quad and sprite (`bones_quad_build`,
   `bones_sprite_build` and their scene's forms, #1190) are compared on the PC too (`loose.c`): the same command as a
   model of one face with the same corners, over places that cross the near side, each edge of the screen and the limit of
   a corner; its control, with the place a dot away, must differ. Points projected once (`bones_points_project`) and the
   quads of four of them give a model of one bone's commands, with their culls and depths:

   ```
   py sdk/tests/mic3d_bones.py --cc gcc
   py sdk/tests/mic3d_bones.py --cc gcc --controls
   py sdk/tests/mic3d_bones.py --cc gcc --disc build/sdk/tests/mic3d_bones
   ```

   `near_texture.py` measures, with no disc, what a cut textured face can draw, since the VDP1 takes no
   texture coordinates, and (#147) the same floor drawn as pieces of its character: the right pixels, the
   distance in texels from the perspective-correct picture, the quads and the VDP1 VRAM. It fails if the 4x4
   pieces are not closer than the whole face. The choices it backs are in `docs/decisions.md`.

   ```
   py sdk/tests/mic3d/near_texture.py
   ```

   `--mode N` (#111) measures it in another display mode, a row of `scene_mode_cases`: 20, 704x448, takes about
   a minute.

   The subdivision discs (#147), `mic3d_subdivide0` to `mic3d_subdivide11`, draw `subdivide.h`'s floor, near the
   camera and past it, its textured quads whole or as pieces (`tlist_pieces_make`, `tlist_pieces_set`,
   `render_subdivide_set`), one row of `scene_subdivide_cases` each: across the near plane, past the VDP1's
   coordinates, by distance, lit, and with the orthographic camera. `subdivide.py` runs them all (or `--case N`)
   and checks the command list, the pieces' characters and the Gouraud tables as `mic3d.py` does. The character's
   colours are its texels' places, so it also measures in the frame how far each quad is from perspective: each
   one drawn as pieces must be closer than in the frame that draws it whole, and no pixel of the floor may be left
   out. A distance no quad is within must leave the VDP1 VRAM and the frame of one that never subdivides.
   `--control` swaps two pieces' characters in the dumped list and the check must fail naming one. On ef0ba5e's
   native, which doesn't have #346's DSTA, cases 1, 2, 6, 7 and 10 leave the frame empty and fail; with it all
   twelve pass:

   ```
   py sdk/tests/mic3d/subdivide.py build/sdk/tests/mic3d
   py sdk/tests/mic3d/subdivide.py build/sdk/tests/mic3d --control --out build/sdk/tests/mic3d/subdivide_control
   ```

   With `--auto` it runs the discs whose pieces libmic3d picks (#959, `mic3d/subdivide_auto.h`), `mic3d_subdivide_auto0`
   to `mic3d_subdivide_auto9`, one row of `scene_subdivide_auto_cases` each, and their split twins: a quad just under
   the limit and just over it, a copy with no room, no room for any, faces lit and behind the eye, a texture with the
   program's own pieces, and a floor so far that nothing is cut, which must leave what `RENDER_SUBDIVIDE_NEVER` does.
   The script picks the pieces and the copies' places itself, from its own projection. With `--control` its limit is a dot
   over the disc's, and the check must fail:

   ```
   py sdk/tests/mic3d/subdivide.py build/sdk/tests/mic3d --auto
   py sdk/tests/mic3d/subdivide.py build/sdk/tests/mic3d --auto --control --out build/sdk/tests/mic3d/subdivide_control
   ```

   `mic3d_room` goes down a corridor with a texture on each side three times: drawn whole, in the program's pieces and
   in libmic3d's. On the native, a frame's average: whole, 61.1 commands, 1.42 ms of the master SH-2 and 15.66 of the
   VDP1; the program's pieces, 154.2, 8.36 and 6.75; libmic3d's, 79.9, 6.22 (9.60 the worst frame) and 6.09, with 8
   copies of parts of the textures, the last of them made at step 20 of 32:

   ```
   py sdk/tests/mic3d/room.py build/sdk/tests/mic3d/mic3d_room.cue
   ```

   The mode discs (#111), `mic3d_mode0` to `mic3d_mode63`, draw the near discs' scene in every display mode the VDP2
   manual allows, one row of `scene_mode_cases` each: 320, 352, 640 and 704 dots by 224 and 240 lines on an NTSC
   console and 224, 240 and 256 on a PAL one, with no interlace and with single- and double-density interlace,
   and the exclusive monitor's four modes of 480 lines. `mic3d_mode_ortho<N>` (19 of them) draw the near floor with
   the orthographic camera, one for each screen size and shape of dot and one whose dots the exclusive monitor
   doubles. `modes.py` runs `mic3d.py --mode-case` on each (the PAL ones on the European BIOS) and prints a line a
   mode. `projection.py`'s `display_mode` works out each mode from the manuals' tables alone: the VDP1's screen, its
   centre and edges, the shape of its dots, the frame buffer and the rows its V-blank erase is sure to reach (the
   formula is checked against Table 4.5), where the clear polygon starts. In double-density interlace each line of a
   face's region is checked on its own, so each field must hold the face. With 8 bits a dot (640 and 704) the same
   faces take their colours from colour RAM. `mic3d_mode_late` sets its mode after some frames in another and must
   leave what that mode's own disc does. At 640 and 704 dots in double-density interlace the discs don't draw the
   near floor: a field's list must fit in the field, and the floor alone takes more at the console's figures (#524).
   The other modes change the frame buffers when the list is drawn. The seven `mic3d_mode_control<N>` ask for what libmic3d must refuse, and
   must stop on the assert that names it: Gouraud shading, half-transparency, an RGB character and an RGB colour
   with 8 bits a dot; the 16-bit frame buffer at 640; the exclusive monitor without the VDP1's HDTV mode; and the
   rotated frame buffer.

   A difference with its own issue is listed as `known`, by disc, and doesn't fail the mode: the native doesn't draw
   a face with an edge over 999 dots (#146, 20 discs in 18 modes). That face's region in the frame is checked apart,
   and passes by itself once the emulator draws it. The other 46 modes have none. `--control` checks the test: a mode's disc
   checked as another's must fail naming the system clip, and a frame with one field blanked must fail on every
   region's line of that field and on none of the other's. A run takes about 35 minutes; `--mode N` runs one:

   ```
   py sdk/tests/mic3d/modes.py build/sdk/tests/mic3d
   py sdk/tests/mic3d/modes.py build/sdk/tests/mic3d --control --out build/sdk/tests/mic3d/modes_control
   ```

   On a console, what the emulators can't judge, since they erase the whole frame buffer at once, is whether a row
   keeps the frame before: `mic3d_clear_rows0` to `mic3d_clear_rows23` (`clear_rows.c`) are the NTSC modes, in
   `scene_mode_cases`' order. A bar the whole height of the screen moves every frame, beside a ruler with a mark
   every 8 rows and a longer one every 32. There must be one bar from top to bottom, or in double-density
   interlace two, a step apart, one on the even lines and one on the odd ones; a row that keeps the frame before
   shows more of them, and the ruler says which row that starts at. At 352x224 (6 and 7) the clear polygon starts at
   row 175 (171 in 7) since #381, where it was 182. Whether rows 175 to 181 kept the frame before with row 182 is
   what `mic3d_clear_erase6` (below) shows. They run in the variable interval, whose erase is the V-blank's, except in double-density interlace, which takes the automatic one. The exclusive monitor's modes
   (24 to 27) need a 31 kHz monitor, so they have no such disc:

   ```
   cmake --build build/sdk --target mic3d_clear_rows6_disc
   ```

   On the console, modes 6 and 7 kept no row (08-12-2026, #381). Their clear polygon covers rows past the erase's
   reach, so the erase's own reach doesn't show there. The probe discs show it.

   `mic3d_clear_erase0`, `6`, `7` and `9` (320x224, 352x224, 352x224 with single-density interlace, and 352x240)
   call the polygon with every corner below the screen. It draws nothing, so the rows the erase doesn't reach keep
   their buffer's bars and turn white: the ruler gives the row where that starts. The manual's figures give 179,
   175, 171 (as libmic3d takes interlace) and 103.

   libmic3d's polygon has ECD and SPD on, as chapter 9 asks of a part with no character
   (`vdp1_cmdt_draw_mode_set` sets them in every command with none), and that's the polygon the console ran.
   `mic3d_clear_nospd6` draws it with both off. If its rows past the erase's reach keep the frame before, SPD 0
   leaves a polygon of colour 0 undrawn.

   The emulators can't show any of this. `clear_probe.py` only checks that each disc leaves the polygon's table as
   it says, and its control checks the plain discs as the probes, which must fail:

   ```
   py sdk/tests/mic3d/clear_probe.py build/sdk/tests/mic3d
   ```

   Before a batch of `mic3d_clear_rows<N>` discs goes to the console, `--rows` checks all 24: each must leave
   libmic3d's polygon for its mode, and its control checks each as the mode of the same lines and interlace at the
   next width, which must fail naming the corners (about 8 minutes on the native):

   ```
   py sdk/tests/mic3d/clear_probe.py build/sdk/tests/mic3d --rows
   ```

   The pieces' limit discs (#375), `mic3d_pieces_limit0` to `mic3d_pieces_limit3`, give a texture's pieces more
   columns than libmic3d draws (9 and 255 filled in by hand, 9 asked of `tlist_pieces_make`), one row of
   `subdivide.h`'s `scene_pieces_limit_cases` each, and the most it does, 8, by hand. `pieces_limit.py` checks that
   the first three stop on the assert that names `TEXTURE_PIECES_COLUMNS_MAX` before anything is drawn and that the
   last leaves the projection's list, its textured quads as 8 pieces each. Before #375 the first stopped on an
   illegal instruction exception, the second put no list, and the third's assert was another. `--control` asks each disc for
   the other's result, and each must fail naming what is missing:

   ```
   py sdk/tests/mic3d/pieces_limit.py build/sdk/tests/mic3d
   py sdk/tests/mic3d/pieces_limit.py build/sdk/tests/mic3d --control --out build/sdk/tests/mic3d/pieces_limit_control
   ```

   The command table limit's discs (#372), `mic3d_table_limit0` to `mic3d_table_limit7`, put a texture right after
   the program's command tables and insert as many commands a frame as fit, or one more, one row of
   `table_limit.h`'s `scene_limit_cases` each: Janus's own 2048 tables (2045 commands), a smaller region the
   program sets before `mic3d_init` or after it, and one past libmic3d's work area, which then stops it at 2047.
   `table_limit.py` works out the limit from the region's size and checks the texture byte for byte; where they
   fit, every command's table, the list's order and the whole frame; and one more must stop on the assert that
   names the limit. Before #372 the four rows with one more fail: no assert, and in three the texture's first 32
   bytes are the last command's. `--control` asks each row for the other's result, and each must fail naming
   what is missing:

   ```
   py sdk/tests/mic3d/table_limit.py build/sdk/tests/mic3d
   py sdk/tests/mic3d/table_limit.py build/sdk/tests/mic3d --control --out build/sdk/tests/mic3d/table_limit_control
   ```

   `gst_wait.c` (#113) holds CPU DMAC channel 0 armed with a transfer that never ends and calls
   `gst_put_wait`: on `mic3d_gst_wait0`, before any `gst_put`, it must return; on `mic3d_gst_wait1`, the
   control, after a `gst_put` from low work RAM, it must wait on that channel, and the tables must be in
   VDP1 VRAM. The back screen says which: `gst_wait.py` checks it.

   ```
   py sdk/tests/mic3d/gst_wait.py build/sdk/tests/mic3d/mic3d_gst_wait0.cue --case 0
   py sdk/tests/mic3d/gst_wait.py build/sdk/tests/mic3d/mic3d_gst_wait1.cue --case 1
   ```

   `render_meshes_xform()` (#1125) draws a list of meshes and matrices at once: with `RENDER_CPUS_SPLIT` the slave takes whole
   meshes while the master does others, and the lists come out as the master alone makes them. A mesh over 48 faces or 128
   points goes as `render_mesh_xform` does it, and so does the whole list with a setting that draws faces in pieces.
   An instance can also be a frame of an animated model or a model drawn from its fixed lists (#1156), here and in
   `render_meshes_post()`: `mic3d_instances` draws such a list both ways, with one CPU and with two, and compares it with
   the four calls' own; its control's list holds the next frame and must differ, and the refused disc must stop on the
   camera's assert:

   ```
   py sdk/tests/mic3d/instances.py build/sdk/tests/mic3d/mic3d_instances.cue
   py sdk/tests/mic3d/instances.py build/sdk/tests/mic3d/mic3d_instances_control.cue --control
   py sdk/tests/mic3d/instances.py build/sdk/tests/mic3d/mic3d_instances_refused.cue --refused
   ```

   `mic3d_many` draws 100 small meshes each way, plain, lit flat, depth cued and with a limit at the sides; its script
   compares the lists and the master's times, and two discs with a line of `batch.c` changed must draw another list:

   ```
   py sdk/tests/mic3d_many.py build/sdk/tests/mic3d_many
   ```

   `render_two_lists_set()` (#1142) keeps the frame's list in two halves of the command region, so that `render_end`
   sends one while the VDP1 draws the other, with no `vdp1_sync_wait` before it. `mic3d_lists` draws 1,006 commands and
   a lit mesh both ways; its script compares the line each drawing starts at and the frames dot by dot, and checks the
   asserts of a list past its half, of the automatic interval and of double-density interlace. Its split discs send with
   `render_list_send` and call with `render_list_call` in the VBLANK-OUT, against unlit twins that use `render_end`.
   `--control` must fail:

   ```
   py sdk/tests/mic3d_lists.py build/sdk/tests/mic3d_lists
   py sdk/tests/mic3d_lists.py build/sdk/tests/mic3d_lists --control
   ```

   `mic3d_call_mask` (#1209) calls `render_list_call` with the interrupt mask at 15 and a VBLANK-OUT pending: the handler
   runs when the mask comes down, not inside the call. Its two controls are discs of the same run and must fail.
   `mic3d_view_distance` (#1210) works out the view distance of every angle against the exact formula and places a point
   with `render_view_distance_set`; its control takes the sine table's entry below and must be out:

   ```
   py sdk/tests/mic3d_call_mask.py build/sdk/tests/mic3d_call_mask
   py sdk/tests/mic3d_view_distance.py build/sdk/tests/mic3d_view_distance
   ```

   `render_clear_end_set()` (#1177) ends the clear polygon, the one over the rows that the V blank's erase doesn't reach,
   at the row where the program's own faces start. `mic3d_clear` draws a floor and a box that crosses the erased rows,
   with the polygon whole, ended at row 200 and left out, with one list and with two; its script reads the polygon in the
   VDP1's memory and compares the pictures, which must be the same and have the box once. `--control` must fail:

   ```
   py sdk/tests/mic3d_clear.py build/sdk/tests/mic3d_clear
   py sdk/tests/mic3d_clear.py build/sdk/tests/mic3d_clear --control
   ```

   `render_sprites_xform()` (#1176) draws sprites that stand in the scene, each from a point, its sides in the scene's units
   and a command with its picture; an instance of a list of meshes can be sprites too, which the slave does in a posted one.
   `mic3d_sprites` draws 77 of them over 40 small meshes from eight places, and as a mesh with a face the size of each, which
   must leave the same boxes in the same order; it also compares the tables of `render_cmdts_depths_take()` with one
   `render_cmdts_take()` each, and `render_points_xform()` with one `render_point_xform()` each, and times them. The script
   runs its two controls as well:

   ```
   py sdk/tests/mic3d_sprites.py build/sdk/tests/mic3d_sprites
   ```

   The depth cue from a table of colours (#1141, `render_depth_cue_colors_set()` and its shift form, mic3d.h) gives each
   untextured face its row's colour at its depth's level, with no Gouraud shading, for a fog with a colour of its own.
   `mic3d_cue_colors` draws the same meshes on one CPU, split, by `render_meshes_xform()` and with a texture's pieces set;
   the script checks each face's words against mic3d.h's arithmetic and that the lists are the same, `--control` runs a
   copy of `shade.c` that gives every face the first row, which must fail, and `--costs` prints what a face costs:

   ```
   py sdk/tests/mic3d/cue_colors.py build/sdk
   py sdk/tests/mic3d/cue_colors.py build/sdk --control
   py sdk/tests/mic3d/cue_colors.py build/sdk --costs
   ```

   The faces the Gouraud cue leaves alone (#1237): `mic3d_cue_modes` draws 13 kinds of face with the cue and without
   it, and the lists are compared command by command. The control's cue takes every face:

   ```
   py sdk/tests/mic3d/cue_modes.py build/sdk
   py sdk/tests/mic3d/cue_modes.py build/sdk --control
   ```

   `render_meshes_post()` and `render_meshes_wait()` (#1140) give the whole list to the slave: the post returns at once, the
   program runs its own logic, and the wait ends the list, the same commands as on one CPU. `mic3d_many`'s last mode draws the
   same 100 meshes that way and shows what the post, the wait and `render_end` take and what the master has free between them;
   `mic3d_many_call` calls libmic3d between the two and must stop on the assert that names the call.

   A master that waits before the slave has ended takes the list's last meshes (#1158), in memory the program gives
   (`render_meshes_memory_set`). `mic3d_many`'s `take` modes wait
   after none, some and more than the slave's time of work and must leave the same list; `mic3d_many_takeshort`, which joins
   a mesh less, must draw another.

   libmic3d on both SH-2 (#115): `render_cpus_set(RENDER_CPUS_SPLIT)` splits each mesh's points (their
   transform and, lit, their colours) between the master, the first half, and the slave, the rest, while the
   faces stay on the master; the slave's half is a job of the job system (below), which it starts unless the
   program already has, so a program shares the slave with it, and `render_slave_perf_get()` is the slave's time
   for the last frame. The command list is byte for byte the master's alone. A program can split only its big meshes, setting it mesh by mesh: on the native the
   hand-off costs about the work of 9 lit points or 16 unlit ones (docs/decisions.md). Every disc `main.c`
   makes, the subdivision discs and `mic3d_insert` (#375) have a split twin (`mic3d_f0_split`, ...); `split.py` runs each pair and checks the twin leaves VDP1
   VRAM, VDP2 VRAM (but each disc's own times), CRAM and the frame byte for byte as its disc. A pair that stops on
   a crash compares the screen's first failure, its CPU and the slave's failure line and title after it (#407); its
   control takes a run's crash screen and must tell apart another first failure and the slave's failure in one
   twin only. `dual.c` draws
   `dual.h`'s four lit grids at 32 steps, each step by the master alone and split in counterbalanced order, and
   `dual.py` checks each step's two lists are the same (hashed by the disc, the last one against the dump),
   reads the times step by step and prints the hashes a console's photo of the disc's first page is compared
   with; the disc also shows them, and the times, on four pages for a console. `mic3d_dual_stale`, the control,
   builds the job system's `cpu_job.c` into the program without the slave's purge of a job's argument block, and
   since #871 a copy of libmic3d's `render.c` that splits the points alone (with the faces split as well, the
   slave's work on its faces takes the job's lines out of its cache, and the lists came out equal): on a console its two
   lists must differ, and `dual.py --stale` fails when every step's lists are equal (an emulator whose cache
   holds no data: htmlsaturn's caches instruction fetches only). On the console (28-11-2026) `mic3d_dual` gave
   lists equal in 32 of 32, the native's hashes (37700DFE, 3CFD5AAC), the split faster in 32 of 32, 17,077 us
   alone against 14,066 us split with the slave at 3,675 us (1.21). `mic3d_dual_stale` on the console gave lists
   equal in 0 of 32 (hashes 32D4AE93, 324F82F0), as a control must. Since the native's cache holds data (#116)
   it gives both discs' console hashes, built at 932bde8 (before libmic3d's #136, #137 and #142 changed the
   lists), which `--console` checks; its times for that `mic3d_dual` are 16,021 us alone, 13,360 us split and
   3,482 us the slave, 5% to 6% short of the console's (19% before #116, 10% before #227's cached access's cost;
   stores one or two instructions apart are #325's). After #136, #137 and #142 (29-11-2026) the native and the
   console both give 7AE2063A and 4B9F85C8, equal in 32 of 32, 18,246 us alone against 16,006 us split with the
   slave at 4,534 us on the console (1.13); the native charges the slave's fetches from the bus since #323, and
   the split master's remaining step is #328. Since #381 moved the clear polygon's first row, which the hashes
   include, the native gives 8495AA7A and E476C468, and so did the console on 08-12-2026 (19,368 us alone, 17,307
   split, the slave 4,610, 1.11), with `mic3d_dual_stale`'s 4F578417 and C73AA111, equal in 0 of 32, as the
   native's; `--console` checks those two pairs. Since #928 and #931 (21-12-2026) `mic3d_dual` still gives its pair, and
   `mic3d_dual_stale` another one (A6174C1A and AC6E7D26, equal in 0 of 32), which changes with the build (libmic3d's
   change without the job system's gives 98F96FEB and 79D923CA): what the slave reads stale is what its cache happened
   to keep. `//?` The console hasn't run that disc, and since #1174 the photo of `mic3d_dual` is of older lists too: both `--console` runs end 77, waiting for the console, until it has run today's discs (#1256). `mic3d_dual_costs` (#328) also times the split's hand-off on page 1:
   the master's wait for the slave, its own work, the job system's purges, the slave's start from the master's
   notification (its FRT's input capture) and render.c's purges of the slave's half timed apart;
   `dual.py --costs` prints the same, by step and as page 1 does. `mic3d_dual_costs_pad`, its control, holds the slave
   20,000 FRT ticks more in each job once the master waits for it: `dual.py --pad` checks against the costs disc
   beside it that the master's wait grew by those four pads, within 1%, and that its own work moved as its work alone
   did. Given the costs disc itself it must fail. The master's wait for a mesh's points (#871) counts in it since #1003,
   77 us a step on the native: `mic3d_dual_costs_points`, whose slave works its points out twice, is its control
   (`dual.py --points`), the wait 2273 us longer against 2297 more of the slave's and the master's own work the same:

   ```
   py sdk/tests/mic3d/split.py build/sdk
   py sdk/tests/mic3d/dual.py build/sdk/tests/mic3d/mic3d_dual.cue
   py sdk/tests/mic3d/dual.py build/sdk/tests/mic3d/mic3d_dual_stale.cue --stale
   py sdk/tests/mic3d/dual.py build/sdk/tests/mic3d/mic3d_dual.cue --console
   py sdk/tests/mic3d/dual.py build/sdk/tests/mic3d/mic3d_dual_stale.cue --stale --console
   py sdk/tests/mic3d/dual.py build/sdk/tests/mic3d/mic3d_dual_costs.cue --costs
   py sdk/tests/mic3d/dual.py build/sdk/tests/mic3d/mic3d_dual_costs_pad.cue --pad
   py sdk/tests/mic3d/dual.py build/sdk/tests/mic3d/mic3d_dual_costs_points.cue --points
   ```

   The slave cuts a face the near plane or a guard plane crosses, and works out the pieces of one drawn as pieces
   (`render_subdivide_set`), as the master does (#1014). It leaves to the master an unlit Gouraud face libmic3d turns,
   whose table comes from the master's pool, and the faces a mesh has no records left for
   (`CONFIG_MIC3D_SPLIT_RECORDS_COUNT`). Three discs draw `mic3d_dual`'s grids with nothing but one kind as far as the
   scene allows (#884): `--shared` asks that none is left and how many times faster the split is, `--deferred` prints
   how many are. On the native (24-12-2026), a frame alone and split, in us: `mic3d_dual_cut` 14,492 and 12,178 (1.19),
   `mic3d_dual_pieces` 123,714 and 83,700 (1.48), and `mic3d_dual_turned` 7,131 and 6,641 (1.07) with 33.1 faces of
   214.4 left. The lists of the two are equal in 32 of 32 steps:

   ```
   py sdk/tests/mic3d/dual.py build/sdk/tests/mic3d/mic3d_dual_cut.cue --shared 1.15
   py sdk/tests/mic3d/dual.py build/sdk/tests/mic3d/mic3d_dual_pieces.cue --shared 1.3
   py sdk/tests/mic3d/dual.py build/sdk/tests/mic3d/mic3d_dual_turned.cue --deferred
   ```

   `tests/chipcheck.py` holds what both scripts share: the `scene.h` reader, the frame check's run, the
   masked memory compare and the walk of a VDP1 command list.

   The model test (#85) converts `tests/model/house.obj` with satasset's mesh format (`saturn_add_asset
   FORMAT mesh`) and draws it with libmic3d. `model.py` reads the OBJ and its MTL itself, never satasset's
   output, projects them with `tests/projection.py` from `view.h`'s camera, and checks the command list as
   `mic3d.py` does, with the same controls:

   ```
   py sdk/tests/model/model.py build/sdk/tests/model/model_house.cue
   py sdk/tests/model/model.py build/sdk/tests/model/model_house.cue --control vertex_moved --out build/sdk/tests/model/vertex_moved
   py sdk/tests/model/model.py build/sdk/tests/model/model_house.cue --control faces_swapped --out build/sdk/tests/model/faces_swapped
   ```

   The textured disc (#140) draws `tests/model/house_textured.obj`, whose walls and sides take characters
   from `house_textured.png`, with the same program. `model.py --obj` reads it with the picture, works out
   each textured face's character, flip and turn itself, and checks the faces' CMDSRCA and CMDSIZE, the
   characters in VDP1 VRAM and a region of each textured face's colour in the frame; three more controls
   move a CMDSRCA, flip a face and change a texel:

   ```
   py sdk/tests/model/model.py build/sdk/tests/model/model_house_textured.cue --obj sdk/tests/model/house_textured.obj
   py sdk/tests/model/model.py build/sdk/tests/model/model_house_textured.cue --obj sdk/tests/model/house_textured.obj --control srca_moved --out build/sdk/tests/model/srca_moved
   py sdk/tests/model/model.py build/sdk/tests/model/model_house_textured.cue --obj sdk/tests/model/house_textured.obj --control flip_toggled --out build/sdk/tests/model/flip_toggled
   py sdk/tests/model/model.py build/sdk/tests/model/model_house_textured.cue --obj sdk/tests/model/house_textured.obj --control texel_changed --out build/sdk/tests/model/texel_changed
   ```

   The glTF disc (#141) draws `tests/model/house_tri.glb`, the house in triangles as a glTF 2.0 model
   (`house_gltf.py` writes it, and `house_tri.gltf` with `house_tri.bin`, from `house_tri.obj`), converted
   by the same mesh format. `model.py --gltf` reads it with a glTF reader of its own (the GLB container,
   the buffer views and accessors, the node's matrix), never satasset's, and checks it as the OBJ discs:

   ```
   py sdk/tests/model/model.py build/sdk/tests/model/model_house_gltf.cue --gltf sdk/tests/model/house_tri.glb
   py sdk/tests/model/model.py build/sdk/tests/model/model_house_gltf.cue --gltf sdk/tests/model/house_tri.glb --control vertex_moved --out build/sdk/tests/model/gltf_vertex_moved
   ```

   A change that should move no picture is checked by running the same discs on the builds before and after it
   (#743): [`tests/compare_builds.py`](tests/compare_builds.py) runs every disc of a list on build A twice and on
   build B once, and says which discs' frame and dump differ between the builds. A's second run is the control: a
   disc whose two runs on the same build differ is reported as not repeatable, not judged. The list is
   [`tests/compare_builds.txt`](tests/compare_builds.txt) unless `--discs` names another: every sample and the
   tests that set TV modes or commit VDP2 registers from paths of their own. It needs two build folders, so it is
   not part of the check above:

   ```
   py -3.14t -u sdk/tests/compare_builds.py <build A> <build B> --threads 12
   ```

   With `--emulator-b` in place of build B it runs the same discs on two builds of the emulator (#766), A's repeat the
   control as before:

   ```
   py -3.14t -u sdk/tests/compare_builds.py <build A> --emulator <headless A> --emulator-b <headless B> --threads 12
   ```

   The host tools' stamp (#736) and janus's `--version` (#737) have their tests in
   [`../tools/README.md`](../tools/README.md).

## Installing, and a project of your own

After the build, Janus installs into a folder, and projects outside this repository build against it.
The toolchain's own folder is the one to use: libyaul installs itself there too, and Janus's toolchain
file then finds the GCC beside it with nothing to set (elsewhere, `SATURN_TOOLCHAIN` says where it is).
An install takes what the build made, so it fails, saying what to build, when the configuration asked of it
wasn't built whole (#816, #829): with a generator of several configurations, build the one you install
(`--config`).

```
cmake --install build/sdk --prefix <folder>
cmake --install build/tools --config Release --prefix <folder>
<folder>/bin/janus new mygame
cd mygame
cmake --preset saturn
cmake --build --preset saturn
```

The disc is `mygame/build/saturn/mygame.cue`, and `saturn-debug` is the debug build. `janus new` copies
[`template/`](template/) with hello's `main.c`: a `CMakeLists.txt` that calls `find_package(Janus)`, the
`CMakePresets.json` that says what the project is, and a `CMakeUserPresets.json` that says where this
machine's Janus is (git ignores it). `STRUCTURE.md` (#921), its title the project's, is the game's structure to fill
in before the code that loads: its scenes, its disc in reading order, its memory with no cartridge, the cartridge as a
cache, its rules, where it stands and the order of the work; the skill below says when and how it is written.

`janus new mygame --2d` makes a 2D game's project (#20): the same files with [`template-2d/`](template-2d/)'s over them,
a `main.c` on libgame2d that shows a sprite and moves it with the pad, its `player.png`, which the build converts
(`saturn_add_asset`), and its own expected frame.

The project carries its check (#658): `check/expected.json` and `check/expected.png`, hello's frame after 1380
frames (the program leaves the BIOS near frame 855). `janus check` runs the built disc in the headless and compares
the last frame with it, with the same code `tests/framecheck.py` judges with (`janus framecheck`,
[`../tools/frame/framecheck.c`](../tools/frame/framecheck.c)): PASS, or FAIL with `build/check/frame.png`, the
frame it got, and `build/check/diff.png`, where it differs (in magenta), and the count of differing pixels. When the
program changes, look at `build/check/frame.png` and `janus check --accept` makes it the expected frame. A project
whose `expected.json` names a png that isn't there yet (its first check) still runs: it writes `build/check/frame.png`
and fails with "no expected frame yet: look at ... and --accept", and `--accept` takes that frame (#860).

A picture that moves every frame says `"from": "program"` in its `expected.json`: `frames` counts then from the frame
the program starts in, not from power on, so the check holds when the emulator's drive or the program's size move the
boot (#1017; EMBER TIDE's title is one). `janus check` and `framecheck.py` find that frame in the headless's `--trace`,
a run more that ends before the program's picture: the first frame the master ends in the program, after the IP.BIN's
wait for it. Without the key, or with `"power on"`, nothing changes.

Where the headless and the BIOS are goes in an `emulator.ini` beside the project's `CMakeLists.txt` (git ignores it), with
`tests/emulator.example.ini`'s sections, paths relative to the file; `--config` or `JANUS_EMULATOR_INI` name another,
and the install's `share/janus/emulator.ini` is the last one looked for. With no `[emulator] native` the headless is
`bin/chevoz_headless` beside janus, where the package is to put it (#657).

```
cd mygame
<folder>/bin/janus check
<folder>/bin/janus check --accept
```

`janus run` runs the disc with the same `emulator.ini` (#45): plain, for 1200 frames, its last frame in
`build/run/frame.png`, with `--input <file.json>` pressing the pad's buttons at given frames (the headless's own file:
`[{"frame": 1300, "set": {"peripheral1": "pad", "pad1a": 191, "pad1b": 255}}]` holds left from frame 1300), and `--backup-keep`, the backup memory images loaded and never written; `--gdb <port>` holds it before its first frame for gdb (the headless's stub, #688; port 0
lets the system pick one and the headless says which on stderr, `GDB: listening on 127.0.0.1:<port>`); `--mcp`
serves the headless's MCP tools (#447) on stdin and stdout, and with `--port` a console's (#900, "A PC on the serial line"); `--window` opens the disc in `chevoz`, the emulator with a
window, with the same BIOS, until the window is closed (#739): the package's `bin/chevoz` beside janus, or the one
`[emulator] window` names. `--preset` picks the build folder whose disc it runs (`saturn` by default), `--disc` a disc
of your own.

```
<folder>/bin/janus run --preset saturn-debug
<folder>/bin/janus run --preset saturn-debug --gdb 2345
sh2eb-elf-gdb -ex "target remote 127.0.0.1:2345" build/saturn-debug/mygame.elf
```

The project opens in VS Code as it is (#45). `.vscode/tasks.json` builds the `saturn-debug` preset (Terminal >
Run Build Task) and runs its disc (`Janus: run in the emulator`); `.vscode/launch.json` is F5: it builds, starts
`janus run --gdb`, connects sh2eb-elf-gdb with the C/C++ extension's debug adapter and stops at `main`, so a
breakpoint in the C source stops there. clangd reads the project as the build compiles it (`.clangd`, below), but
its hover on a macro shows only the definition, never its comment, and every register is a macro: Janus's own
extension gives that hover, so one on a VDP2 register (`TVMD`, `VDP2(TVSTAT)`) shows its name, address and bits from
Janus's `vdp2/map.h`. It is installed once from the Janus folder:

```
code --install-extension <folder>/share/janus/vscode/janus.vsix
```

The extensions are in `.vscode/extensions.json`; where janus, the toolchain and cmake are, and gdb's port, in
`.vscode/settings.json`, which `janus new` writes and git ignores. `.mcp.json` gives Claude Code, opened in the
project, the headless's tools through `janus run --mcp` (git ignores it too: it names this machine's Janus).
Beside it, `.claude/skills/janus/` is the SDK's knowledge for an agent (#52), a Claude Code project skill that any
agent can read as Markdown: how to build, run and check the disc, how to debug through those tools (addresses from the
toolchain, breakpoints and watchpoints, a worked session), the layers and when to use each, each chip and the header
that drives it with its manual's pages, the known traps and the measurement method, porting, how a game starts and
loads as a commercial one does (`reference/game-structure.md`, #910: the boot, loading screens, the disc's layout and
the numbers to measure; and the game's `STRUCTURE.md` written first and read before any work, #921), and what to do when something is missing (an issue draft, `propose_issue` or
`proposals/<name>.md`, never a silent workaround). It names no machine path, so a project keeps it in git.
`janus-version.txt`, in git too, names the version the project is built with, and `janus migrate` moves it to another (#43,
[the updater](../tools/README.md#the-updater)).
`reference/api/` holds a digest of each library's header, one line a call, drafted from the headers. Its check, which
needs nothing built, and its control (each broken case must fail):

```
py sdk/tests/skill_check.py
py sdk/tests/skill_check.py --control
```

`new_project.py` and `janus_check.py` (and so the package's `clean_check.py`, with or without a BIOS) compare the new
project's `.claude/` with this repository's `template/.claude/`, and its `STRUCTURE.md` with `template/STRUCTURE.md.in`
(the title aside), so an install or a package that leaves either out fails. What `reference/models.md` says of models is
held against the tools too (#1051): each option of `satasset mesh`, word and function of the build, key of the costs' file and name
of the program that it names, so one that is renamed fails until the page says the new one.
The check runs the same commands the JSON files give, as VS Code would, without VS Code: the build task, the run
task against `check/expected.png`, the debug server and gdb stopping at `main` and at a line of `main.c`, the MCP
server's `tools/list`, and the extension's hover on two registers (its code run with node; NODE names one not on PATH):

```
python3 sdk/tests/vscode_template.py <folder> <emulator.ini>
```

```cmake
find_package(Janus 0.1 REQUIRED)
saturn_add_disc(mygame
	SOURCES main.c
	IP_TITLE "MY GAME"
)
```

A game whose disc can't ship whole (a port of an arcade game carries none of the ROM's data) ships a disc maker, a
program of the PC that finishes the disc on the player's computer from the player's own files (#918). The files the
maker writes are `FILES` named again in `PLAYER_FILES`, and the target `<name>_kit` builds `<name>.kit` beside the
disc with none of them there: `cd/`, the disc folder without them, `IP.BIN` in it; `audio/`, the audio tracks'
sources; and `image.txt`, what else the image step takes (`ISO9660_FULL_NAMES`, the player's files, the tracks;
`satdisc_iso.h` says its lines) and every file of the kit with its size and CRC-32. The maker, its packager and
`satdisc_kit_image()` check them and name one that is missing or cut; they refuse a kit of an older Janus, which has no
list: build it again (#1103). No ROM set is needed to build it, so a CI job or a release builds it.

```cmake
saturn_add_disc(mygame
	SOURCES main.c
	FILES data/LEVELS.DAT "${CMAKE_CURRENT_BINARY_DIR}/rom/SPRITES.BIN"
	PLAYER_FILES SPRITES.BIN
)
```

```
cmake --build --preset saturn --target mygame_kit
```

`PLAYER_FILES` names files of `FILES` or of `COMPRESSED`, which the maker packs as the build does, and `PLAYER_TRACKS` names
tracks of `AUDIO_TRACKS`, by their file's name or their number on the disc: the kit holds none of them (#1101).

**The maker is in Janus** ([`../tools/maker`](../tools/maker/README.md), installed in `share/janus/maker`, #1099): the
window, the ROM looked for and checked, in a .zip or not, the files written several at a time, the image, and the disc put
in its folder only when it is whole. A game gives a declaration and the function that turns the ROM into the disc's
files, and `disc_maker_add` builds the program; `saturn_player_files` writes the same files in the Saturn's build.
Work the files share, several programs at a time, is `disc_maker_run()`'s, from the declaration's `prepare` (#1102).
[`samples/player_disc`](samples/player_disc/README.md) is a whole one, and `tests/player_disc.py --janus <folder>` checks
that its maker's disc is the build's, byte for byte.

A maker of your own compiles the image step in. The install's `share/janus/disc` holds `satdisc_iso.c` and `satdisc_iso.h`
(MIT, [`../tools/disc`](../tools/disc) in this repository), and `find_package(Janus COMPONENTS disc)`, in a project
built with the PC's own compiler (MSVC, GCC or Clang; no Saturn toolchain), names that folder `SATURN_DISC_SOURCES`:

```cmake
find_package(Janus REQUIRED COMPONENTS disc)
add_executable(mygame_maker maker.c "${SATURN_DISC_SOURCES}/satdisc_iso.c")
target_include_directories(mygame_maker PRIVATE "${SATURN_DISC_SOURCES}")
```

The maker writes the player's files into the kit's `cd/`, or into a copy of it, and calls
`satdisc_kit_image(kit, cd_dir, date, out, "mygame", error, sizeof error)` (`cd_dir` NULL for the kit's own `cd/`):
it writes `out/mygame.iso`, the audio tracks `out/mygame-01.bin` on and `out/mygame.cue`, the files `mygame_disc`
writes, byte for byte when both are dated the same (`satdisc_iso_date` gives `SOURCE_DATE_EPOCH`, or the fallback
the maker passes). It refuses a kit whose player's file isn't there, naming it, and a kit line its sources don't
know, so a newer Janus's kit isn't made into another image. `satdisc_track_file` and `satdisc_cue_file` are satdisc's
`track` and `cue` commands, for a maker that puts the image together its own way. The check,
[`tests/disc_kit`](tests/disc_kit), builds against an installed Janus a disc with two player's files, full names, a
folder, a packed file and two audio tracks; then its kit with the player's files absent, and the maker from the
installed sources. The maker's image, tracks and cue must be the build's byte for byte; its controls, the kit without
one of the files and with one byte of one changed, must fail:

```
python3 sdk/tests/disc_kit.py --janus <folder>
python3 sdk/tests/disc_kit.py --janus <folder> --control missing
python3 sdk/tests/disc_kit.py --janus <folder> --control changed
```

A disc can have hundreds of files in its root: [`tests/disc_many.py`](tests/disc_many.py) builds one of 400, and its kit,
from a folder with a long path (`python3 sdk/tests/disc_many.py --janus <folder>`).

A 2D game's logic builds with the PC's compiler too and plays there with no window, the buttons from a text file:
`find_package(Janus COMPONENTS host)` and `saturn_add_host` ([`host/README.md`](host/README.md), #27). It is for
iterating on the logic, not for judging it. Its check compares gamemath and EMBER TIDE's variables with the Saturn's.
Its gamemath lines also count the answers of `fix16_lerp`, `fix16_lerp8` and `fix16_round_int32_to` that aren't the exact
one, and any such answer fails it:

```
python3 sdk/tests/host.py --host-tools build/tools
python3 sdk/tests/host.py --host-tools build/tools --sdk build/sdk --control
```

Janus's optional libraries (libtga, libbcl, libmic3d, libfiber, libmenu: libyaul's own; liblayer2d, the 2D
layer, libcodec, the sound decoder, libmeter, the performance meter, libtask, a frame's task list, and libnet, sockets and the link cable, ours; each built from its own `build-files.mk`) go in by name,
`LIBRARIES tga` in `saturn_add_disc`, and `janus add <library>` writes them there. libtga, libfiber and libmenu have their guides in their own folders
([`janus/libtga`](janus/libtga/README.md), [`janus/libfiber`](janus/libfiber/README.md),
[`janus/libmenu`](janus/libmenu/README.md)), each with its sample:

```
cd mygame
<folder>/bin/janus add tga
```

liblayer2d is the middle layer a program draws its sprites and planes with (#15): sprites and shapes as
a VDP1 list, their VRAM and types over the planes, scroll and rotation planes with their banks and cycle
patterns worked out, per-line effects, fades, windows and text, in every display mode; its tests are
listed above. libsgl, the SGL face (#18), stands beside it on Janus's raw VDP1 and VDP2 rather than on its
setters: SGL hands its own copy of the VDP2's registers over whole at each V-blank-in after `slSynch`, so a
program sets those registers through one face or the other ([`janus/libsgl/README.md`](janus/libsgl/README.md)).
What the layer lacks against the hardware has its issue: the MSB shadow (#307), the gradation
calculation (#308) and colour RAM mode 2 (#309).

libgame2d is the high-level layer (#46): one call draws a thing, and its names are camelCase (`drawRectangle`,
`drawSprite`, `playSound`, `isButtonDown`). Each draw call adds to the frame's VDP1 list, and `endFrame` shows it.
It also has a camera, animations, tile maps, collisions, scenes, input by actions and music. It is built on
liblayer2d, so a game can add that layer's shapes and sprites to the same frame. Every function says in its header
what it does, which chip it touches, what it costs and what happens past its limits
([`janus/libgame2d/game2d.h`](janus/libgame2d/game2d.h)). The primitives sample draws all of it, and the Pong sample is
a whole game. A program takes it with `LIBRARIES game2d`, which brings liblayer2d in, and one that plays sounds
also needs `saturn_add_sound_driver`:

```c
#include <game2d.h>

void
main(void)
{
	initGame();
	while (true) {
		clearBackground(COLOR_BLACK);
		drawRectangle(10, 10, 100, 50, isButtonDown(BUTTON_A) ? COLOR_GREEN : COLOR_RED);
		drawText("PRESS A", 100, 200, COLOR_WHITE);
		endFrame();
	}
}
```

A program includes `<janus.h>`. `saturn_add_disc` does what libjanus's make files do: it compiles
with libjanus's flags and specs, links with its crt0 and linker script, makes the IP.BIN from its
`ip.sx`, and writes the `.iso` and `.cue`. Its other arguments (`IP_VERSION`, `IP_AREAS`,
`FILES`...) are in [`cmake/saturn.cmake`](cmake/saturn.cmake). `IP_PRODUCT_ID` is the disc's product
ID, 1 to 10 printable ASCII characters (anything else stops the build); without it a disc carries `JANUS`,
which no game uses, so an emulator that picks a cartridge by the product ID, as the native does, leaves the
slot empty (#167). Options a program adds with
`target_compile_options` after `saturn_add_disc` come after libjanus's on its compile line, so its own
`-O` is the one in effect; a program that sets none is built with libjanus's Release flags (`-O2`), or
Debug's (`-Og`). A C++ program (`.cpp`, `.cxx`, `.cc` or `.C` sources) is linked with gcc, as
libjanus's make files link it, and gets libstdc++ through `janus-main-c++.specs` (below).

In C++ `fix16_t` and `angle_t` are classes of one `int32_t` and one `int16_t`, which the SH-2 passes to the C
libraries as those integers, and the constants are written as in C (#1151): `FIX16(1.5)`,
`FIX16_VEC3_INITIALIZER(0.0, 1.0, 0.0)`, `DEG2ANGLE(90.0)`, or `1.5_fp` and `90.0_deg`. A `fix16_t` of an integer's
bits is `fix16_raw_from(bits)`, and its bits `fix16_raw_to(value)`. `DEG2ANGLE` of a half turn or more is the
angle's 16 bits in C++ (`DEG2ANGLE(270.0)` is -90 degrees), and 32767 in C (#1159). A member left out of a designated
initializer, or given out of order, is C++'s to refuse: `camera_t`'s are `target`, `up`, `position`.
[`tests/headers_cxx`](tests/headers_cxx) compiles every public header alone in C++14 and C++17 in every build of
the SDK, and [`tests/mic3d_cxx`](tests/mic3d_cxx) draws one scene from C and from C++, whose VDP1 VRAM its script
compares:

```
py sdk/tests/mic3d_cxx.py build/sdk/tests/mic3d_cxx
```
`saturn_add_asset(<program> <file.png> FORMAT rgb555)`
converts a PNG with satasset into a `<name>.h` the program includes, and converts it again whenever the
PNG changes. `FORMAT pal4` and `FORMAT pal8` give a 16- or 256-colour bank instead: the pixels' indices
and the palette words to copy into colour RAM, index 0 the transparent code (the palette sample shows both
as VDP2 cells). `FORMAT tile4` and `FORMAT tile8` cut the PNG into a tile set of 8x8 tiles (or 16x16 with
`CELL 16`), each kept once and, unless `NO_FLIP`, once for its flips too, and give the map as two-word
pattern names; `MAPS trees trees.png` adds another picture's map over the same set, a tile that both have kept once (#1077,
libgame2d's `TILE_MAP_ASSET_NAMED`); `FORMAT sprite4`, `sprite8` and `sprite16` cut a sheet into `FRAME <w>x<h>` VDP1 characters,
each padded to the 8-dot width step and to 20H bytes, where a VDP1 character starts, with its bank or lookup table (the tiles sample shows both; the
formats are in `docs/decisions.md`). `FORMAT pcm` takes a mono 8- or 16-bit WAV of 44.1 kHz or less and
gives its samples as the SCSP reads them, with the OCT and FNS that play them at their rate; the program
copies them into sound RAM (the pcm sample). `RATE auto` writes them at the lowest rate that keeps them, a half or a
quarter of the WAV's when what is lost is under `LOSS` (-34 dB), and cuts the silent end, with their pitch as it was
(#974, `tools/README.md`). `FORMAT font` takes a sheet of 8x8 or 8x16 glyphs (`GLYPH
8x16`) and the UTF-8 file of its characters (`CHARS font.txt`), and gives the glyphs, their bank, the code points
with each one's glyph and, with `WIDTHS`, each glyph's width; `FORMAT strings` takes the first language's PO file
and the others (`LANGUAGES es.po`), each msgid a string's name, with the font's `CHARS`, and gives one table of
UTF-8 strings, a string with a character the font lacks failing the build (#38). liblayer2d's `text.h` draws
them, as VDP1 sprites or VDP2 cells, and `smpc_smem_language_get` with `<name>_console` picks the console's
language. A Japanese game's font takes the characters its strings use from `saturn_string_characters(<variable> ja.po)`,
in UTF-8 or Shift-JIS, and is drawn from a cache of its glyphs: libgame2d's `loadFontCache`, or liblayer2d's
`text_cache.h` (#696, #1009, the japanese sample); on a scroll screen, `text_plane.h` (#1008) keeps the glyphs a page
shows in VDP2 VRAM.
A map or a sprite can be the editor's own file (#691, the editors sample): a Tiled map (`.tmj`, `.tmx`), an LDtk project
(`.ldtk`) or an Aseprite sprite (`.ase`, `.aseprite`) goes to the same picture formats as a PNG, one layer of it with
`LAYER` and one level with `LEVEL`, and has tables besides: `FORMAT objects` (positions, types, shapes and custom
properties), `grid` (an LDtk IntGrid or a Tiled layer's tile numbers, for collision) and `animation` (Aseprite's tags as
libgame2d's `Animation`, each frame as long as the file says). A tile or a frame past a limit of the hardware fails the
build and is named. Inside the repository, the samples
call it with no `find_package`: `sdk/CMakeLists.txt` has already included it.

An asset linked this way is read at boot with the program and stays in high work RAM. `saturn_asset_file` converts it
into a file of the disc instead (#913), for what a level or a mode loads when it needs it:

```cmake
saturn_asset_file(_logo art/logo.png FORMAT pal8 NAME LOGO.PAL)
saturn_asset_file(_town art/town.png FORMAT tile4 NAME TOWN.TIL)
saturn_add_disc(mygame
	SOURCES main.c
	FILES ${_logo}
	COMPRESSED ${_town}
	LIBRARIES bcl
)
```

It takes every format of `saturn_add_asset` but `strings` and `qoa` (`saturn_qoa_file`), with its words, or `USE effect`;
the symbol is the source's name, or `SYMBOL`. The file holds the arrays the C would, one after another, each on 4 bytes
and in the SH-2's own bytes: the pixels first, then the map and the palette. The program of a disc that has the file
includes `logo.h`, with the sizes and counts it has when linked, each array's place in the file (`LOGO_DATA_OFFSET`,
`LOGO_DATA_SIZE`, `LOGO_PALETTE_OFFSET`, `LOGO_PALETTE_SIZE`), `LOGO_FILE_SIZE`, and for each array a function of its name
that gives it from where the file was read:

```c
#include "logo.h"

uint8_t *file = malloc(LOGO_FILE_SIZE);
cdfs_path_entry_t entry;
if (cdfs_path_find("LOGO.PAL", &entry) == 0 && cd_block_sectors_read(entry.starting_fad, file, LOGO_FILE_SIZE) == 0) {
	memcpy((void *)VDP2_VRAM_ADDR(0, 0), logo(file), LOGO_DATA_SIZE);
	memcpy((void *)VDP2_CRAM_ADDR(0), logo_palette(file), LOGO_PALETTE_SIZE);
}
```

`cd_read_start()` takes a range of the file's bytes, so it can also put one array straight where it goes. A file in
`COMPRESSED` is read whole with `fs_load()`. A mesh's arrays are `polygon_t`, `attribute_t` and the rest, its characters the
last, so they can go straight to VDP1 VRAM; `mesh_t mesh = crate(file);` builds the mesh over the file, which stays where
it is while it is drawn. A song isn't measured against the program's sound driver at build time, as the linked one is:
`scsp_sound_song_load()` refuses one that doesn't fit. The check, [`tests/asset_disc`](tests/asset_disc), converts 14
sources both ways, one of each format, two of them packed, and compares on the native each array read from the disc with
the linked one; its control changes a byte of each after the read, and every comparison must fail:

```
py sdk/tests/asset_disc.py build/sdk
```

A program can bring its own specs and linker script, as a make program's `SH_SPECS` does, and stop at its
binary, as `build.post.bin.mk` does: `saturn_add_program` takes the same `SOURCES`, `LIBRARIES` and
`BUILTIN_ASSETS` and writes `<name>.elf`, `.map` and `.bin`, with no IP.BIN and no disc. `SPECS` replaces
`janus.specs` and `janus-main.specs` (and libjanus's flags with them), and `LINKER_SCRIPT` is the script
those specs name, or, with no `SPECS`, the one in place of Janus's; both work in `saturn_add_disc` too.
Since #48 a program's own specs and script need what Janus's give a program (#188):

- **The libraries**, picolibc with libjanus: `--start-group -ljanus -lc -lm -lgcc --end-group`, as
  `janus-main.specs`' `*lib:` has it, in the specs' `*lib:` (or a script's `GROUP`).
- **GCC's start files** around Janus's: `janus-crt0 crti crtbegin init` first and `crtend crtn` last, as
  `janus-main.specs`' `*startfile:` and `*endfile:` have them (`init` calls `_init` and `_fini`, which `crti`
  gives). `crti`'s `_init` makes ld build a GOT: the script places it with its data, `INCLUDE
  ldscripts/janus-got.x` inside the output section that holds `.data`, after its input sections, as `janus.x`
  does, or ld places it as an orphan where its memory region starts (#206).
- **exit's atexit functions**: `INCLUDE ldscripts/janus-exit.x` inside an output section that loads with the
  program (`janus.x`'s `.rodata`), which keeps picolibc's `.fini_array_onexit` between `___fini_array_start` and
  `___fini_array_end`, the array `exit` walks (#206). Without it the program links and says nothing, and `exit`
  runs no atexit function, `_fini` among them, so no global destructor either: `--gc-sections` drops the entry.
- **The unwinder's tables**, for libstdc++'s `std::string`, whose members catch and rethrow inside, and a
  program built with `-fexceptions` (#193): `INCLUDE ldscripts/janus-eh.x` at `SECTIONS` level after the
  read-only data, which places `.eh_frame` (kept) and `.gcc_except_table` (#206).
- **The thread-local layout**, from two fragments in `ldscripts/`, as `janus.x` takes it: `INCLUDE
  ldscripts/janus-tls.x` after the data and before the output section that holds `.bss` (picolibc's template,
  `.tdata` and `.tbss`, and its symbols), and `INCLUDE ldscripts/janus-tls-blocks.x` inside that section, after
  its input sections (each CPU's block, which `__sys_init` and the slave's start fill). The template goes at
  the location counter and loads where it runs; a script whose program loads elsewhere than it runs (its
  sections have `AT`) sets `___janus_tdata_load` to where the template loads before the INCLUDE. The script's
  `.bss` goes at an explicit address after the template, `ADDR (.tdata) + SIZEOF (.tdata)`, as `janus.x`'s
  does: one with no address is placed by ld without counting `.tdata`, and can land on the template (#220). Without the fragments
  the link fails, ld naming `___master_tls`, `___slave_tls` and `___tdata_source`.
- **The stacks**, four symbols that `saturn_add_disc` and, since #1138, `saturn_add_program` give the link, with the same
  `IP_*_STACK_*` keywords and defaults; a program that isn't built with them gives itself one `--defsym` each (#235): each SH-2's top, `___master_stack` and `___slave_stack`, and each one's end, `___master_stack_end` and
  `___slave_stack_end`, its lowest address, which the stack guard watches ("The stacks and their guard"). Tops and
  sizes are multiples of 256 and a size at least 512, as both functions check. The defaults, as a program
  gives them; in `target_link_options` after `saturn_add_program` its own still win:
  `-Wl,--defsym=___master_stack=0x06004000 -Wl,--defsym=___master_stack_end=0x06001E00
  -Wl,--defsym=___slave_stack=0x06001E00 -Wl,--defsym=___slave_stack_end=0x06000E00`. Without them the link
  fails, ld naming them (`janus.x`'s low work RAM checks read all four, `cpu_ubc.c` the two ends). A program with
  a script and specs of its own that links nothing of libjanus that reads them gives none: libyaul-gdbstub, which
  runs on the stack of the program that loads it, has its own `__assert_func`, because libjanus's reports to the
  screen and brings `cpu_dual.c` (#321).

`tests/examples.py` ports libyaul-examples' netlink-template and overlay this way.
[`tests/cxx_runtime.py`](tests/cxx_runtime.py) links its C++ program with a script of its own too, `janus.x`'s
text with its fragments, which must write what `janus.x`'s program writes (its destructors run from `_fini` at
`exit`, its nothrow `new` catches), and the same script without `janus-exit.x`, its control, whose master must stop
after `main returns` (#206).
The check, [`tests/program_specs.py`](tests/program_specs.py), reads each map against its script, the
thread-local blocks of a script of the program's own inside its `.bss`, and links a control without the two
INCLUDEs, which must fail naming those symbols. With `--gdbstub` it also builds the gdb stub for the console (#91),
the `janus` branch of [libyaul-gdbstub](https://github.com/cheviman/libyaul-gdbstub/tree/janus), with the branch's own
`CMakeLists.txt`: `gdbstub.bin`, about 4 KB, must start with its script's version and fit, with its `.bss`, in the
8 KB of its `gdbstub.x` (#321). `--gdbstub-control` links it without its own `__assert_func`, which must fail naming
the four stack symbols:

```
python3 sdk/tests/program_specs.py <installed Janus> --gdbstub <libyaul-gdbstub> --gdbstub-control
```

A program ported from libyaul reads a digital pad as it did, with one difference by decision (#36): `held` is a
level in Janus, the buttons down in this read and in the one before, where libyaul's was the press's first read
(`diff & pressed`). A program that acts once a press reads the edge, as [`samples/files`](samples/files) does:
`pad.pressed.button.a && !pad.previous.pressed.button.a`. `tests/examples.py` rewrites libyaul-examples' 33 reads
of `held`, in 12 examples, that way, and lists each after its table by file and upstream line; a read of `held` it
doesn't rewrite fails the check, since it builds and keeps Janus's level (#438):

```
py sdk/tests/examples.py <installed Janus> <work folder> --examples <libyaul-examples> --only cd-block
```

Without `--only` it builds every one of them, down to its disc, or says why not: an example that fails is an issue's,
named in the table, or fails the check (#88). `--examples` takes a checkout of
[libyaul-examples](https://github.com/yaul-org/libyaul-examples), its branch `develop`, which isn't in this repository.
Janus is installed as [Installing](#installing-and-a-project-of-your-own) says, and nothing here needs a shell.

The files a ported program puts on its disc keep their names (#495): `rebrand.py` copies the `cd/` folder beside a
program's Makefile as it is, and leaves "yaul" in the string literals that name its files, since scsp-adpcm's
`yaul_p10.adp` renamed `janus_p10.adp` no longer fits ISO 9660 level 1 and collides with `janus_p1.adp`.
[`tests/rebrand_cd.py`](tests/rebrand_cd.py) checks it on a small tree; its control is rebrand.py before #495:

```
py sdk/tests/rebrand_cd.py
py sdk/tests/rebrand_cd.py --rebrand old.py   # git show 165f7f9b:sdk/rebrand.py > old.py: must fail
```

A project can also keep this repository as a submodule and add `sdk/` to its own build, with no install.
It configures with the repository's toolchain file and `SATURN_HOST_TOOLS`, as the repository's own build
does; `-DSATURN_BUILD_SAMPLES=OFF` leaves the samples out and `-DSATURN_BUILD_TESTS=OFF` the SDK's test discs, both
on by default (#343):

```cmake
cmake_minimum_required(VERSION 3.21)
project(mygame LANGUAGES C CXX ASM)
add_subdirectory(saturn-fullset/sdk janus)
saturn_add_disc(mygame
	SOURCES main.c
	IP_TITLE "MY GAME"
)
```

### Versions, and what a release may change

A program written on one release should build with the next (#40). The version is `major.minor.patch`, the `VERSION`
of [`CMakeLists.txt`](CMakeLists.txt), and [`CHANGELOG.md`](../CHANGELOG.md) says what each release changes:

- **Before 1.0** a release may remove or change a name of the public headers, and the changelog names each one under
  Changed or Removed.
- **From 1.0 on** only a new major version may. A minor version adds, and a patch version corrects.

What counts as the interface is what a program can name: the functions and their prototypes, the macros and how many
arguments they take, the types, their fields and the enumerators of the headers the SDK installs. A name that starts
with `_` is the implementation's and may change at any time. A field added to a structure is not a break: a program
is built again with each release, and one that names the fields it sets (`{ .field = value }`) builds as before.

[`tests/api_changes.py`](tests/api_changes.py) holds the headers to it. It reads the last release's tag with
`git archive`, lists with the compiler what each side declares, and fails on a break the changelog doesn't name or,
from 1.0 on, on one without a new major version (seconds, with no build of the SDK):

```
py sdk/tests/api_changes.py                  what a program of the last release would no longer find
py sdk/tests/api_changes.py --added          the new names too, to write the changelog from
py sdk/tests/api_changes.py --control        one change of each kind, which must be found
```

It doesn't see a constant with a new value, nor a function that does something else with the same prototype: those are
for who makes the change to write in the changelog.

### Jo Engine's samples, witnesses of the toolchain and of the native

Jo Engine (MIT, https://github.com/johannes-fetz/joengine) runs no Sega library: its own startup, linker script, 68k sound driver and CD file system, and only libgcc, libc and libstdc++ from the toolchain (#81). So it asks of us what a program of no SDK asks: a compiler, a linker, a disc and a machine. Its makefile is never run: a reader of the part of GNU make it uses reads what it would compile and with which flags, so the lists are never copied by hand and a sample's makefile says what it says. The makefile is read as on Windows (OS=Windows_NT), whatever the system: that branch takes the headers and libraries of the compiler, where the others take Jo Engine's own newlib from Compiler/WINDOWS/sh-elf, and so the three platforms compile the same program.

Jo Engine's boot area (Compiler/COMMON/IP.BIN and ip.S) is not read: its discs carry the IP.BIN Janus builds, with the sample's title, version, date and peripherals (saturn_make_ip.cmake, as saturn_add_disc runs it). The image is satdisc's, in 2048-byte sectors with full ISO 9660 names; the files' order is satdisc's, not cd.sort's, which only places them for the drive's seeks. Its audio tracks are WAVs of CD audio, which `satdisc track` reads (#494).

```
python3 sdk/tests/jo_engine.py <installed Janus> <joengine> <work folder> [--only <sample>[,<sample>...]] [-j N]
                              [--run [--control]] [--window <before>,<after>] [--emulator ...] [--bios ...] [--bios-dir ...]
```

<installed Janus> is the toolchain folder Janus was installed into (as examples.py takes it). <joengine> is a checkout, which this never writes. <work folder> gets a folder per sample (objects, game.elf, game.map, the disc, build.log, shots/) and jo_engine.md, the table. CMAKE in the environment picks the cmake that fills the IP.BIN. Exit 0: every sample asked for built (and, with --run, every one with references matched them all).

With --run, the native's frames are held against tests/golden/samples/<sample>/frame_NNNNN.png, Mednafen 1.29's recordings, and its sound against audio.json. The two boot the BIOS in a different number of frames, so each reference is looked for in a window of the native's frames around its number, frame by frame until one is the same dot for dot; what is reported is the nearest and how far from the reference's number it is. The sound is judged as Jo Engine judges it, in 100 ms blocks of loudness, at the shift where fewest differ. A recording is 704x480; a picture of half its width or height or less was doubled on that axis, and sits centred. Pixels are compared in 5 bits a channel, as the SDK's other frame checks do (framecheck.py): the two emulators widen RGB555 to 8 bits differently. "same" is at most SAME_PERCENT of the pixels apart, Jo's own tolerance (tests/config.json, image_max_pixels_percent).

--control holds each sample's frames against another sample's references, which must come out apart: a comparison that found them there too would prove nothing. It leaves the sound out, since nearly every reference holds the BIOS's boot sound and silence after it (only the first person shooter's and the video's have sound of their own after 10 s).

### The 68000

The sound CPU's programs are built with `m68k-elf-gcc` ([`toolchain/README.md`](toolchain/README.md)),
looked for in `SATURN_M68K_TOOLCHAIN` or `~/.local/x-tools/m68k-elf`, only by a project that has one.
`saturn_add_m68k_program` compiles them into a flat binary that starts at sound RAM 0, the vector table
first ([`cmake/m68k-sound-ram.ld`](cmake/m68k-sound-ram.ld): a source defines the `.vectors` section),
and `saturn_embed_m68k_program` puts that binary inside an SH-2 program, which calls `scsp_init()` (what the BIOS
left running in the SCSP stops, "Sound", below, #973), copies it into sound RAM and starts the 68000 with SMPC's SNDON:

```cmake
saturn_add_m68k_program(driver SOURCES vectors.sx driver.c)
saturn_add_disc(mygame SOURCES main.c)
saturn_embed_m68k_program(mygame driver)   # extern const uint8_t driver_m68k[], driver_m68k_end[]
```

The check, [`tests/m68k`](tests/m68k): a 68000 program that counts in sound RAM, loaded by an SH-2
program and started with SNDON, runs and the counter advances frame after frame; the control, the same
disc without SNDON, leaves it still. It runs on the emulator `sdk/tests/emulator.ini` chooses, as the
frame checks do, and passes on both with the same counters (#154):

```
python3 sdk/tests/m68k_counter.py build/sdk
python3 sdk/tests/m68k_counter.py build/sdk --emulator htmlsaturn
```

### Sound

Janus's own sound driver ([`sound`](sound)) is a 68000 program the SH-2 loads into sound RAM and commands
through a mailbox there ([`scsp/sound.h`](janus/libjanus/scu/bus/b/scsp/scsp/sound.h)); the SH-2 writes no
slot register. `saturn_add_sound_driver` builds it for a program and embeds it, and libjanus's `scsp_sound_*`
([`scsp.h`](janus/libjanus/scu/bus/b/scsp/scsp.h)) loads it, copies samples after it and sends it commands
(#106). Samples are 8- or 16-bit PCM as the SCSP reads them, what satasset's `pcm` format gives (#84), up to
65,536 samples a play (#175 for longer ones):

```cmake
saturn_add_disc(mygame SOURCES main.c)
saturn_add_sound_driver(mygame)   # needs the 68000's toolchain, as saturn_add_m68k_program
```

```c
enum { SHOT_SAMPLES = 8000 };
extern const int16_t shot_pcm[SHOT_SAMPLES]; // the program's own, 16-bit PCM

scsp_sound_sample_t shot;
const scsp_sound_play_t play = { .oct = 0, .fns = 0, .level = 0, .pan = 0, .loop = false };

scsp_sound_init();   // SNDOFF, the DSP stopped, the driver copied, SNDON
if (scsp_sound_sample_load(&shot, shot_pcm, SHOT_SAMPLES, false) == SCSP_SOUND_ERROR_NO_ROOM) {
	// it doesn't fit in the sound RAM left: scsp_sound_free_get() says how much is
}
scsp_sound_play(0, &shot, &play);          // slot 0, at the sample's own rate, full level, centre
scsp_sound_level_set(0, 0x10, 0x0F);       // TL 6 dB down; only the right channel
scsp_sound_stop(0);
```

A sample that isn't whole in work RAM loads by pieces (#1020): `scsp_sound_sample_take` takes its room, and its ring if
it is a long one, and `scsp_sound_sample_write` puts each piece at its offset, in any order. `scsp_sound_sample_load` is
the two together. A piece past the sample's end is `SCSP_SOUND_ERROR_ARGUMENT` and writes nothing:

```c
enum { VOICE_SAMPLES = 89088, PIECE = 36864 };
extern const uint8_t *voice_read(uint32_t at, uint32_t bytes); // the program's own: a piece read from the disc

scsp_sound_sample_t voice;
int32_t error = scsp_sound_sample_take(&voice, VOICE_SAMPLES, true);

for (uint32_t at = 0; (error == SCSP_SOUND_OK) && (at < VOICE_SAMPLES); at += PIECE) {
	const uint32_t bytes = ((VOICE_SAMPLES - at) < PIECE) ? (VOICE_SAMPLES - at) : PIECE;

	error = scsp_sound_sample_write(&voice, at, voice_read(at, bytes), bytes);
}
```

Until a piece is written, its place holds what sound RAM had, and the sample plays that. A sample may play while its
pieces come: a short one needs each before the slot gets there, and a long one, which plays through its ring, its first
two blocks of `SCSP_SOUND_RING_BLOCK` (4,096) samples at the play and each piece after them two blocks before the slot
gets there. The ring is the driver's alone.

The check, [`tests/sound_pieces`](tests/sound_pieces), native only: samples of 16 and 8 bits, longer than a slot
reaches and shorter, of odd length, written by odd pieces out of order, and one written while it plays. They must be in
sound RAM and in the sound as the program made them and as `scsp_sound_sample_load` leaves them, byte by byte. Its
control, a piece of each a sample before its place, and the last one's written late, must fail for each:

```
python3 sdk/tests/sound_pieces.py build/sdk
```

The check, [`tests/sound`](tests/sound), native only (it reads the audio of `chevoz_headless --audio`):
five discs from one program, a 16-bit and an 8-bit sample each played, changed in level and pan and stopped,
both mixed, and two controls (no play; the 68000 stopped, so the commands wait in the queue). The output is
compared against the samples the program generated and the manual's rate, TL and pan, never against an
earlier output; and every run also checks the check, with real runs given the wrong expectations:

```
python3 sdk/tests/sound_pcm.py build/sdk
```

A slot's pitch changes while it plays with `scsp_sound_pitch_set(slot, oct, fns)` (#999): the sample goes on from where
it is, faster or slower, and nothing is keyed. A program that moves many voices every frame (its own sequencer, an
engine that follows the speed) sends them in one call, `scsp_sound_changes_set(changes, count)`, each change a slot's
pitch, its level and place, or both. Four go in each command, so the 32 slots' take 8 of the 15 the queue holds. The call
queues them all or none: on `SCSP_SOUND_ERROR_QUEUE_FULL`, send the next frame's values then, not the same again.

```c
scsp_sound_change_t changes[2] = {
	{ .slot = 0, .pitch = true, .oct = 0, .fns = 512 },                                /* a fifth up */
	{ .slot = 1, .pitch = true, .oct = -1, .fns = 0, .place = true, .level = 16, .pan = 0 }
};

(void)scsp_sound_changes_set(changes, 2);
```

Sounds with a place (#1242): `<scsp/place.h>` works out each slot's level, pan, pitch (Doppler) and DSP send from
where the listener and each source are. Play a source with `scsp_place_source_play()`, move its `position` and
`velocity`, and call `scsp_place_sources_update()` once a frame. [`samples/sound_place`](samples/sound_place) moves
three in 3D; `tests/sound_place.py` reads left, right and the pitch in the recording, and its control gives the
listener the wrong axis:

```
python3 sdk/tests/sound_place.py build/sdk
```

`tests/sound_pitch.py` reads each step's frequency in the audio, that no change jumps further than the sine's own slope,
and the 32 slots' registers; in its control the sample is played again at each pitch, and the clicks are heard:

```
python3 sdk/tests/sound_pitch.py build/sdk
```

Two slots played with a `scsp_sound_play()` each start some samples apart: 8 or 9 at 44.1 kHz on the emulator, one command's time
of the driver. For the parts of one sound, each on its own slot, `scsp_sound_play_together(parts, count)` (#1064) starts
them all at the same sample: the driver gives each slot its registers and then one KYONEX starts them (ST-077-R2 p. 35). Up
to 14 slots a call, queued whole or not at all, and a long sample may be one of them. A slot of the group that plays is
keyed off first, and nothing else starts any of them before the rest.

```c
extern scsp_sound_sample_t melody, noise; // loaded
scsp_sound_part_t parts[2] = {
	{ .slot = 0, .sample = &melody },
	{ .slot = 1, .sample = &noise, .play = { .level = 16 } }
};

(void)scsp_sound_play_together(parts, 2);
```

`tests/sound_together.py` splits a known wave in two halves and finds in the audio that they start at the same sample and
add up to the wave; in its control, with a `scsp_sound_play()` each, they are apart:

```
python3 sdk/tests/sound_together.py build/sdk
```

A program that writes the SCSP's registers itself, as libyaul's programs since its 7895ade4 do, has the same API
with the same names (#496): `scsp_init()` stops the 68000 (SNDOFF) and the DSP (`scsp_dsp_stop()`, below) and masks
and clears every SCSP interrupt; [`scsp/slot.h`](janus/libjanus/scu/bus/b/scsp/scsp/slot.h) reads and writes a slot's
twelve words and its fields
(`scsp_slot_sa_set`, `scsp_slot_kyonb_set`, `scsp_slot_kyonex_execute`), and
[`scsp/control.h`](janus/libjanus/scu/bus/b/scsp/scsp/control.h) the common control register's (master volume,
MIDI, DMA, the timers, the interrupt registers), each field's macro naming its page in ST-077-R2. It doesn't mix
with the driver above: `scsp_init()` is for a program with no `scsp_sound_init()`. libyaul-examples' scsp-tone
builds with it, in `tests/examples.py`.

A program that brings its own 68000 program (`saturn_add_m68k_program`) calls `scsp_init()` too, before it copies
anything into sound RAM (#973). The BIOS leaves two things running in the SCSP. One is its sound driver on the 68000,
which SNDOFF stops. The other is an effects program in the DSP, which SNDOFF doesn't: at every sample it writes a ring
buffer of 64 KB at `0x30000` of sound RAM, whatever the program has put there. The symptom is samples and sequences
that are right in the first 192 KB of sound RAM and turn into noise or silence from `0x30000` to `0x3FFFF`, only once
sound RAM is full enough to reach there, so it looks like a fault of the disc's reads. `scsp_init()` and
`scsp_sound_init()` both take that program out with `scsp_dsp_stop()`; a program that sends SNDOFF by itself calls it
right after, and one that loads a DSP program of its own ("An effect in the DSP", below) calls it to take that one out again. A program that calls none
of the three, on libsgl's start too, starts with the BIOS's still running.

The check, [`tests/scsp_dsp`](tests/scsp_dsp): the disc calls `scsp_init()`, fills the 512 KB of sound RAM with a
pattern, leaves it alone for 300 fields and compares it whole. `tests/scsp_dsp.py` reads what it found and works the
pattern out again over the dump of sound RAM: no byte may have changed, in either. It counts the DSP's steps before and
after `scsp_init()`, and a run with none before fails, since there was nothing to stop: the disc is started through the
BIOS. The control disc is the same program with the DSP left running, as `scsp_init()` left it before #973, and must
come out changed from `0x30000` to `0x3FFFF` and nowhere else:

```
python3 sdk/tests/scsp_dsp.py build/sdk
```

On a console, `--keep <folder>` leaves `<folder>/build/scsp_dsp.cue` and `scsp_dsp_control.cue`. Each shows its page
some seven seconds after the program starts: the DSP's steps before and after, the bytes changed, the first and last
address, and the verdict in the back screen's colour. `scsp_dsp` should be green, `changed 0 of 524288 bytes`; the
control red, with its first and last address in `30000`-`3FFFF`. Yellow is a DSP with no program at the start, which
says nothing. `//?` No console has run them yet, nor read the DSP's program from the SH-2 (ST-077-R2 p. 107 gives it as
read and written).

### A sample longer than a slot reaches

A slot reaches 65,536 samples of a sample (`LSA` and `LEA` are 16-bit counts from `SA`, ST-077-R2 p. 37). A longer
one loads and plays as any other (#175): `scsp_sound_sample_load` (or `scsp_sound_sample_take`, by pieces) reserves a
ring after it, `SCSP_SOUND_RING_SAMPLES` samples of its width (16 KB for 16 bits, 8 KB for 8), and the driver plays the
slot over the ring, copying the sample into each half of it the slot has left. A loop goes from `loop_start` to the
sample's end, as a short sample's. A long sample plays on one slot at a time: playing it on another stops it on the
first. `scsp_sound_sample_ring_take()` gives it one more ring, and the same data plays on one more slot (#1130); only the ring
is taken from sound RAM. [`tests/sound_rings.py`](tests/sound_rings.py) plays one on three slots at three pitches, with one
ring as its control, and measures the 68000's margin: on the native three streams arrive at 88.2 kHz each and not at 176.4.
[`tests/sound_copy.py`](tests/sound_copy.py) checks the driver's copy (#1136): its loops in the built driver, by the 68000's
clock tables, and its bytes on the 68000 at every alignment.

The check, [`tests/sound_stream`](tests/sound_stream), native only: five discs from one program, a 16-bit sample of
100,000 samples in one pass, an 8-bit one of 150,000 looped, both at once, and two controls (the first 65,536
samples only, played straight, and the 16-bit sample as a slot that doesn't interpolate would play it). The output
must be the generated samples, in order and interpolated as the manual says (ST-077-R2 p. 11, #376), through every
lap of the ring; and every run also checks the check, with real runs given the wrong expectations, each of which must
fail for its own reason. `--discs DIR` takes the discs from a kept folder, so two emulators can run the same ones:

```
python3 sdk/tests/sound_stream.py build/sdk
```

A sound played again on the slot that just played it starts from its first sample (#403). The driver follows a
stream's or a feed's slot by its CA, and after a key on it waits until CA has given 0. On the console CA gives 0 from
the first read after the key on (`tests/sound_ca`, below), so the wait never holds there; it stays as a guard. The
check, [`tests/sound_replay`](tests/sound_replay), native only: a stream and
a feed, each stopped with its CA past 0 and played again on the same slot beside a slot that never played, with four
builds of the driver, one of them with a model of a CA that keeps the last play's value, and the control, the model
with the driver as it was before #403, which must lose the replay's start on the slot that played and not on the
other:

```
python3 sdk/tests/sound_replay.py build/sdk
```

When the console's CA stops giving the last play's is what [`tests/sound_ca`](tests/sound_ca) asks it (#403): its
68000 program keys on a slot that never played, then plays a slot until CA is 2, keys it off and, its release over,
on again, and plays another to CA 2 and keys it off and on at once, as the driver replaces a play; after each key on
it reads CA as fast as its loop goes for 24 ticks of timer A (6,144 samples), keeping every change and the read it
came at, and the read its first tick came at, which makes a read a time. On the native the check holds the run to the
manual and to the probe's own frame (CA 2 before each replay, 0 from the first read on the slot that never played, 1
at tick 15 or 16, 4,096 samples after the key on); the control disc, `sound_ca_model`, keeps the last play's CA for
its first 4 reads, which the check must find in both replays and not on the other slot:

```
python3 sdk/tests/sound_ca.py build/sdk
```

On a console, `--build-only --keep <folder>` leaves `<folder>/build/sound_ca.cue`. Its screen, a second after the
program starts: "done", and for each case the CA before the key off, the first word read, the reads, the read the
first tick came at and the changes of CA, each with its read and tick. A replay whose first change is not to CA 0
kept the old play's CA for that many reads; the reads from the first tick to the end over 23 ticks give a read's time
(the native's 68000: 496 reads a tick). The "at key on" of the case keyed off and on at once is not a read: it repeats
the CA before its key off.

The console's answer (08-12-2026, a US Model 2 with a SAROO): every case's first read gave CA 0 and CA went to 1 at
tick 16, so no read kept an old CA; the slot replayed after its release read CA 0 before its key on, its release
over (#517); the console's 68000 made 353 reads a tick. Since 0.2.0 the disc also writes MSLC with another playing slot,
48 times, and reads CA at once (#990): the screen's last lines give the read from which it is the new slot's, the soonest
and the latest, and the reads a sample. On the console (23-12-2026) it was
read 1 in the 48, at 3.46 reads a sample; the native's is read 0 (saturn-chevoz#332). The check now holds the native to those figures:
`docs/decisions.md` has the run.

### A song from a .mid and its .sf2

Sequenced music, the way most of the Saturn's music that isn't CD audio was made (#107): a Standard MIDI File and its
instruments in a SoundFont 2. The build converts them (satasset's `song` format, `tools/asset/song.c`) into a song
image with every note worked out (its sample, pitch, level, place and voice, the tempo map in samples), and the
68000 driver keys the SCSP's slots on and off at the notes' times, on the SCSP's timer A (a tick every 256 samples,
5.8 ms). The game changes the tempo and turns tracks off and on while it plays:

```cmake
saturn_add_disc(mygame SOURCES main.c)
saturn_add_sound_driver(mygame)                                           # first: the song needs its image
saturn_add_asset(mygame music/stage1.mid FORMAT song NAME stage1 SOUNDFONT music/stage1.sf2)
```

```c
#include "stage1.h"

scsp_sound_song_t song;

scsp_sound_init();
scsp_sound_song_load(&song, stage1, STAGE1_SIZE);   // SCSP_SOUND_ERROR_NO_ROOM if it doesn't fit
scsp_sound_song_play(&song, 0, true);                // its voices on slots 0 to STAGE1_VOICES - 1, looped
scsp_sound_song_tempo_set(0x0180);                   // 1.5 times as fast (8.8; 0x0100 as written)
scsp_sound_song_tracks_set(1 << 2);                  // the .mid's track 2 off
scsp_sound_song_stop();
```

`RATE auto` in that `saturn_add_asset` puts each instrument's sample at the lowest rate that keeps it, its notes at the
pitch they had, and the build's output says what each one lost and its bytes (#974, `tools/README.md`).

What changes a note while it sounds is worked out by satasset too (#203): a pitch bend (its range set by RPN 0,
General MIDI's 2 semitones until then) bends every note of its channel then sounding, and volume, expression and pan
changes fade and move them, each as an event the driver writes into the note's slot, in its release too until the
release ends (#208); the sustain pedal holds a released note until the pedal comes up. satasset warns, and the build goes on, when the song needs more than 32
voices at once (it gives the newest note the voice of the oldest) and when it doesn't fit in the sound RAM the driver
leaves, with the numbers; it says what of the .mid and the .sf2 it doesn't carry (envelopes, filters, LFOs, modulation
and the other controllers, pressure; docs/decisions.md).

The check, [`tests/song`](tests/song), native only (it reads `chevoz_headless --scsp-keys`, #200): five discs from
one program play [`make_song.py`](tests/song/make_song.py)'s song (six tracks, three tempos, layered and stereo
instruments, drums, and a track of pitch bends, the sustain pedal, a fade and a pan, and a note bent and faded in
its 2-second release) as written, with its tempo
changed while it plays, with a track turned off and on again, as written while a stereo feed plays beside it
(`song_feed`, #17: the song's key ons must not wait for the feed's steps), and the control that never plays it.
[`song_reference.py`](tests/song_reference.py) reads the .mid and the .sf2 itself, never satasset's output, and every
note must key its slot on in the driver's tick it is due in, with the pitch, level, place and sample the files ask
for, every bend, fade and pan must reach its notes' slots in its tick (the record's `set` lines, #203), in their
releases until the record's `end` or another note's key on (#208), and nothing else may change them; and every run also checks the check, with real runs given the wrong expectations:

```
python3 sdk/tests/song.py build/sdk
```

### A song from a tracker's module

A MOD, an XM, an S3M or an IT is the same song (#707): the build plays the module, tick by tick, and writes what each tick
leaves in each voice as the song image above, with the module's own samples (8 or 16 bits, with their loops) and no
SoundFont. The program loads, plays, stops and changes it with the same calls, and its tracks are the module's channels:

```cmake
saturn_add_sound_driver(mygame)
saturn_add_asset(mygame music/stage1.xm FORMAT song NAME stage1 VOICES 16)   # 16 slots; the game keeps the other 16
```

`VOICES` (32 without it) is how many slots the game leaves the music; `STAGE1_VOICES` is how many it uses. A channel takes
one, and an IT's new note action one more for each old note it leaves sounding: a module that needs more than `VOICES`
stops the build at the row that does. The samples and the events are in sound RAM, and satasset warns, with the numbers,
when they don't fit in what the driver leaves; `RATE auto` works on a module's samples too.

What a module asks for and this path plays, by each format's own letters:

| | played | stops the build |
|---|---|---|
| MOD | 0 to 9, A to F; E1, E2, E4, E6 to EE | E0 (the Amiga's filter), E3 (glissando), E5 (a finetune in a pattern), EF (a loop turned over), F00 |
| XM | 0 to 9, A to H, K, L, P, R, T, X1, X2; the E ones of a MOD; the volume column | E3, E5, EF, F00, X past 2 |
| S3M | A to L, O, Q to V, X; S3, S4, S8, SB to SE | S1, S2, S9, SA, SF, XA4 (surround), Z; an AdLib voice |
| IT | A to Y; S3 to S8, SA to SE; the volume column; new note actions and duplicate checks | S1, S2, S9 (surround), Z; a filter; a volume or a place at random; a loop until the key off |

Volume, panning and an IT's pitch envelopes, their sustains and loops, the fadeout and a sample's own vibrato are played in
every format that has them; a wave at random isn't, in any. An error names the order, pattern, row and channel; a module with several says up to 20 at once.

- **The loop.** A song played with the loop goes back to where the module does (its restart, or a jump). When it isn't there as
  it was the first time, at another tempo or volume or with a note still sounding, the image holds the rows until it is, up
  to four times round; a play without the loop stops where the first one ends. Where a tremolo's or a panbrello's wave is
  isn't part of that.
- **The level.** One gain goes over the whole song, so that its voices never add up past the DAC's full scale. A place is
  DIPAN's, in steps of 3 dB.
- **The time.** An event waits for the driver's tick, up to 5.8 ms; a module's own tick is 20 ms at tempo 125.

The check, [`tests/tracker`](tests/tracker), native only, compares the console's sound with libopenmpt's render of the same
modules, `song.xm` and `song.it`, which [`make_module.py`](tests/tracker/make_module.py) writes: when each note starts, and
each channel's pitch and level at each tick, `song.it`'s second time round too, each channel in a band of its own. Its
controls are a module with one note a row late, which must fail at that row, and one with an effect that isn't carried,
which must stop the build naming its row. libopenmpt's measures are in `tests/tracker.json`, with its version; where the
library is installed, `--live` measures it again. Each effect of each format has a module of its own in satasset's tests
(`tools/tests/satasset_module.py`, over 200, against libopenmpt's render too):

```
python3 sdk/tests/tracker.py build/sdk
```

### Sound and video codecs

libcodec decodes the sound that satasset's `qoa` format encodes (#50): QOA, about 285 kbps for 44.1 kHz stereo, with an
integer decoder that costs 21% of one SH-2 for it, 8 KB of program and no heap. `saturn_add_asset(<program> <sound>
FORMAT qoa [RATE <hz>] [CHANNELS 1|2])` takes a WAV, or through ffmpeg an MP3, an Ogg, a FLAC or an MP4's sound, and
links the encoded sound into the program (`LIBRARIES codec`, `codec/qoa.h`). The source may be from 173 Hz to 384 kHz,
and a sample that isn't a finite number is refused (#371, `tools/asset/audio.h` has the reasons).

Instead of `FORMAT`, `RATE` and `CHANNELS`, `USE` says what the sound is for (#50); `RATE` and `CHANNELS` given still
win:

| `USE` | what it gives | for |
|---|---|---|
| `menu` | QOA 44.1 kHz stereo (285 kbps, 20.9% of an SH-2) | menu music |
| `game` | QOA 39.6 kHz stereo (256 kbps, 18.8%) | music while the game runs |
| `voice` | QOA 32 kHz mono (104 kbps, 7.6%) | speech |
| `effect` | 16-bit PCM mono in sound RAM, at the source's own rate up to 44.1 kHz (`FORMAT pcm`, no SH-2 time) | effects |

```cmake
saturn_add_asset(mygame menu.mp3 USE menu)
saturn_add_asset(mygame jump.ogg USE effect)     # const uint16_t jump[], for the SCSP's slots
saturn_qoa_file(_line line.flac NAME LINE.QOA USE voice)
```

An effect's WAV with a loop (its `smpl` chunk) that has to be converted, stereo, 24 bits or 48 kHz, keeps it (#986): the
samples end at the loop's end, with its first again, and `<SYMBOL>_LOOP_START` is where it starts, for `scsp_sound_play_t`'s
`loop_start`. Its pitch is the one it had: one over 44,100 Hz whose loop isn't a whole number of samples there goes to the
nearest rate under it at which it is, and `_OCT` and `_FNS` are that rate's (1,000 samples at 48 kHz are 918 at 44,064 Hz).
A mono 8- or 16-bit WAV at 44.1 kHz or less stays as it is, and the program names its loop.

There is no cutscene use: a video's sound goes with the video codec. Why each setting is this one is in
`docs/decisions.md`. [`asset_use.py`](tests/asset_use.py) checks that `USE` and the same settings by hand give the
same bytes, from a WAV, an MP3, an Ogg, a FLAC and an MP4, that a wrong name is refused, that a sound that needs
ffmpeg says so and that a loop comes through the conversion:

```
python3 sdk/tests/asset_use.py build/sdk
```

To play the decoded sound:

```c
#include <codec/qoa.h>
#include "theme.h"   /* from saturn_add_asset(mygame theme.ogg FORMAT qoa) */

codec_qoa_info_t info;
codec_qoa_channel_t left;
static int16_t samples[CODEC_QOA_SLICE_SAMPLES * 32];

int32_t frame = codec_qoa_info_get(theme, THEME_SIZE, &info);   /* CODEC_QOA_ERROR: not a QOA file */
frame += codec_qoa_frame_begin(&left, theme + frame, THEME_SIZE - frame, 0);
uint32_t count = codec_qoa_slices_decode(&left, samples, 32);   /* 640 samples, 0 at the frame's end */
```

Each channel is decoded on its own, as many slices at a time as the program wants, and each frame (5120 samples)
starts from nothing, so a sound can be streamed, entered or looped at any frame.

The tests measure what a Saturn can decode, on the native emulator until a console's run, and leave the discs for one
with `--build-only`; `--setting` keeps a disc to the settings named (`--disc vorbis --setting V236`). [`audio_codecs.py`](tests/audio_codecs.py) runs QOA on the SH-2 (assembly and C) and on the
68000, Vorbis (Tremor) and FLAC (dr_flac), each at lower and lower settings, checks every sample against the host's
decoder, and prints CPU, RAM and quality; without `--music` it makes its own sound, and real music gives the figures
that matter. [`video.py`](tests/video.py) runs H.264 baseline (h264bsd) the same way, every frame checked against
ffmpeg's, with Cinepak's quality at the same rate beside it. Both need ffmpeg, and `--fetch` clones their decoders at
fixed commits, outside the repository. What they gave, and what follows from it, is in `docs/decisions.md`. The audio
test ends with `codecs: passed` and the video one with `video: passed`, and so must their controls, which flip a byte of
one clip on the disc, whose hash must then change:

```
python3 sdk/tests/audio_codecs.py build/sdk --fetch
python3 sdk/tests/audio_codecs.py build/sdk --control flip
python3 sdk/tests/video.py build/sdk --fetch
python3 sdk/tests/video.py build/sdk --control flip
```

**The Saturn's own video** (`codec/video.h`, #50) is what plays at full screen: 320x224 at 15 frames a second in one
SH-2's spare time, from 170 KB a second of disc. `saturn_video_file(<variable> movie.mp4 NAME MOVIE.SVD)` makes the
file from any video ffmpeg reads, for `saturn_add_disc`'s `FILES`; `codec/video.h` has the format, how to decode it on
both SH-2 and how to show a frame. [`video_codec.py`](tests/video_codec.py) encodes clips it makes, decodes them on
the Saturn, checks every frame's hash against the PC's decoder and prints times, memory and SSIM beside Cinepak's. It
needs ffmpeg and takes some ten minutes, most of it on the PC, and ends with `video_codec: passed`, as its control:

```
python3 sdk/tests/video_codec.py build/sdk
python3 sdk/tests/video_codec.py build/sdk --control flip
```

**A video from the disc** (`codec/video_play.h`, #400) plays such a file with its sound, for cutscenes: the sound is
the clock, every frame is decoded and only its copy to the screen is skipped when late, and two bitmaps swap at the
vertical blank, so no frame is seen half drawn.

```c
#include <codec/video_play.h>

static const codec_video_play_config_t config = CODEC_VIDEO_PLAY_CONFIG_DEFAULT;
static codec_video_play_file_t movie;
static uint8_t work[448 * 1024] __aligned(16);   /* codec_video_play_memory_get() says what a file needs */

scsp_sound_init();
cd_block_init();
codec_video_play_init(&config);
codec_video_play_file_open("MOVIE.SVD", &movie);
codec_video_play_start(&movie, work, sizeof(work));
while (codec_video_play_state_get() == CODEC_VIDEO_PLAY_STARTING ||
    codec_video_play_state_get() == CODEC_VIDEO_PLAY_PLAYING) {
	codec_video_play_update();             /* once in each field */
	vdp2_sync();
	vdp2_sync_wait();
}
codec_video_play_stop();
```

It takes NBG0 as a 512x256 bitmap, VRAM-A0 and A1 (every bank in RGB555), a bank of color RAM, SCU DMA level 0, a
sound feed and the CD block's first stream partition; `video_play.h` has all of it and what each call costs. The file
is read once, in order, `codec_video_play_memory_get()`'s ring ahead of the screen. The default
rate, 170 KB/s of picture, with 44.1 kHz stereo takes 102 of the 117.9 sectors a second a 2x drive reads, and the
console's own drive played 20 s of it twice with no frame late (`docs/decisions.md`); `satvideo` warns in the build when
the picture and the sound leave the drive less than 5 % to spare, as `RATE 200` with that sound does (#985). A program
that reads another file while it plays gets it, as with a stream: the sound goes on, and the picture stops until the read
ends. The video goes first, so on the console's drive such a read is slow: 4 sectors take 0.5 s, 256 KB 2.5 s and a long
one some 60 KB a second, from a file next to the video on the disc (#1022, the native with that drive). A stream and a
video don't play at once: the second is refused.

[`video_play.py`](tests/video_play.py) (native only) plays videos it makes and checks, outside the program, that every
screen is a frame of the file as the PC decodes it and in order, the sound sample for sample, and each frame within 25
ms of its place in the sound (100 ms in the 4 s after an underrun; 30 ms on a PAL field). It also stops half way and
plays again, delays the drive, plays two damaged files, which must end in failed, reads another file while it plays, a
short piece, a long one and one of more than the video can have ahead, and the same beside a FILM movie
(`codec/film.h`, #1024), from a file next to it and from one 15,000 sectors away. It asks for a stream while it plays
and for it while a stream does, both of which must be told `BUSY`, and plays on a PAL console (the EUR BIOS). It ends
with `video_play: passed`, and so must its controls, which pass when the check each is for fails: a read that comes
late, the sound moved 100 ms, a byte of the other file changed on the disc, beside a video and beside a movie, the
stream asked for with the video ended, and the PAL disc on an NTSC console.
`--build-only --keep <folder>` leaves the discs for a console:

```
python3 sdk/tests/video_play.py build/sdk
python3 sdk/tests/video_play.py build/sdk --control late
python3 sdk/tests/video_play.py build/sdk --control shift
python3 sdk/tests/video_play.py build/sdk --control other
python3 sdk/tests/video_play.py build/sdk --control film
python3 sdk/tests/video_play.py build/sdk --control busy
python3 sdk/tests/video_play.py build/sdk --control pal
```

**The Saturn's own movies** (`codec/film.h`, #936): a FILM file (.cpk), Cinepak pictures and PCM sound, played from the
disc into the program's own buffer, for programs that already have them; SGL's CPK functions go through it. A new video
is better served by `video_play.h`'s codec. The program calls `codec_film_vblank_in()` in each vertical blank and
`codec_film_update()` once a frame, and shows each picture when it is due; `codec/cinepak.h` is the decoder alone.
Another file read while a movie plays leaves its sound whole, and is as slow as beside a video: `film.h` has the times.
libsgl's `sgl_cpk.py` checks both against `spec/sgl/records/cpk.txt` and ffmpeg's decoder.
`codec_bounds.py` gives both damaged pictures and headers: what is refused writes nothing, and nothing is written past
the output's size (#936).

A frame's size that isn't a multiple of 4 is `CODEC_QOA_ERROR` (#369): what comes after it would be an address error.
[`qoa_frames.py`](tests/qoa_frames.py) decodes good and malformed files on the SH-2 and on the host, and ends with
`qoa_frames: passed`. So does its control, a libcodec without the check, which must take an address error on the disc:

```
python3 sdk/tests/qoa_frames.py build/sdk
python3 sdk/tests/qoa_frames.py build/sdk --control unchecked
```

### Sound effects kept as QOA

`codec/qoa_pool.h` (#1096) plays QOA files that are whole in memory, work RAM or a cartridge's, from a pool of sound RAM:
decoded as they play, and with nothing to decode while they stay there. It takes sounds that are samples already too, for
a program with no time to decode. The sound guide says
[when to use it and when PCM](docs/guides/sound.md#many-effects-kept-as-qoa), with its times.

[`qoa_pool.py`](tests/qoa_pool.py) (native only) holds every sample that comes out against the decoded files, with the
master decoding and with the slave: one sound alone, four together, one that comes again from the pool, a loop, two
channels from the cartridge, 60,000 samples, one whose room was given out and one whose pitch changes. A frame of ten
fields in the middle of a sound leaves silence and then the sound at its place; the control disc clears nothing, and the
old sound has to be found there. The pool in 8 bits (`config.pcm8b`, #1160) goes through all of it again: what comes out
must be each decoded sample's high byte, and each pool held to the other's samples has to be found wrong. Sounds kept as
samples (`CODEC_QOA_POOL_SAMPLES()`, #1169) are played in a pool of each width, and the program reads their room in sound
RAM back and holds it to the source. It prints the times too. `config.slices` may be written between two updates (#1225): the
`_budget` discs hold the sound to the same files with another number at each update.

A play can begin at any sample (#1148), as after a pause, loops included. With `config.begins` the call decodes nothing: a
job of the slave brings each sound's beginning and `codec_qoa_pool_update()` starts the slot. The same script runs two discs
of them, `qoa_pool_from` on the master and `qoa_pool_begins` on the slave with the pool in low work RAM:

```
python3 sdk/tests/qoa_pool.py build/sdk
```

### Sound from the disc

A QOA file plays from the disc while the game runs (#17), without being whole in work RAM or sound RAM, and loops to
the sample: music, or long voices. One plays at a time. `saturn_qoa_file` encodes the sound for the disc, and
`codec/stream.h` plays it (`LIBRARIES codec`, and `saturn_add_sound_driver`):

```cmake
saturn_qoa_file(_theme theme.ogg NAME THEME.QOA USE game)   # or RATE and CHANNELS, as FORMAT qoa takes them
saturn_add_disc(mygame SOURCES main.c LIBRARIES codec FILES "${_theme}")
saturn_add_sound_driver(mygame)
```

```c
#include <codec/stream.h>

static const codec_stream_config_t config = CODEC_STREAM_CONFIG_DEFAULT;
static const codec_stream_play_t play = { .loop = true, .loop_start = 123456 };
codec_stream_file_t theme;

scsp_sound_init();
cd_block_init();
codec_stream_init(&config);
codec_stream_file_open("THEME.QOA", &theme);   /* as the game loads: it waits for the drive */
codec_stream_play(&theme, &play);
while (true) {
	codec_stream_update();                 /* once in each turn of the loop */
	/* the game */
}
```

For 44.1 kHz stereo that takes 30% of the master SH-2, or 10% of it and 21% of the slave with `.workers =
CPU_JOB_SLAVE`, 33 KB of work RAM and 128 KB of sound RAM (8 blocks, the `.blocks` of the configuration); half the
rate takes half the time. `stream.h` has what each call costs, and the margins: with 8 blocks the program may go 464
ms without an update, and the drive about 1.8 s without reading. What comes late is heard as silence, never as old
sound, and is counted (`codec_stream_stats_get`). `fopen`'s reads, `fs_load()` and `cd_block_sector(s)_read()` go on
working while it plays: the stream does them, a sector for each command, and keeps itself going. The CD's audio
doesn't: there is one pickup.

A program with no SH-2 time to decode plays the sound as samples (#1265): `saturn_pcm_file(_theme theme.wav NAME
THEME.PCM)` and `.pcm = &codec_stream_pcm8` in the configuration; `play.level = file.level` takes back what the file was
raised by. 32 kHz stereo of 8 bits takes 6% of the master and nothing of the slave on the native, and 62.5 KB a second of
the drive against QOA's 26: `codec/stream.h` says what that means in seeks. `pcm_stream.py` compares the samples in sound
RAM with the file's while another file is read; its controls loop to the wrong sample, and break the driver:

```
python3 sdk/tests/pcm_stream.py build/sdk
python3 sdk/tests/pcm_stream.py build/sdk --control loop
python3 sdk/tests/pcm_stream.py build/sdk --control driver
```

A program that reads its files in the background while its music plays gives the sound a buffer of its own (`.shared`,
`.shared_sectors`, `.shared_mark`, #1224), 130 KB for 14.5 s of 22,050 Hz mono, and calls `cd_read_update()` once a
frame and `cd_read_idle()` where its idle begins, beside `codec_stream_update()`. `stream.h` says how the two share
the drive. `audio_stream.py --shared` plays the same discs with reads going on all the time, and its control
`priority`, the sound's reads at a low priority, must be heard with a gap.

A program that must fit each field evens that work out with `.update_sectors = 1` and, when the slave decodes, `.one_share =
true` (#1122): one sector and one update's share a call, where by default two of each come together. `audio_stream.py
--paced` holds a disc to it, and its control `paced`, the disc without the options, must fail.

Under it there is a feed (`scsp_sound_feed_*`, `scsp.h`): 16-bit sound, mono or stereo, that a program writes while it
plays, whatever makes it. The sound driver clears what the slots have played.

A voice decoded as it plays doesn't need 32 KB: `scsp_sound_feed_short_alloc()` gives it a ring of a few KB (#1221).
[`feed_short.py`](tests/feed_short.py) plays four such voices of 7,180 bytes and finds every sample in the audio; its
control, a driver that follows them by CA as it does the long ones, must fail:

```
python3 sdk/tests/feed_short.py build/sdk
```

The CPU copies a feed's samples to sound RAM. `scsp_sound_feed_dma_set()`, or `.dma = true` in the stream's
configuration, has the SCU's DMA do it on level 0 while the program goes on (#1070), and the CPU copies what the DMA
can't: `scsp.h` says when that is, and what the program has to leave alone meanwhile. It is off by default, since what
the SH-2 waits while such a transfer runs isn't measured on the console; on the native the stream above goes from 30% of
the master to 24%. [`feed_dma.py`](tests/feed_dma.py) checks the
ring's bytes with both, in each case the DMA is or isn't for, and measures what the master has left of a field; its
controls are a DMA that ends early and one used where it can't be:

```
python3 sdk/tests/feed_dma.py build/sdk
python3 sdk/tests/feed_dma.py build/sdk --control short
python3 sdk/tests/feed_dma.py build/sdk --control always
```

`scsp_sound_pcm_*` (#935) is that feed for a sound that is in the program's memory as it is: any length, 8 or 16 bits,
at any address. `scsp_sound_pcm_play()` gives the samples, the slot and what to play them with;
`scsp_sound_pcm_update()`, once a frame, copies the next ones and starts and ends it; `_playing`, `_change` (pitch, level
and pan) and `_stop` do the rest. `scsp_sound_pitch_set()` changes any slot's pitch while it sounds.
[`sgl_sound.py`](tests/sgl_sound.py) plays four such sounds through libsgl and finds every sample in the audio.

[`audio_stream.py`](tests/audio_stream.py) (native only) plays a sound that loops, decoded by the master and by the
slave, a voice that ends, and a play that is stopped. It reads the disc in five ways meanwhile, delays the program and
the drive, breaks a frame of the file, and measures what it costs. It compares sound RAM with the file first, byte for
byte, and then the sound that came out, sample for sample, at the gain the manual's level math gives for the play's
TL (ST-077-R2 p. 72, within 0.2 dB, #17), and ends with `audio_stream: passed`. So must its controls, which pass when
the check each is for fails for its own reason: a loop from a wrong sample, a read that comes late, a driver that
doesn't clear what was played, which must be heard repeating an old lap, and a play 6 dB down (TL 0x10), whose gain
must fail held to TL 0. `wait` puts the console's own drive in, which answers some transfers WAIT, with the reads for the
program as they were before #997, and `wait_model` the same drive with today's code, which must pass. `--sized` gives
each sound the buffers of a program that sizes them (`CODEC_STREAM_BUFFERS`, #1026). The disc `change` goes from one file
to another three times without a silence (`codec_stream_change`, #1029); its control, `change`, plays each instead, and a
silence must be found at the first. The disc `start` pauses a sound, lets another take its place and go back, and changes
it for a copy from the same place (`start`, `codec_stream_pause`, `_position_get` and `_next_get`, #1046): each has to be
heard from the sample it was left at, or up to a block before it; its control, `start`, leaves the field out, and the sound
must be found at its beginning. `--dma` plays the same discs with the samples by the SCU's DMA (#1070), and its control,
`dma`, ends each transfer a longword early. The disc `start`'s plays, which begin at odd samples, must have nearly every
sample written that way (#1078); the control `phase` decodes each piece to the start of its buffer, and that must fail:

```
python3 sdk/tests/audio_stream.py build/sdk
python3 sdk/tests/audio_stream.py build/sdk --control loop
python3 sdk/tests/audio_stream.py build/sdk --control late
python3 sdk/tests/audio_stream.py build/sdk --control noclear
python3 sdk/tests/audio_stream.py build/sdk --control level
python3 sdk/tests/audio_stream.py build/sdk --control wait
python3 sdk/tests/audio_stream.py build/sdk --control wait_model
python3 sdk/tests/audio_stream.py build/sdk --sized
python3 sdk/tests/audio_stream.py build/sdk --control change
python3 sdk/tests/audio_stream.py build/sdk --control start
python3 sdk/tests/audio_stream.py build/sdk --dma
python3 sdk/tests/audio_stream.py build/sdk --control dma
python3 sdk/tests/audio_stream.py build/sdk --control phase
python3 sdk/tests/audio_stream.py build/sdk --shared
python3 sdk/tests/audio_stream.py build/sdk --shared --drive saroo
python3 sdk/tests/audio_stream.py build/sdk --control priority
```

On a console, `--build-only --keep <folder>` leaves the discs in `<folder>/build/audio_stream_<name>.cue`, each with
its figures on the screen and "complete!" at the end (`broken` ends with state 3, the others but `voice` with 2,
`voice` with 0). "failed" must be 0 on all of them, and "underruns" too on all but `late`, whose results must be 0, 1, 1
and 2. The `cost` discs show the time of an update. These are the SAROO's times or the drive's: only a disc burned to a
CD-R and booted on the console's own drive says what the drive's seeks take from the margins (#324).

On a console each disc shows its figures on one page ("complete!" at the bottom): every clip must say `= host` (the
audio) or `= ffmpeg` (the video), and its times are the console's column #50 asks for. For the ABX listening,
`satasset qoa ... --pcm a.wav --wav b.wav` writes what was encoded and what it decodes to.

### The CD's audio

A disc's audio tracks play by themselves: the CD block sends their samples straight to the SCSP's external
input, with no CPU work and no sound RAM (#108). `saturn_add_disc`'s `AUDIO_TRACKS` puts them on the disc, as
tracks 2 on, in order; each file is the track's audio from its first sample, 16-bit stereo at 44,100 Hz,
little-endian, left first, alone or in a WAV of that format (another one stops the build, #494), and `satdisc track` adds the
2-second pregap and pads the last sector (#177), into `<name>-01.bin` on beside the cue, which go with it (#1116). `cd_block_cdda_*` ([`cd-block.h`](janus/libjanus/scu/bus/a/cs2/cd-block/cd-block.h))
plays a range of tracks, pauses and stops it; the SCSP lets it through only once `scsp_sound_cdda_level_set`
sets each channel's level and side, through the sound driver above:

```cmake
saturn_add_disc(mygame SOURCES main.c AUDIO_TRACKS music/title.raw music/stage1.raw)   # tracks 2 and 3
saturn_add_sound_driver(mygame)
```

```c
scsp_sound_init();
scsp_sound_cdda_level_set(SCSP_SOUND_CDDA_LEFT, SCSP_SOUND_CDDA_LEVEL_MAX, SCSP_SOUND_CDDA_PAN_LEFT);
scsp_sound_cdda_level_set(SCSP_SOUND_CDDA_RIGHT, SCSP_SOUND_CDDA_LEVEL_MAX, SCSP_SOUND_CDDA_PAN_RIGHT);
cd_block_cdda_play(3, 3, CD_BLOCK_CDDA_REPEAT_FOREVER);   // stage 1's music, until stopped
cd_block_cdda_pause();                                    // holds the pickup; the next play starts over
cd_block_cdda_stop();                                     // the motor stops
```

One pickup: a data read while a track plays stops the track, and it doesn't come back by itself.

An audio CD's music starts at track 1 (`CD_BLOCK_CDDA_TRACK_AUDIO_CD_FIRST`), where a program's own disc has the
program (#902): `cd_block_cdda_play` takes tracks 1-99, and when `first` is 1 it reads the disc's TOC and refuses
with `CD_BLOCK_CDDA_ERROR_ABSENT` if track 1 is absent or data (its CONTROL's data bit), so on a program's own disc it
plays nothing. An audio CD is in the drive only on a console whose CD block reads its own drive: with a SAROO, after
`saroo_cd_block_console()` (next section).

The check, [`tests/cdda`](tests/cdda), native only (it reads `chevoz_headless --audio`): seven discs from one
program, each with a data track and a 4-second audio track of known samples (a played track, played twice
with its level halved, paused and stopped, a data read while it plays, two controls: no level, no play, and a
track repeated twice with a Reset Selector in its third pass, when the CD block's reports carry the repeat
count in CR1's low byte: its reply must read as success, #236).
The output is compared against the track's own bytes in the image, sample by sample, never against an earlier
output; and every run also checks the check, with real runs given the wrong expectations, each of which must fail for its
own reason. The commands' places in the audio are counted in fields, which the program records for each of its frames: the
read blocks its loop about ten with the console's seek (#1032):

```
python3 sdk/tests/cdda.py build/sdk
```

#### Its level, whole and by bands

No CPU reads the CD's sound, which goes straight to the SCSP; its DSP does, and measures it (#1005,
[`scsp/cd_level.h`](janus/libjanus/scu/bus/b/scsp/scsp/cd_level.h)): each channel's whole level and up to 10 bands', for
bars, lights or a game that follows its music.

```c
static const scsp_cd_level_band_t bands[4] = {
	{ .centre = 90, .width = 64 }, { .centre = 360, .width = 255 },
	{ .centre = 1440, .width = 1018 }, { .centre = 5760, .width = 4073 }
};
scsp_cd_level_t level;

scsp_cd_level_start(bands, 4, 23);   // after scsp_sound_init(); the mean of the last 23 ms or so
scsp_cd_level_get(&level);           // whenever it wants: level.left, level.right, level.bands[0..3]
```

A band is of both channels' mean, or of one with `.side = SCSP_CD_LEVEL_LEFT` or `SCSP_CD_LEVEL_RIGHT` (a DSP step more
for each side used); SGL's `SND_GetAnlHzVl` on libsgl is six of them, `high` the low notes' and `low` the high ones' as in
SGL, and `tests/sgl_level.py` checks it with sines that differ in each channel.

A level is the mean of the samples' absolute values, 0 to 32767: a sine of amplitude A gives 0.637 A whole, the same in a
band at its frequency, and 0.71 of that or near at the band's edges. It is the track's own, before `scsp_sound_cdda_level_set`.

What it costs: 15 of the DSP's 128 steps and 11 more a band; no sound RAM; nothing of the 68000's time; and of the SH-2's,
20,000 cycles to start and 400 a read, with 10 bands (the native's). The DSP runs one program, so there is no other effect while it
measures: the one started last has it (next section), and `scsp_dsp_stop()` takes it out. A program that doesn't call it links none of it.

The check, [`tests/cd_level`](tests/cd_level), native only: a disc whose tracks are sines of 1000, 4000, 40 and 7300 Hz and
a silence, each level against the arithmetic (2 A / pi, times the gain the band's formula has there); each track's levels
judged as another's, which must fail; and a second disc without the meter, whose sound must be the same sample for sample
and whose program must have none of it. `--keep <folder>` leaves the discs for a console: the levels are on the screen.

```
python3 sdk/tests/cd_level.py build/sdk
```

### An effect in the DSP

The SCSP's DSP runs a program of up to 128 steps at every sample, on what the slots send it: an echo, a reverberation, a
filter. A program brings its own, as the words of the DSP's registers, and [`scsp/dsp.h`](janus/libjanus/scu/bus/b/scsp/scsp/dsp.h)
loads it and connects it (#1019):

```c
extern const uint16_t echo_coef[2];     // COEF, MADRS and MPRO, from the program's tool or its file
extern const uint16_t echo_madrs[2];
extern const uint16_t echo_steps[8 * SCSP_DSP_STEP_WORDS];
const scsp_dsp_program_t echo = {
	.coef = echo_coef, .madrs = echo_madrs, .steps = echo_steps,
	.coef_count = 2, .madrs_count = 2, .step_count = 8, .rbl = 0
};
uint32_t ring;

scsp_sound_init();
if (scsp_sound_dsp_ring_take(&ring, echo.rbl, 0) == SCSP_SOUND_OK &&  // 16 KB, 186 ms, before the samples
    scsp_dsp_program_load(&echo, ring) == SCSP_SOUND_OK) {
	scsp_sound_dsp_send_set(0, 0, SCSP_DSP_LEVEL_MAX);               // slot 0's sound into MIXS 0
	scsp_sound_dsp_return_set(0, SCSP_DSP_LEVEL_MAX - 1, 0);         // EFREG 0 out in the middle, 6 dB down
}
```

A send is the slot's and stays whatever plays there, `scsp_sound_play`, a feed or a song's voice; the slot's direct sound is
heard as before. Nothing holds the sum of what goes in by one MIXS: two slots at full level need a send of 6, four one of 5
(ST-077-R2 p. 84). To change one effect for another, the returns go to 0 first, since the outputs aren't right while the
steps are written (p. 81). A program without the driver uses `scsp_dsp_program_load` the same, and writes ISEL, IMXL, EFSDL and
EFPAN in the slots' words itself (`scsp/slot.h`).

A program is written in text and assembled by `satscsp` ([`tools/scsp_dsp/README.md`](../tools/scsp_dsp/README.md),
#1240): in CMake, `saturn_add_scsp_program(<program> echo.scsp)`, and in C, `static const scsp_dsp_program_t echo =
ECHO_PROGRAM;`.

The ring is cleared with the program's `ring_silence` (#1238): 0 for one that keeps words as they are (NOFL),
`SCSP_DSP_RING_SILENCE_FLOAT` for one that keeps floats, where 0 is half of full scale;
`scsp_dsp_program_ring_silence_get` reads it from the steps of one that doesn't say. TEMP and MEMS are cleared too.
What the outputs held stays until a step writes them. The check of this, [`tests/dsp_silence`](tests/dsp_silence),
native only:

```
python3 sdk/tests/dsp_silence.py build/sdk
```

**The DSP runs one program: the one loaded last has it.** Loading an effect takes out the CD's level meter, and
`scsp_cd_level_start` takes out the effect.

What it costs: the ring's sound RAM, 16 to 128 KB, and up to 8 KB more to reach the boundary it starts at; nothing of the 68000's
time; and of the SH-2's, the load, which clears the ring.

The calls refuse a part longer than its registers, a ring off its boundary or past sound RAM, and a program that writes sound
RAM and says it has no ring. They don't follow the addresses a step works out by itself.

The check, [`tests/dsp_effect`](tests/dsp_effect), native only: every refusal; the registers read back; and an echo, whose
sound on the left must be the right's 1000 samples before by a half, sample by sample, and then another's 12,000 before by a
quarter, which the shortest ring doesn't hold. With the send at 0, the DSP stopped, or in the control disc, which loads
nothing, the left is silent. Its [`echo.h`](tests/dsp_effect/echo.h) has the eight steps, to start from. `//?` No console has
run it, and the manual has no table of a step's bits: they are the native's, which runs the commercial games' programs.

```
python3 sdk/tests/dsp_effect.py build/sdk
```

### A SAROO's switch to the console's own drive

A program run from a SAROO reads its disc image from the SD card through the SAROO's own CD block; the console's
own drive and CD block sit behind it, held by the SMPC's CDOFF since the SAROO's menu started. Janus hands the bus
between them (#902), from [`saroo.h`](janus/libjanus/scu/bus/a/cs2/saroo/saroo.h), included by `janus.h`:

- `bool saroo_detect(void)`: the SAROO's ID register at 0x25807000 reads 0x5253 (`SAROO_ID_CODE`).
- `int saroo_cd_block_console(void)`: clears bit 15 of the SAROO's control register (0x25897004), which hands the
  A-bus's CD block, and the CD audio into the SCSP, to the console's own block, and keeps the register's other bits,
  so the 4 MB RAM cartridge on CS0 stays as it is; then `cd_block_on()`.
- `int saroo_cd_block_saroo(void)`: `cd_block_off()` on the console's block, bit 15 set again, a Get Status written
  straight to CR1-CR4 when the SAROO's CMOK is down, then `cd_block_on()` on the SAROO's block. The SAROO's FPGA
  clears its own HIRQ on every write the console's block gets and its microcontroller drops those commands, so its
  CMOK stays down until a command is answered: without the Get Status `cd_block_init()` waited for it forever, and the
  console run stopped there after the music CD had played (#903).
- Both return `SAROO_ERROR_ABSENT` with no SAROO in the slot, and touch nothing then; else `cd_block_on()`'s return.
- `void cd_block_off(void)` and `int cd_block_on(void)`
  ([`cd-block.h`](janus/libjanus/scu/bus/a/cs2/cd-block/cd-block.h)): CDOFF holds the block; `cd_block_on()` sends
  CDON when the block reads held (FFFF), waits for its signature, runs `cd_block_init()`, waits until the drive
  settles, and after a CDON runs Auth Device (E0H) again: a block that came up from CDON gives no data sector until
  then (measured on the console, #651). It waits for CMOK, bounded, before `cd_block_init()`, which waits for it with
  none. It returns 0, `-CD_STATUS_NO_DISC` or `-CD_STATUS_OPEN` with no disc, or `CD_BLOCK_ERROR_TIMEOUT` when the
  block, CMOK, the drive or Auth Device didn't come in their bounds. With an original
  disc the console took about 8 s (#651).

The facts come from the SAROO's own source, tpunix/SAROO (`Firm_Saturn/main.h` and `cdblock.c`, `FPGA/SSMaster.v`,
`Firm_MCU/Saturn/saturn_cdc.c`), read as a manual, and from the console (#234, #280, #651).

One block at a time: while the console's drive has the CD block nothing reads the SD, the program's own files
included (`fopen()` reads the console's disc then). A program loads what it needs into RAM or the 4 MB cartridge
before it switches, and switches back to read the SD again.

```c
if (saroo_detect() && (saroo_cd_block_console() == 0)) {
	// The console's drive has the block: its CD audio, in stereo at the loudest level.
	scsp_sound_cdda_level_set(SCSP_SOUND_CDDA_LEFT, SCSP_SOUND_CDDA_LEVEL_MAX, SCSP_SOUND_CDDA_PAN_LEFT);
	scsp_sound_cdda_level_set(SCSP_SOUND_CDDA_RIGHT, SCSP_SOUND_CDDA_LEVEL_MAX, SCSP_SOUND_CDDA_PAN_RIGHT);
	cd_block_cdda_play(CD_BLOCK_CDDA_TRACK_AUDIO_CD_FIRST, CD_BLOCK_CDDA_TRACK_AUDIO_CD_FIRST, 0);
	// ... the music plays
	cd_block_cdda_stop();
	// The SAROO's block again: the SD's files read again.
	saroo_cd_block_saroo();
}
```

The test is [`tests/saroo_cd`](tests/saroo_cd), built and run by `tests/saroo_cd.py`, which writes the disc's data
file `PATTERN.BIN` (64 KB of a known pattern) and an audio track 2. On the native, which has no SAROO, it checks:
`saroo_detect()` 0 and both calls refused with `SAROO_ERROR_ABSENT`; the file read before and after; the TOC (track 1
data, track 2 audio); `cd_block_cdda_play(0, ...)` out of range, `(1, ...)` refused as data, `(2, ...)` plays;
`cd_block_off()` leaves CR1-CR4 and HIRQ at FFFF; `cd_block_on()` brings the block back with its drive at PAUSE or
STANDBY, a second `cd_block_on()` with the block up returns 0, and the file reads again after it. On the native
(saturn-chevoz 9c0e5bd, the console's drive, US BIOS 1.01a, 21-12-2026, saroo_cd 0.1.1) every check holds: the
first PLAY 1 field after the play (2 in 0.1.0, which drew the page less often), `cd_block_on()` back in 305 fields
with the drive at PAUSE on FAD 150, the second in 1 field. Its control: without the Auth Device after CDON, the file
read after `cd_block_on()` never ended. An audio CD's track 1 itself is the console's to show: the native can't change
its disc while it runs (cheviman/saturn-chevoz#299).

On the console (US Model 2, SAROO, a two-track music CD in its drive, 21-12-2026, #903), saroo_cd 0.1.1 ran every
step and track 1 was heard:
- `saroo_cd_block_console()` returned 0 in 660 fields (11 s), with the control register at 3000 and the drive
  paused at FAD 150.
- The TOC read track 1 as audio (`t1 010000B7`).
- `cd_block_cdda_play(1, 1, 0)` returned 0. The first PLAY came 10 fields later at FAD 184, and the drive was at
  FAD 1299, still in track 1, 900 fields on.
- `cd_block_cdda_stop()` left it at STANDBY.
- `saroo_cd_block_saroo()` returned 0 within a field, with the control register at B000 and HIRQ 0DC1 (CMOK up).
- The file read whole from the SD before and after.

0.1.0, without the Get Status in `saroo_cd_block_saroo()`, played the music and then stopped in that call: that is
its control.

saroo_cd 0.1.2 and 0.1.3 (21-12-2026, #903) hand the block over twice in a run, six runs with a disc in the drive:
- With a music CD, the signature came 26 fields after CDON every time, and the drive paused 222-597 fields after it.
  `saroo_cd_block_console()` returned 0 in 236-660 fields. Auth Device ended within a field.
- With a game disc, it returned 0 in 522-526 fields. The drive paused at 218-222, and Auth Device ended 251-260 fields
  after it was sent.
- With the drive empty, it returned FFFFFFF9 (no disc) in 216-217 fields.
- `saroo_cd_block_saroo()` returned 0 within a field with the drive playing, and the drive kept spinning under CDOFF.
- In 2 of the 6 runs the console's drive never left BUSY (Get Status 00FFFFFF). Both hand-overs of the run returned
  `CD_BLOCK_ERROR_TIMEOUT` after 926 fields, and 0.1.3's watch read BUSY 1800 fields more. In one more run the first
  hand-over came up and the second stuck. That is #909.
- 0.1.3's library stopped the drive before CDOFF. Its second run still stuck from the first hand-over, and 0.1.2's run
  with the drive playing at CDOFF passed, so the stop was taken out.

```
python3 sdk/tests/saroo_cd.py build/sdk
```

The console's run sheet (#902):

1. Build the disc, and copy `saroo_cd.cue`, `saroo_cd.iso` and `saroo_cd-01.bin` (track 2) from
	`<folder>/build` into a folder of their own on the SAROO's SD card:

	```
	python3 sdk/tests/saroo_cd.py build/sdk --keep <folder> --build-only
	```

2. A US Model 2 with the SAROO in the cartridge slot, a music CD in the console's own drive, lid closed. Power the
	console off and on before each run, and note it: whether a stuck drive follows a reset is #909's question.
3. Start saroo_cd from the SAROO's menu. The back screen is blue while the steps run, the page fills in as each
	step ends and the line near the bottom names the step running. If the screen stays blue on one step, photograph
	it: the page shows every step before it. Since 0.1.2 (#903) the run goes:
	- track 1 plays for 15 seconds (it must be heard);
	- `B` takes the block back with no stop, and the music cuts there;
	- for 5 seconds the step reads `L: listen`: does the console's drive still spin (its motor's hum), or does it
	  spin down?
	- `C2` hands the block to the console's drive again (about 11 s of quiet), then `S` stops it and `B2` takes it
	  back.
4. When the back screen turns grey the steps are done: photograph the whole page.
5. What the page should read:
	- `ID 5253 detect 1 path 1`; `ctrl B000` and `P0 FFFFFEFE` (the SAROO's disc's track 1 is data).
	- `F0`, `F1` and `F2` `00010000 bad 00000000 0902C0DE`.
	- `C 00000000` with `ctrl 3000` and a status of 01 or 02 (PAUSE, STANDBY); under it `sig`, `pause` and `efls`,
	  the fields since the call at which the signature, the drive's first PAUSE or STANDBY and Auth Device's end came
	  (-1 never). The signature came 24-25 fields after CDON in #280 and #651: that is the trace's control. The
	  status row ends `w -1 FFFFFFFF`: since 0.1.3 a hand-over that times out is watched for up to 1800 fields more,
	  and `w` is the fields until the drive left BUSY (-2 never), with Get Status then (#909).
	- `T 00000000` with `t1` beginning 01, not 41 (audio); `P 00000000`, a play value that is not FFFFFFFE and a first
	  status beginning 03 (PLAY).
	- `B 00000000` and `B2 00000000`, each with `ctrl B000` and an `h` (HIRQ) whose last digit is odd (CMOK up).
	- `C2` as `C`, with its own trace; `S 00000000`.
	- `done 53524344`. The control register's values are those #234 read.
6. Three more runs, the same disc each time:
	- With the drive empty and the lid closed, `C` and `C2` read FFFFFFF9 (no disc), and their field counts are how
	  long the drive takes to find it has none.
	- With the lid open, they read FFFFFFFA (open).
	- With a game disc in the drive, `P` reads FFFFFEFE (its track 1 is data).
	In every one `T`, `P` and `S` stay FFFFFFFF where `C` failed, and `B`, `F1`, `B2` and `F2` still run.
7. The photos go to #903.

### A SAROO's 8 MB of RAM

A SAROO has 8 MB of RAM more, right after the 4 MB cartridge's last byte (#1062): `CS0(0x00800000)`, 0x22800000
uncached. Its FPGA's source calls them free space (tpunix/SAROO, `FPGA/SSMaster.v` at the tag v0.9). `saroo.h` finds them
and gives them, with what `dram_cart_init()` finds left as it was:

- `bool saroo_ram_init(void)`: looks for the SAROO's ID first, and without it writes nothing. With it, writes and reads
  back a word for each address line and the last one, and leaves every word as it was.
- `void *saroo_ram_area_get(void)` and `size_t saroo_ram_size_get(void)`: the area and its bytes; NULL and 0 when it isn't
  there.
- `bool dram_cart_heap_saroo_add(void)` (`<mm/dram_cart_heap.h>`): the RAM cartridge's heap with these 8 MB. Called once,
  after `dram_cart_init()` and before the heap's first call. With the 4 MB cartridge the heap is one range of 12 MB, so
  a block may be larger than 8. It is never done by itself: only a SAROO has this memory, and a program must run
  without it.

```c
#include <mm/dram_cart_heap.h>

extern void *level;

dram_cart_init();
if (dram_cart_heap_saroo_add()) {
	// 12 MB: every level's music and pictures at once
	level = dram_cart_malloc(6 * 1024 * 1024);
} else {
	// 4 MB or less: a level at a time, from the disc
}
```

It is storage: the A-bus reads some 4 MB a second, too slow for code or for data in a loop. `//?` The area has not been
used on a console yet: that the released firmware 0.9 is that source, and that it leaves these 8 MB alone while a program
runs, is what the disc below asks.

`tests/dram_cart` checks the detection and the heap on the PC (built as said further down, with the RAM cartridge
detection's): other IDs, address and data lines missing, writes lost and an open bus are not found, and nothing is
written without the ID. The disc is [`tests/saroo_ram`](tests/saroo_ram). On the native, which has no SAROO, `saroo_ram.py` checks that it says
`NOT THERE` with a 4 MB cartridge, a 1 MB one and none; that `saroo_ram_known`, all its steps with the 4 MB cartridge's
upper half in the place of the 8 MB, ends in `PASS`; and that `saroo_ram_known_plant`, the same with a wrong word put in
what it tests, ends in `FAIL` with that word's address and the address it belongs to:

```
py sdk/tests/saroo_ram.py build/sdk/tests/saroo_ram
```

The console's run sheet (#1062), on a US Model 2 with a SAROO on its stock firmware 0.9:

1. Write down the SAROO's board version and its firmware's. Copy `saroo_ram.cue` and `saroo_ram.iso` from
	`build/sdk/tests/saroo_ram` into a folder of their own on the SAROO's SD card, its first character used by no other
	folder there. The SAROO's cartridge must be its 4 MB RAM one, the default.
2. Start it from the SAROO's menu: `saroo_ram 0.1.0 (#1062)`. The back screen is blue while it runs, some five minutes,
	three of them at `held 180 s, the CD reading...`. Touch nothing.
3. When the back screen is green, red or grey, photograph the whole page. If it stays blue on one line for more than
	five minutes, photograph that: the page shows every step before it.
4. What the page should read:
	- `SAROO ID 5253 yes, control B000`; `RAM cartridge: 4096 KB at 22400000`; `saroo_ram: there, 8192 KB at 22800000`.
	- The controls: `control, known 4096 KB: wrong 0` and `a wrong word put at 22600000: found`. Without both, no other
	  line counts.
	- `8M idle: wrong 0 inverse 0`, and under it the 4 MB and the SAROO's own area (a sample, only read) as they
	  were: `wrong 0` and `own: changed 0 ours 0`. `moving` counts the sample's words that changed by themselves before
	  the test.
	- `write a long` and `read  a long`: CPU cycles a longword in the 4 MB and in the 8, which should be equal. They are
	  not part of the verdict.
	- `8M, the CD reading: wrong 0`, with the slave reading the disc and the 4 MB without stopping; ` wrong 0` after
	  the three minutes; `slave: ... 4M wrong 0`; ` CD: other data 0, error 0`. `changed` may be other than 0 here, the
	  firmware's own work; `ours` may not.
	- `heap: SAROO's in, 6 MB block yes: ok`, and `PASS` on green.
	- `FAIL`, on red, comes with the first wrong word: `1st:`, the step and the address; what it had to hold and what was
	  read; what a second read gave; and the address the value belongs to (0 when it is none's), which tells a mirror.
5. A second run after a power cycle, photographed too.

### The CD block's registers, asked of the console

[`tests/cr_latches`](tests/cr_latches) asks the console's own CD block how its CR1-CR4 and its address decode behave
(#234): the native keeps what the host writes there apart from what it reads (#232, from Mednafen and SAROO's FPGA, not
from the console), and SAROO's notes say the block decodes A5-A2, not A1-A0. With SAROO in the slot the disc first
hands the A-bus back to the console's block as SAROO's firmware does (SAROO's control register with its enable bit
cleared, then the SMPC's CDON); with no SAROO it leaves the block as it is, and the screen's second line says which
path it took. Then three rows, each value on the screen: CR1 after the host wrote 0x1234 to it ("2 sets" or "1 set");
#232's race, Get Hardware Info's CR1-CR3, a periodic report, CR4 ("answer" or "reject"); and the decode, word reads
at 0x2589001A, 0x2589001E and 0x25890026, a longword read at 0x25890018 and two misaligned writes at 0x25890027 and
0x25890025, each with CR1-CR4, HIRQ and its address errors after it. The disc judges nothing: its back screen is grey
when done, and the console's answers go to #234. Built as a project (its CMakeLists.txt says how);
`tests/cr_latches.py` builds it, runs it and prints the rows. Its control is the emulator before 27f6f86, one set of
latches, where rows 1 and 2 come out "1 set" and "reject". With `--keep <folder>` the disc stays in `<folder>/build`,
for the console's SAROO.

```
python3 sdk/tests/cr_latches.py build/sdk
```

### A data read with no Auth Device, asked of the console

[`tests/cd_auth`](tests/cd_auth) asks the console's own CD block whether it hands a data sector to its filters before
any Auth Device (E0H) (#651): the boot ROM 1.003 never sends one, and the native and Mednafen give it no sector. With
SAROO in the slot the disc first hands the A-bus back to the console's block, as cr_latches does; on every path it
then turns the block off and on (CDOFF, CDON), so the block comes up from reset with whatever disc its drive holds and
nothing sent to it, as when a boot ROM starts. On a console that disc is the one in the console's own drive, an
original Saturn disc for the control to pass. Then the read 1.003 makes, command for command (Reset Selector, Initialize
CD System, Set CD Device Connection to filter 0, Play from FAD 150 for 16 sectors, Get Sector Number on partition 0),
the first sector's first bytes when one arrived, and Get Auth Status; the same read once more, as 1.003 reads again;
then the control: Auth Device and the same read, which must leave 16 sectors whose first bytes are
"SEGA SEGASATURN ". The disc clears DRDY before each transfer and keeps HIRQ there: 0.1.0 didn't, and on the console
it read its control's bytes before the sector was there. The screen shows each pass's sectors, its
first bytes and the auth type; the back screen is grey when done. `tests/cd_auth.py` builds it, runs it, prints
every step and judges only the controls (the SMPC's answers and the control pass). With `--keep <folder>` the disc
stays in `<folder>/build`, for the console's SAROO. On Mednafen the disc can't ask its question: Mednafen's CDOFF and
CDON leave its CD block as it was (a TODO in its `cdb.c`), so the read finds the BIOS's Auth Device still in force. A US Model 2's own block answered as the native does (0.1.0 and
0.1.1, 10-12-2026): no sector and auth type 0 without Auth Device, twice, and 16 sectors after it
(`docs/decisions.md`, #651).

```
python3 sdk/tests/cd_auth.py build/sdk
```

### Reads the console's own drive stopped

[`tests/cd_reads`](tests/cd_reads) asks why Janus's reads stopped after a few sectors on a CD-R in the console's own
drive while the native read them all (#821: the music sample, `audio_stream`'s reads and late discs, `compress`). It
reads a pattern file, `PAT.BIN`, whose every 32-bit word names its sector and its place in it, four ways: J, Janus's
own calls in `cd_block_sectors_read()`'s order; C, the same play with the transfer done by the disc (DRDY cleared
with a plain write, DRDY alone waited for and timed on the FRT); R, #652's case, a play again from the same start
while the first still reads; S, `codec/stream.c`'s read again (halt, Reset Selector, play from the next sector).
Every wait has a limit, so a pass that stops shows the command it stopped at instead of hanging the console. The
screen shows each pass's sectors in the order they came (FF a sector not whole) and the back screen turns green when
done. `tests/cd_reads.py` writes `PAT.BIN`, builds the disc, runs it and prints the passes; it judges only that the
disc ran and found its file. On the native J, C and S take sectors 0 to 31 in order and R takes 0 to 8 and then 0
to 23 again. With `--keep <folder>` the disc stays in `<folder>/build`, for a CD-R.

```
python3 sdk/tests/cd_reads.py build/sdk
```

### A Play again from the same start, and when the block answers WAIT

Two probes of the console's own CD block share [`tests/cd_probe`](tests/cd_probe): its pattern file (cd_reads'), the
commands with their answers, the field and FRT clocks and the record. [`tests/cd_replay`](tests/cd_replay) (#652)
plays N sectors and plays again from the same start while the first play still reads, as Daytona USA's loader does
(#365): CTL is cd_reads' pass R, whose answer the console gave on 15-12-2026 (0 to 8, then 0 to 23 again) and is the
control; D8, D4, D1 and D0 are the loader's own sequence (Get CD Status, Set CD Device Connection 0, the second Play
with the sectors held not deleted, then each sector by Get Sector Data, End Data Transfer and Delete Sector Data);
NEXT plays again from the sector after the held ones; FAR is Daytona's race load, the drive paused 12,762 sectors past
the file (in `ZFILL.BIN`, zeros the disc holds after `PAT.BIN`), with Get Sector Number once a field and the second
Play after the first poll that holds a sector. The screen shows each case's sectors as runs, the second Play's answer
and the FRT ticks to the sector after it, and FAR's polls. [`tests/cd_wait`](tests/cd_wait) (#834) sends Get Then Delete
Sector Data and End Data Transfer at chosen moments (nothing in the partition, after the play ended, as it ends, as
`codec/stream.c` takes a sector, and at eight phases of the sector period after CSCT, the period measured by the disc
itself), and at `codec/stream.c`'s pace (two back to back with the partition 32 deep, its ranges played again with
32 still held), sends each again while it is answered WAIT and shows the WAITs, the longest run and the first WAIT's
registers; END and BE, after the play ended, are the controls, where the console answered none. Its 0.1.0 got no WAIT
anywhere on the console (16-12-2026), so 0.2.0 adds stream.c's pace, where the console answered none either; END and
PEND also show the FRT ticks from the last sector to PEND (12,457 and 12,465 on the console). cd_wait.py judges every
case by those answers. `tests/cd_replay.py` and
`tests/cd_wait.py` build and run them on the console's drive. cd_replay judges every case by what the console's block
did on 16-12-2026: a play again from the same start seeks back to it, keeps the sectors already in the buffer and
delivers its count from the start again, answering BUSY with the FAD the pickup had reached; how many sectors land
before the second Play and how long the seek takes are printed beside the console's, not judged (#833). FAR is judged
by the console too: its far seek held all 16 polls (BUSY, BUSY, then SEEK) with no sector, so the second Play never
went out; the native passes it once #833's seek takes that long.

```
python3 sdk/tests/cd_replay.py build/sdk
python3 sdk/tests/cd_wait.py build/sdk
```

### The sound on a console

[`tests/sound_console`](tests/sound_console) is one disc that plays everything above, part by part, for a console
(#13): the pcm sample's two tones (centre, half as loud, the left alone, the right alone, the 8-bit one, both at
once on their own sides), the stream sample's melody through its ring, an audio track whose left channel is a low
tone and its right a high one (each on its side, then slot 16 alone, then slot 17 alone, which tells by ear which
slot carries which channel), and the song test's .mid and .sf2 as written and 1.5 times as fast. The screen lists
the parts, marks the one playing, says what the speakers should give, counts down to the next, and shows the
driver's commands sent, executed and refused and the CD block's status; the back screen's colour is the kind of
part, blinking while frames come. At the end every part says "ok" when its commands were taken, executed and none
refused ("complete! page 1 of 1").

`sound_console.py` writes the audio track, builds the disc and runs it on the native emulator (native only: it
reads `chevoz_headless --scsp-keys`, #200), and checks the audio part by part against the parts' kinds the program
writes into VDP2 VRAM: silence, a centred sound, half the amplitude (TL 10H), one side alone (DIPAN 0FH and 1FH),
each tone on its side and the CD's channels by their pitch (Goertzel), all from the tones' and the track's own
periods and the manual, never an earlier output; and every run also checks the check, with the run's own audio
given the wrong expectations (eight controls). With `--keep` the disc stays: its `.cue`, `.iso` and
`sound_console-01.bin` go into the SAROO's `ISO` folder as they are.

```
python3 sdk/tests/sound_console.py build/sdk --keep build/sound_console
```

### A PC on the serial line

`pc_link.h` (#1076) is a server for a PC on the other end of the master's SCI: the PC reads and writes memory and runs a
program, with ssshell or anything else over libssusb. `samples/pc_link` is a disc that only waits for it.
[`../docs/pc-link.md`](../docs/pc-link.md) is the protocol, the rates with their error, and what may be written. The log
and stdout don't go out by themselves while the server is open: they wait in memory and the PC asks for them (#1080),
which `janus reload` does as it watches and `janus log --port COM5 --speed 52488` does alone. A program that logs much gives
them a buffer, `pc_link_config_t`'s `log`.

With it, an asset changes on a program that is running (#28): `saturn_add_asset(... RELOAD)` makes its data writable,
`pc_link_assets_set()` registers it, and `pc_link_asset_changed()` tells the program to put it in VRAM again
(`samples/reload`). On the PC, in the project's folder:

```
janus reload --port COM5 --speed 52488
```

It watches the assets' files, and sends each one that changes. An asset whose size or layout is another, or that the
program doesn't register, isn't sent, and it says why. For the emulator, `--port tcp:<port>`, the one `--sci-port` says.

[`tests/pc_link`](tests/pc_link) runs the server on the PC, with every fault of the line, and breaks it one rule at a time.
The others are the PC's side against the emulator (saturn-chevoz#348's `--sci-port`), and
`tools/tests/reload_test.py` is `janus reload` with no emulator. **No run on a console yet** (#92 is the cable):

```
cmake -S sdk/tests/pc_link -B build/pc_link
cmake --build build/pc_link --config Release
ctest --test-dir build/pc_link -C Release --output-on-failure
py sdk/tests/pc_link_disc.py build/sdk
py sdk/tests/pc_link_disc.py build/sdk --rates
py sdk/tests/reload_disc.py build/sdk --janus build/tools/janus
py sdk/tests/pc_link_gdb.py build/sdk --stub <gdbstub.bin> --gdb <sh2eb-elf-gdb>
py sdk/tests/console_mcp.py build/sdk --janus build/tools/janus --stub <gdbstub.bin>
```

**gdb on that line** (#91): `pc_link_gdb_start()` takes the stub's binary, which the program brings, and gdb attaches to the same
port ([section 8](../docs/pc-link.md#8-gdb-on-the-same-line)). `tests/pc_link_gdb.py` compares its answers with the ones of
the emulator's own gdb server, at the same place of the same program.

**An agent's tools on the console** (#900): `janus run --mcp --port COM5 --speed 52488` is an MCP server with the emulator's tool
names, for the program that runs there ([section 9](../docs/pc-link.md#9-an-agents-tools-on-a-console)).
`tests/console_mcp.py` asks it and the emulator's own server the same questions. Its `screenshot` composes the frame on the PC
(#1090); `tests/console_picture.py` holds it against the emulator's, dot for dot, and changes a register for its control.

### What the SCI sends

The native emulator writes every character the SH-2s' serial port (SCI) sends: `chevoz_headless
--sci-out <file>`, one line `<frame> <master|slave> <cycle> <byte>` each, the cycle the character's last
stop bit ended on that CPU's counter (#149). A program's serial output, the SDK's own included (#26),
is checked against that file. The check of the emulator itself, [`tests/sci`](tests/sci): the master sends
a known text at 9600 bit/s and then at 600, the slave another at 9600, and the file holds both texts once,
each character exactly one character time after the one before, the time the SH7604 manual's bit-rate
formula gives; the control, the same disc with the transmitter never enabled (TE), sends nothing. A third disc is
the SDK's log (#1079): at 320 dots and at 352, on both CPUs, its rate must be within 1.5% of 9600 bit/s of that
clock, and a line still going out when the program changes the width must come whole. The native emulator only:
htmlsaturn stays as it is.

```
python3 sdk/tests/sci_out.py build/sdk --emulator native
```

Most of a check's frames come after its program has printed its last line (#621): `chevoz_headless --sci-until
<line>`, with `--sci-out`, stops the run at the end of the frame in which either CPU's SCI sends that line whole,
the frame count only a cap, and a `HEADLESS: --sci-until:` line on stderr says whether the line or the cap ended it. It is the
same run cut sooner, so what came before is the same, cycle for cycle. The checks that read nothing but the SCI's
file pass their program's last line (`tests/sci_project.py`'s `until_args`); a check that reads the last frame's
picture or a dump keeps its frames, and so does any check on htmlsaturn, which has no such option. With
`SATURN_SCI_UNTIL=off` in the environment every run goes to its frame count, as before: the other side of the
comparison that shows a check prints the same both ways. `sci_until.py` runs the SCI disc with its fixed frames and
then cut on the master's line and on the slave's: each cut run must end in the frame the line came in, its file the
fixed run's up to there; its control, a line the program never sends, must run to the cap and say so:

```
python3 sdk/tests/sci_until.py build/sdk
```

A last line that isn't one exact text is still a wait (cheviman/saturn-chevoz#257): `until_args` takes
`sci_project.Prefix(start)` for a line that ends on the values the program measured (`--sci-until-prefix`), a tuple
for lines that come in a row on one CPU (`--sci-until-then`: Unity's summary and then its verdict, as `cjson.py`
waits for, since `json_patch_tests` prints `OK` for each case), and several waits for a program whose CPUs race to
their ends, the run stopping when every one has come (`cxx_runtime.py`, `stack.py`'s `stack_slave`).
`field_length.py`, `stack.py`'s eleven discs, `cxx_runtime.py` and all of `cjson.py`'s discs stop on their last
lines this way.

### The SH-2's exceptions, on the console

[`tests/sh2_exceptions`](tests/sh2_exceptions) is a disc for the console as much as for the emulator (#161): it runs
the cases of `emu/tests/sh2/exceptions.cpp` (table 4.6's address errors, the DMAC's, undefined code alone, in a delay
slot and after each delayed branch) with its own handlers, plus a TRAPA control and the two the SH7604 manual leaves
open (the PC stacked for a fetch at an odd address, PREF @Rn), and prints one row per case: vector, stacked PC,
stacked SR and how far R15 dropped, in hex at 352 x 224, with a checksum; a second page, every 8 seconds, shows how
many instructions ran after each case's trigger before its exception, and a third the questions 0.3.0 asks the console
(#162, #164); pages 4 and 5 show rows 53-82, what a misaligned word or longword reads and writes on the bus (#233:
high work RAM cache-through and cached, low work RAM), each with the bytes around the access, R3 and that count. It
judges each row against the manual, or the console where it measured otherwise (the late address errors of rows
08-17, and rows 53-82 since 0.5.0, by the photos of 0.4.2), with `*` not as expected and `?` a part left open, and
paints the back screen green when every judged row is as expected, red otherwise; the frame check looks at that
colour. The control, `sh2_exceptions_control`,
expects TRAPA's vector one off, and must fail. The whole program is the first read file, so it makes no CD reads after
boot. On the console, a photo of the screen is read against the native's frame.

```
python3 sdk/tests/framecheck.py build/sdk/tests/sh2_exceptions/sh2_exceptions.cue sdk/tests/sh2_exceptions/expected.json
python3 sdk/tests/framecheck.py build/sdk/tests/sh2_exceptions/sh2_exceptions_control.cue sdk/tests/sh2_exceptions/expected.json
```

### A write that takes an address error, on the console

[`tests/sh2_write_error`](tests/sh2_write_error) is a disc for the console (#364), on `sh2_exceptions`' harness: where
a longword write that takes a CPU address error lands and what runs after it, the questions libsgl's `slCloseEvent`
leans on (`spec/sgl/event.md`'s s9: SGL's write at 0xa5a5a5a9, and no second write). Each row fills three longwords
with 80818283 84858687 88898A8B, makes its write (C1C2C3C4) at the middle one, and shows the vector, R6 (how many of
the three ADD #1,R6 after the write ran) and the three longwords as its own vector 9 handler read them back, then puts
them back. `W` is high work RAM through the cache-through partition, `S` sound RAM at 0x25A5A5A8; `+n` (or `n`) the
write's offset into the middle longword; `SL` the write in a BRA's delay slot; `2ND` a second longword write
(D1D2D3D4) four bytes on right after it, `SL2` both, the second at the branch's target, as the plain C `slCloseEvent`
compiled; `S9` s9's own address, 0xA5A5A5A9; 14 `S1 SL2L` and 15 `S9 SL2L`, rows 12 and 13 read back two frames after
the handler; 16 `S9A LW` and 17 `W9A LW`, an aligned write through the 101 partition, to 0xA5A5A5A8 and to high work
RAM; 18 `W1 2NDH`, 2ND with the first write in the second half of its fetch longword; 19 `W1 SL2H`, SL2 with both
writes in one fetch longword; 20 `W1 SLR`, a longword read in a slot; 21 `W1 2NDA`, the faulting write, then an
aligned write that doesn't err. Version 0.3.0 (after the photos of 0.1.0 and 0.2.0, 08-12-2026) judges every row by
the console's rule: sound RAM takes a misaligned longword as two words from the address with A0 dropped; the 101
partition's writes reach no memory; R6 is 1, one more when the faulting access is first in its fetch longword (A1
clear) and in a delay slot or followed by an access of its own (rows 09-10, 19 and 21), the instruction after it
counted among those that ran.
The `SUM` line ends with `SCAN BB AA FFFFFFFF`: how many times C1C2C3C4 sits (as two words) in
sound RAM, VDP1 VRAM, VDP2 VRAM and low work RAM before the rows (BB) and after them (AA), and the first address after
them that held none before (on the native the BIOS's sound driver leaves a byte ramp with C1C2C3C4 at 0x25A03848: BB 01;
the console showed BB 02 and AA 02).
The back screen is green when the judged rows are as expected; the control, `sh2_write_error_control`, expects
TRAPA's vector one off and must come out red. The rows go over the SCI too (`wr NN ...`), for the native.

```
python3 sdk/tests/framecheck.py build/sdk/tests/sh2_write_error/sh2_write_error.cue sdk/tests/sh2_write_error/expected.json
python3 sdk/tests/framecheck.py build/sdk/tests/sh2_write_error/sh2_write_error_control.cue sdk/tests/sh2_write_error/expected.json
```

On the console: burn `sh2_write_error.iso` (or put it in its own SAROO folder, with first characters no other folder
shares), boot it, and once the back screen is green or red (the scan takes a few seconds after the rows) take one
photo of the whole screen: the rows 01-21, the summary and the `SUM` line. A console that hangs shows `NN>` on the
row it hung on. Read each row against the native's frame of the same disc (framecheck's `out_png`), longword by longword.

### The interrupt hold after LDC, STC, LDS and STS, on the console

[`tests/sh2_irq_hold`](tests/sh2_irq_hold) is a disc for the console as much as for the emulator (#413): no
interrupt is accepted at the boundary right after LDC, STC, LDS or STS (each of the 24 forms the SH7604 manual's
table 4.10 names) nor between a delayed branch and its slot; the request is taken one instruction later. Each row puts
a request on that boundary, the user break of channel B (before the next instruction, or after the one under test)
or the division unit's overflow request pending when LDC lowers the mask, and prints the vector, where the PC was
stacked (`+0` at once, `+1` one instruction late) and R6, how many of the instructions after the boundary ran. The
controls put the same request after an ordinary instruction (NOP, MOV.L, a NOP in the slot), where it is taken at
once, or none that can be taken. Every row is judged against the manual and the back screen goes green, or red; the
control, `sh2_irq_hold_control`, expects row 01's NOP to hold, and must fail. The NMI and the IRL requests, which the
program cannot place to the instruction, are in `emu/tests/sh2/irq_hold.cpp` only.

```
python3 sdk/tests/framecheck.py build/sdk/tests/sh2_irq_hold/sh2_irq_hold.cue sdk/tests/sh2_irq_hold/expected.json
python3 sdk/tests/framecheck.py build/sdk/tests/sh2_irq_hold/sh2_irq_hold_control.cue sdk/tests/sh2_irq_hold/expected.json
```

### The division unit's overflow, on the console

[`tests/sh2_divu`](tests/sh2_divu) is a disc for the console (#519): which divisions set the division unit's OVF and
what DVDNTH, DVDNTL and DVDNT hold after them. Each row is one division with the interrupts masked: its number, a
label, OVF, DVDNTH, DVDNTL and DVDNT. Rows 01-03 and 13 fit, 04-08 are quotients from -2^31-1 down to -2^32-1, 09 is
2^31 / 1, 10 and 15 the manual's two negatives (10.3.3, p. 293), 11 -2^63 / -1, 12 H'80000000 / -1 in a 32/32
division, 14 and 15 rows 04 and 10 with OVFIE at 1. V1.0 ran on the console on 08-12-2026 (SUM 571865D6), and since
V1.1 every register of every row is judged against that run (`docs/decisions.md`, #519): the native that follows
the console turns it green with the same SUM. The control, `sh2_divu_control`, expects what the native gave before
(0b95bcd4's divider, SUM 025B1EED) and must come out red. The rows go over the SCI too (`dv NN ...`).

`sh2_divu_edges`, from the same `main.c`: rows 16-30, cases V1.0 didn't run, judged against the native's rule, which
the console then gave value for value (08-12-2026, SUM 95983909). Rows 16-18, a negative 64/32 dividend of exactly
-2^31 times a positive divisor, are where that rule and a quotient-range test (Mednafen's) disagree; its control,
`sh2_divu_edges_control`, expects the quotient-range test and must come out red.

```
python3 sdk/tests/framecheck.py build/sdk/tests/sh2_divu/sh2_divu.cue sdk/tests/sh2_divu/expected.json
python3 sdk/tests/framecheck.py build/sdk/tests/sh2_divu/sh2_divu_control.cue sdk/tests/sh2_divu/expected.json
python3 sdk/tests/framecheck.py build/sdk/tests/sh2_divu/sh2_divu_edges.cue sdk/tests/sh2_divu/expected.json
python3 sdk/tests/framecheck.py build/sdk/tests/sh2_divu/sh2_divu_edges_control.cue sdk/tests/sh2_divu/expected.json
```

On the console: burn the disc's `.iso` (or put it in its own SAROO folder, with first characters no other folder
shares), boot it, and once the back screen is green or red take one photo of the whole screen: the rows, the summary
and the `SUM` line. A console that hangs shows `NN>` on the row it hung on. A green `sh2_divu_edges` says the rule
holds on all fifteen rows; a red one marks the rows that differ (`*`), each to be read register by register against
the native's frame of the same disc (`--png`), and the SUM checks the reading (each register of each row XORed into
the sum rotated left by 5).

### The colour calculation ratio, on the console

[`tests/cc_ratio`](tests/cc_ratio) is a disc for the console (#169): which blend the VDP2 makes of each ratio
register value. ST-058-R2's ratio table (pp. 243-244) reads n as top : second = (31 - n) : (n + 1) in 32nds; the
native, as htmlsaturn and titan.c, as an 8-bit alpha of 255 - 8n with ratio 0 opaque. The two sit about 8 levels
apart on every patch. The disc sweeps 0, 1, 15, 16, 30 and 31 on NBG0 to NBG2 (three ratios a page, two pages of
600 frames, page + 1 white squares in the top left corner) and on the sprite (ratio registers 0 to 5), each patch
the top image over the back screen in two rows, white over black and black over white, in colour RAM mode 2 so
every top image is an exact 8-bit grey. NBG3 draws beside each patch, with no colour calculation, a strip of what
each reading predicts: the manual's on the left, the native's on the right (`cc_ratio.h` lists the numbers), and a
row of greys for the white balance. `cc_ratio.py` runs it on an emulator at a frame of each page and lists every
patch against the readings; it judges no patch, and fails when a strip, a grey, the back screen or a page isn't
what the program wrote. The control, `cc_ratio_control`, leaves every colour calculation off, and its patches must
be the top image; on the native its sprite patches of row A fail (#316: palette sprites in mode 2 lose 3 bits):

```
py sdk/tests/cc_ratio/cc_ratio.py build/sdk/tests/cc_ratio/cc_ratio.cue
py sdk/tests/cc_ratio/cc_ratio.py build/sdk/tests/cc_ratio/cc_ratio_control.cue --control
```

The pattern names are in VRAM-A0 and A1 only. The VDP2 reads them from two banks at most, one of A0 and B0 and one
of A1 and B1 (ST-058-R2 p. 33, Figure 3.3); version 0.1 used all four, and the console lost NBG0's and NBG1's.
`cc_ratio_swapped` breaks that rule on purpose, with NBG0 and NBG1 in VRAM-B and NBG2 and NBG3 in VRAM-A, to see on
the console which screens lose their pattern names. It is no measurement of the ratio. The console answered it
(04-12-2026, #342): the A bank of each pair loses, so NBG2 and NBG3 draw nothing, NBG3's page marker included. The
native does the same since #342, so the script sees no page and must fail with
`FAIL pages seen [], not all 2: move CC_RATIO_FRAMES_*`; a pass means the native reads four banks again:

```
py sdk/tests/cc_ratio/cc_ratio.py build/sdk/tests/cc_ratio/cc_ratio_swapped.cue
```

[`tests/scrn_sf_cc`](tests/scrn_sf_cc) is which dots of a screen are blended (#1139): `vdp2_scrn_sf_cc_mode_set` with a mode
on each NBG, by screen, by character, by dot and by the colour's MSB (SFCCMD, VDP2 manual, p. 245-247), each over the same
patch of eight cases on a blue back screen. `scrn_sf_cc.py` compares the register, and says of each case whether it must be
blended or whole. Its control, which never calls the function, must be wrong in the three modes that aren't the first:

```
py sdk/tests/scrn_sf_cc.py build/sdk/tests/scrn_sf_cc
```

### Pattern name reads in both banks of a pair, on the console

[`tests/pn_timing`](tests/pn_timing) is a disc for the console (#648). The VDP2 reads pattern names from two banks at
most in a cycle, one of A0 and B0 and one of A1 and B1 (ST-058-R2 p. 33). The first two discs (648a and 648b, photos of
10-12-2026 in `docs/decisions.md`) found what the console does when both banks of a pair read them:
- at different timings, every read is made;
- at the same timing, the A bank's screen draws nothing;
- at the same timing, the B bank's screen draws the page at the OR, or the sum, of the two pages' offsets, in its own
  bank for A1/B1.

The third disc (648c, 0.3.0) asks which of the two it is, and which bank the A0/B0 pair reads. It has thirteen cases, a
page of 8 s each (`pn_timing.h` lists them):
- the A1/B1 pair at T1 with six pairs of slots, where the OR and the sum differ;
- the A0/B0 pair at T1 with two pairs of slots;
- the adjacent timings T0 and T1, which the second disc had and no photo showed;
- controls: the pairs at different timings, one screen alone, and 648b's page 1.

Every case fills slots 1 to 6 of every bank (16 KB each) with a tag page. Each tag page is blank but for one block in a
grid: its bank's row and colour (A0 red, A1 green, B0 cyan, B1 yellow) and its slot's column. So the blocks on the
screen name the pages the screens read.

Its photos (10-12-2026, `docs/decisions.md`) answered both: the B screen draws the page at the OR of the two slots, never
the sum, and the A0/B0 pair reads B0, as A1/B1 reads B1. The adjacent timings lose nothing either way. `pn_timing.h`
now holds the console's answer for all thirteen cases.

The text (the disc, the case, its cycle pattern words, each screen's page, the grid's labels) and the case marker are
VDP1 sprites, which no cycle pattern touches. `pn_timing.py` runs the disc at a frame of each page and lists the pages
drawn beside what the two rules give: `or`, the native's, and `sum`. It fails when a case isn't the console's answer,
and, with `--rule`, when a case isn't that rule's. With `--png` it reads frames taken elsewhere, such as Mednafen's:

```
py sdk/tests/pn_timing/pn_timing.py build/sdk/tests/pn_timing/pn_timing.cue --rule or
```

### The console probes

`tests/console_probes` holds small discs, each asking the hardware one thing no manual or emulator settles. A disc's
answer is its text screen: one photo of it, once the back screen turns green, is the whole reading. Red means its own
controls didn't come out, and nothing else on the screen counts. `tests/console_probes.py` runs them on the native:
each must reach its end with its rows, and its `_control` disc, the same one with its reading spoiled, must fail.

    cmake --build build/sdk --target <probe>_disc
    py sdk/tests/console_probes.py build/sdk/tests/console_probes [<probe>...]

| probe | asks | on the native, 24-12-2026 |
|---|---|---|
| `dma_vdp2` | whether the SCU's DMA reads the VDP2 (#808): 8 KB of VRAM, colour RAM and the registers against the CPU's reads; the control is the 64 bytes of VRAM the console already read right. `ok` and `bad` are long words, `kept` the ones never written | every row `bad 0`: 19 ticks of 8 cycles for 64 bytes, 273 for 8 KB |
| `dma_vblank` | when a DMA level armed with the V-blank-in start factor starts (#814), on the three levels: the ticks after the blank at which IST, the level in DSTA and its end show, the handlers' ticks, and how many of four blanks a level armed once served; the control is a level that is on and never started | the level is working at the blank's first read and in the V-blank-in handler, ends 29 ticks after that handler, 4 of 4 blanks, all 480 bytes |
| `list_clear` | what the polygon that clears the frame buffer at a VDP1 list's head costs (#844): the same 32 squares with none, with libgame2d's of today (the rows the blank's erase doesn't reach), with one over the screen and with two, timed to CEF beside the V blank's length; the control is that the second one costs what the first did | cycles over none: 17,952 for rows 179 to 223, 89,120 for the screen; the blank is 66,632 |
| `srca_align` | which characters the VDP1 draws wrong off a 32-byte boundary (#965): 4-bit bank and lookup table, 8-bit and 16-bit, normal and scaled, at +0, +8, +16 and +24 bytes, read back from the frame buffer; the bad dots of 128, and for a bad case how many units of 8 bytes away each unit was read; +0 is the control. OutRunners' photos say the 16-bit row at +24 comes from 8 bytes before | 0 bad in every one |
| `hires_clear` | whether a draw can clear the frame buffer in 704 x 480 (#589): the words it leaves of a buffer filled by the CPU and its time, with the VDP1 as SGL has it there and with the 8-bit buffer of each field; 320 x 224 and a list with no clear are the controls. Then, 8 s each, a box going right over frames of two V blanks in 704 x 480, cleared by the list and not | 0 words left in every one; 415,456 cycles in 704 x 480, just under its field, against 90,176; the box alone, then a trail over red |
| `zone_cost` | what a profiling zone costs and whether the FRT gives its length (#712), on the master alone, the slave alone and both: a long word written to CS0, a zone's start and end, and `profile_zones`' three zones beside the cycles of the SH7604's table, which must be within 1 % | a write 1.5 cycles, an empty zone 2.0 to 2.3; the zones 24 cycles over the table's 64,000, 60,000 and 128,000 |
| `blocking_read` | a blocking read of 512 KB on the console's own drive (#915), and one `fread()` of the same file: the time, and the V-blank-in callbacks that ran while it waited. Burn it on a CD-R | 1,712 to 1,714 ms with 102 or 103 callbacks for the 102 fields it takes; 0 with the interrupts masked, the control; `fread()` 1,755 ms and 105 of 105 |
| `blocking_read_ask` | the same reads as Janus made them before #963, asking the CD block how many sectors are ready before each one, for the console alone: run it beside `blocking_read` | the same times, as its drive is slower than the program; 273 ms against 260 on a build of it with a drive seven times as fast, a SAROO's pace |
| `boot_size_113` to `boot_size_911` | from power-on to `main()` (#915) with a program of 113, 399, 604, 706, 808 and 911 KB, a colour each: film from the power light to the colour. CD-Rs for the own drive, or the SAROO for its own figures | `main()` at frame 849 up to 604 KB, then 865, 885 and 906; the biggest one's name with a small program, the control, at 849 |

### Each SH-2's cache, and what the other CPU writes

An SH-2's cache doesn't see what the other CPU writes (SH7604 hardware manual p.219), so a CPU that reads what the
other one wrote either reads it through the cache-through partition (`CPU_CACHE_THROUGH`, p.216) or purges the lines
first: `cpu_cache_line_purge` for one line, `cpu_cache_area_purge` for an area, which purges every 16-byte line the
area touches, from the one that holds its first byte to the one that holds its last, wherever in a line it starts
(#237), and `cpu_cache_purge` for the whole cache. The two that take an address take the cached one or the
cache-through one (#946). The check, [`tests/sh2_cache`](tests/sh2_cache): in each case the
slave reads X through its cache, the master changes X through the cache-through partition, and the slave reads it
again after the case's step: none (the old value: the control that the cache held the line), a line purge, the
cache-through partition, its cache off (the new value), and an area 8 bytes into the line before X's, 16 bytes long,
purged with libyaul's count (one line, so the old value; kept in the disc as the control) and with Janus's (two
lines, the new value); since 0.5.0 the line and the area purged by their cache-through address too (the new value; the
old one before #946). The disc shows each case against the console on the screen, green when every case is as the
console must give, red when one is not, yellow when the rest are open. htmlsaturn caches instruction fetches only,
so there the cases that need the cache to hold the line are open and the two counts show the same; the native's
cache holds data since #116 and gives every case the console gives, OFF_NEXT's old value included (a CCR write
lands one instruction late there too). On the console (SAROO, 28-11-2026) the two counts gave what they must, libyaul's
the old value and Janus's the new, and the control failed its four cases; the cache-off case gave the old value
there, where the disc wants the new one (#242): it read X on the instruction right after the write that cleared CE.
A write to an on-chip register is reported done before it lands, and a read of the same register waits for it
(SH7604 hardware manual 7.11.2, pp.210-211; the manual's own sequence that clears CE reads CCR back, 3.2.5, p.57),
so since #242 `cpu_cache_disable` and `cpu_cache_enable` read CCR back before they return (`cpu_cache_ccr_sync`), and
a program that writes CCR itself does the same before the access that needs the new setting. The disc's 0.2.0
measured it on the console (SAROO, 28-11-2026, its control red as it must be): CE cleared and X read on the next
instruction (0.1.0's case, in assembly) gave the old value, after eight NOPs and after a read-back of CCR the new one,
and `cpu_cache_disable` the new one; CE set with X read on the next instruction left no line, so that load didn't use
the cache either. Since 0.3.0 those four cases are judged with what the console gave. //? That the read-back is enough
after setting CE is the manual's word: the console measured it after clearing CE. Since #243 every CCR writer reads
CCR back where the next access depends on the write: `cpu_cache_purge` after clearing CE (before the purge, as the
manual's sequence on p.57 does) and after setting it, `cpu_cache_data_way_read` after its write of W1/W0, and
`cpu_cache_repl_enable`, `cpu_cache_repl_disable` and `cpu_cache_way_mode_set` clear CE and read CCR back before they
change their bits (the manual asks for CCR to change with the cache off, 8.5.5, p.229) and read it back after setting
CE. The disc's 0.4.0 adds the way read: after a purge the slave calls four functions 1 KiB apart, which load four lines
into entry 0, and reads its four ways with `cpu_cache_data_way_read`, each a way other than the one selected before
it; way w must hold line 3 - w, the manual's replacement order after a purge (8.4.5, p.222), read through
`cpu_cache_data_line_t` (#310). Beside it a probe writes W1/W0 and reads entry 0 on the next instruction with no
read-back, shown and not judged. On the console (SAROO, 29-11-2026) the disc was green, every case as 0.3.0 gave and
the way read 3, 2, 1, 0, and its control red (the way read failed with way 0 empty); the probe read the way just
selected in the disc, where a fetch falls between its write and its read, and the way selected before in the control,
where both are in one fetched longword: so the write of W1/W0 isn't in effect on the next instruction, and the
read-back is needed. The native has no address array (#311), so there the way read is open. Built as a project (its
CMakeLists.txt says how); `tests/sh2_cache.py` builds it
from the SDK's build, runs it and exits 0 when no judged case failed; `--control changed` runs the disc whose master
writes the old value again, and every case that must give the new value must fail. With `--keep <folder>` the
discs stay in `<folder>/build`, for the console.

```
python3 sdk/tests/sh2_cache.py build/sdk
python3 sdk/tests/sh2_cache.py build/sdk --control changed
```

`cpu_dual_slave_set` and `cpu_dual_master_set` write their entry in memory before any volatile access after them,
so an entry set just before `cpu_dual_slave_notify` is the one the slave runs (#391): the entries are volatile, as
GCC moves an ordinary write past a volatile one, and with LTO it did. The check,
[`tests/cpu_dual_entry`](tests/cpu_dual_entry): four rounds that set an entry, notify the slave and wait, A, B, A,
B, must print `rounds ABAB`; the control links `cpu_dual.c` as it was before #391 into the program, and must not
(it printed `rounds ---B`, 01-12-2026). It needs no option: the script builds and runs both.

```
python3 sdk/tests/cpu_dual_entry.py build/sdk
```

### Each SH-2's time

`cpu/perf.h` counts time on either CPU with that CPU's own FRT: `cpu_perf_init` once on each CPU that measures,
then `cpu_perf_start` and `cpu_perf_stop` around the work, and `cpu_perf_ticks_get` or `cpu_perf_us_get` from either
CPU (they read the counter through the cache-through partition, so the master reads what the slave stopped). The
microseconds are by the clock in force, NTSC or PAL, 320 or 352 mode (#114). The check,
[`tests/frt_perf`](tests/frt_perf): three loops whose cycles come from the SH7604 manual's tables (the third is the
second with its branch targets on longwords) run on the master and the slave between the counters, and the ticks must
be within 1% of the tables, twice the iterations twice the ticks, and the conversions exact; `--control slot` expects
the loops without their delay slots' states and must fail every case. It needs the native emulator (#172); htmlsaturn
counts no slot's states and fails it. Its disc also shows each case's ticks, the tables' and the error on the screen,
for a console: on a US Model 2 every case is within 0.16% of the tables, on both CPUs. libmic3d's test (#109)
prints the master's and the slave's time for its frame with the same counters.

What an access costs, area by area, for the console and the native emulator (#117): [`tests/bus_timing`](tests/bus_timing)
times kernels of 8 reads or writes through the cache-through partition on high and low work RAM, both VDPs' VRAM,
colour RAM, sound RAM, the BIOS ROM and four chips' registers, the master alone and with the slave at once, and shows
them on three pages with the BSC the BIOS leaves. Built as a project (its CMakeLists.txt says how). The check,
`tests/bus_timing.py`, runs its disc on the native and compares every figure with the console's (in the script, from
the pages' photos) within 1% and a tick each way, the pairs of both CPUs within 5%; what the native doesn't model yet
is printed as known, with its issue. VDP2 VRAM with the display on (#228) waits for the beam, so those figures take a
line each way besides; disc 0.2.0 adds bank B0 with every cycle pattern timing the CPU's, checked against the
display-off figure until the console's run gives its own. `--control flat` expects every access to cost 1.00, as the
native did before #117, and must fail every case the console doesn't give 1.00; `--emulator` with the native before
#228 must fail the two display-on reads:

```
python3 sdk/tests/bus_timing.py build/sdk
python3 sdk/tests/bus_timing.py build/sdk --control flat
```

What the VDP1 takes to draw a list, for the console (#428): [`tests/vdp1_timing`](tests/vdp1_timing) starts the VDP1
on lists of known commands by a PTMR write and times each on the master's FRT until EDSR's CEF says its draw end
command was fetched, three runs a case, with interrupts off and the frame buffers in manual mode so no change cuts a
drawing: the preamble and draw end alone (the floor), skipped tables and local coordinate commands (16 to 1024),
polygons of 8 to 128 dots a side, 64-dot sprites in each colour mode and smaller ones in two, the colour calculations
and mesh, polygons outside, across and coming into the system clipping area with pre-clipping on and off, and the
same polygons with the poll loop slowed (the control that the reads don't slow the drawing). Three cases keep COPR's
changes with their time. Its pages are for the console's photos; `tests/vdp1_timing.py` runs it on an emulator, checks
that every run saw its draw end and compares each case with the console's figures (its least and most cycles, from a
SAROO console's run on 06-12-2026, #428) within one pass of the console's poll loop and one of the emulator's (each
case's cycles over its reads); END (its one read saw CEF already set) and the native model's miss, RIGHT_PC1, are
printed with their difference and not counted. `--control` runs the lists without their draw end
command, and every run must time out:

```
python3 sdk/tests/vdp1_timing.py build/sdk/tests/vdp1_timing
python3 sdk/tests/vdp1_timing.py build/sdk/tests/vdp1_timing --control
```

A second disc, `vdp1_timing_parts` (#524), times what the first one didn't draw, 72 cases on the same timed run: scaled
sprites (shrunk and enlarged on each axis, in four colour modes, with high speed shrink, across the area's edges),
transparent dots and end codes, distorted sprites and polygons with slanted sides or lines, lines and polylines, user
clipping, MSB on, 8-bit and rotation frame buffers and double interlace. Four of its cases are the first disc's, the
control that it gives the figures already known. It also counts the dots each case left in the frame buffer, on the
console too, against the ones its shape covers: a case that draws something else times something else. `--parts`
compares them with the console's figures (the same SAROO console, 18-12-2026) as the first disc's; the native model's
four misses, POLY_SHX, DST_SHX, SCL_W8_M5 and SCL_W8_M5HS, are printed with their difference and not counted:

```
python3 sdk/tests/vdp1_timing.py build/sdk/tests/vdp1_timing --parts
python3 sdk/tests/vdp1_timing.py build/sdk/tests/vdp1_timing --parts --control
```

What its figures say to a game, in cycles of the VDP1 (a field of 263 lines has about 447,000), for a 64 x 64
character:

| How it is drawn | Cycles |
|---|---|
| whole (normal, scaled or distorted) | 5,750 |
| 32 dots wide, 64 high | 9,520 |
| 32 x 32 | 4,810 |
| 32 dots wide, 64 high, with high speed shrink | 3,280 |
| 64 dots wide, 32 high | 2,920 |
| 128 x 128 | 21,300 |
| whole, with shadow, half-transparency or MSB on | 34,860 |
| whole, in an 8-bit frame buffer | 5,360 |

Drawing a sprite narrower than its character costs more than drawing it whole: the VDP1 reads the dots it passes over.
High speed shrink (it reads every other dot) or a character kept at half the width avoids it. Leaving rows out costs
nothing.

When the VDP1 changes its frame buffers, for the console (#554, #604, #593): [`tests/vdp1_change`](tests/vdp1_change)
writes FBCR's FCM and FCT at points in the display (lines 0 to 223) and through the V blank (0 to 38 lines after
VBLANK-IN), eight trials a point, each after a list that ends at once, with interrupts off. It times the change two
ways: EDSR's CEF going to 0, and a mark written in the frame buffer being drawn that the CPU stops reading back. Its
page is for the console's photo; `tests/vdp1_change.py` runs it on an emulator and checks every point against the
console's answer (10-12-2026): a write in the blank changes the frame buffers at that blank's VBLANK-OUT and one in the
display, line 0 included, at the next, on line 0 or 1; CEF and the mark see the change at the same line, BEF reads 1
there. `--control` runs the trials with no write, and no change may come:

```
python3 sdk/tests/vdp1_change.py build/sdk/tests/vdp1_change
python3 sdk/tests/vdp1_change.py build/sdk/tests/vdp1_change --control
```

A list started as soon as the variable or the fixed mode is set (#983, #989): `vdp1_sync_interval_set()` with -1, 1 or 3
asks for a frame buffer change, and a list drawing when it comes is cut and never ends.
[`tests/vdp1_first_list`](tests/vdp1_first_list) starts a list of ten whole-screen polygons the moment the call returns,
sixteen times, for -1 (also with a V-blank-in callback that lasts until the display) and for 1 and 3 with the call at
different lines of the field: all must end. Its three controls ask for the change without waiting for it, and none of
their lists may end (the console ends some of one of them):

```
python3 sdk/tests/vdp1_first_list.py build/sdk/tests/vdp1_first_list
```

What `vdp1_sync_interval_set()` leaves the VDP1 doing (#1060, #1063, #1066):
[`tests/vdp1_interval`](tests/vdp1_interval) has three discs. `vdp1_interval_double` sets each mode over the automatic one
in double-density interlace and draws 60 lists that take most of a field; `vdp1_interval_erase` fills both frame buffers,
sets the variable mode again, then the fixed one, and looks for the fill in the first list's buffer (the fixed mode set in
the V blank erases nothing, and must find it); `vdp1_interval_busy` sets each mode over each other with a list still
drawing. The first two have their control in the disc, which must fail:

```
python3 sdk/tests/vdp1_interval.py build/sdk/tests/vdp1_interval
```

A VDP1 list shown with its frame's VDP2 commit (#906): in the variable mode (`vdp1_sync_interval_set(-1)`) the frame
buffers change at the first V-blank-in that finds the synced list ended. A program whose frames take a field or more,
and whose VDP2 registers belong to the same frame as its list, shows the list a frame ahead of the layers when it
commits them a field after the list ends. `vdp1_sync_change_set(VDP1_SYNC_CHANGE_COMMIT)`
([`vdp1.h`](janus/libjanus/scu/bus/b/vdp/vdp1.h)) holds the change for the V blank that applies the program's next
`vdp2_sync()`, and when the list still draws there, for the first V blank after it ends, counted by
`vdp1_sync_change_late_get()`. A `vdp2_sync()` asked for in the render callback or the V-blank-in callback is applied
in that same V blank (#617), but after the pads' read it comes too late for the blank's erase, and the change waits for
the next one (#977, below). The next list's put waits for the change, so a program commits a frame's registers before
it puts the next frame's list:

```c
extern vdp1_cmdt_t cmdts[64]; // the program's own, built each frame
extern uint16_t count;        // how many of them the frame uses

vdp1_sync_interval_set(-1);
vdp1_sync_change_set(VDP1_SYNC_CHANGE_COMMIT);

while (true) {
	vdp1_sync_cmdt_put(cmdts, count, 0);  // the frame's list, drawn into the buffer not shown
	vdp1_sync_render();
	vdp1_sync();
	// ... the frame's VDP2 registers into the shadow
	vdp2_sync();                          // shown with them, from the V-blank-in that commits them
	vdp2_sync_wait();
}
```

[`tests/vdp1_commit`](tests/vdp1_commit) runs 15 passes, three rounds of five: a short list whose commit the program
asks for 0, 1 or 2 fields after it ends (D0, D1, D2), a list of four whole-screen polygons started at line 200 whose
commit comes while it draws (LATE), and a commit asked for in the render callback (CB). It sees each change by a mark
in the frame buffer being drawn (`vdp1_change`'s method) and keeps, a pass, the field of its sync, of its commit, of
the first V-blank-in after its draw ended (the sprite draw end interrupt) and of the change. `tests/vdp1_commit.py`
runs both discs and reads their records from the VDP2 VRAM dump: on `vdp1_commit` every change comes in its commit's
blank, or in the first after the draw ends when that is later, once a pass, and Janus's late count is the LATE
passes'. A CB pass may take a blank more, counted as late too, when its commit comes too late for the blank's erase
(#977). `vdp1_commit_drawn`, the control, runs the same passes in the default, where every change comes in the first
blank after the draw ends, so D1's and D2's come before their commit, and the script must say so:

```
python3 sdk/tests/vdp1_commit.py build/sdk/tests/vdp1_commit
```

`VDP1_SYNC_CHANGE_TOGETHER` (#1147) is for a program that goes on with its next frame while the VDP1 draws: a commit whose
list still draws at its V blank waits for it, so the layers never show without their sprites. `vdp2_sync()` keeps a copy of
the registers and of the splits and returns at once, so the loop is the one above without `vdp2_sync_wait()`. What the frame
writes to VRAM and colour RAM doesn't wait: it goes in the V-blank-in-after callback when `vdp2_sync_committed()` says that
this V blank applied the commit. [`tests/vdp1_together`](tests/vdp1_together) runs lists shorter and longer than a field and
checks that every commit comes in the V blank of its list's change, with no field lost; `vdp1_together_commit`, the control,
runs the same frames with `VDP1_SYNC_CHANGE_COMMIT`, whose layers go before the longer lists:

```
python3 sdk/tests/vdp1_together.py build/sdk/tests/vdp1_together
```

A list written while the VDP1 draws another (#1106): `vdp1_sync_cmdt_put()` waits for the list before to be drawn, since it
may go over it. A program that keeps two lists in VDP1 VRAM puts the one that isn't being read with
`vdp1_sync_cmdt_unread_put()`, which waits for the last transfer only, and then puts at command 0 the jump that names it.
[`tests/vdp1_unread_put`](tests/vdp1_unread_put) reads every picture back: 225 commands put in 10 to 14 us, where
`vdp1_sync_cmdt_put()` takes 25 to 27 ms (native). Its controls are the same pictures with that put, which must wait, and an
unread put over the list being drawn, which must break them:

```
python3 sdk/tests/vdp1_unread_put.py build/sdk/tests/vdp1_unread_put
```

How long the VDP1 took with the last list that ended (#1178): `vdp1_sync_time_init()` once, then
`vdp1_sync_time_get()`, after `vdp1_sync_wait()` or whenever the program likes. The mark says whether the figure is exact,
at least (a list cut by the change of frame buffers, or with no end) or at most (an end seen late).
[`tests/vdp1_time`](tests/vdp1_time) draws lists of 12 and 24 polygons in the three kinds of interval and with both kinds of
change, and an endless one, and reads the figure both with and without libmeter; the script also checks with `nm` what each
disc links. It builds its own discs:

```
python3 sdk/tests/vdp1_time.py build/sdk
```

A list may be put as soon as the one before has ended, at a V-blank-in, and that one's sync ends at the VBLANK-OUT after it.
`vdp1_sync_render()` in between waits for that VBLANK-OUT (#1131). [`tests/vdp1_window_put`](tests/vdp1_window_put) puts lists
there in the three kinds of interval and looks for each in its frame buffer:

```
python3 sdk/tests/vdp1_window_put.py build/sdk/tests/vdp1_window_put
```

[`tests/vdp1_sync_order`](tests/vdp1_sync_order) makes the calls out of order (#1137): a sync with no render, and a put while the
last one's transfer is still going. Each sync is given 30 fields, so one that never ends is seen:

```
python3 sdk/tests/vdp1_sync_order.py build/sdk/tests/vdp1_sync_order
```

The console's run sheet (#906), on a US Model 2 with a SAROO:

1. Build both discs (`cmake --build build/sdk --target vdp1_commit_disc vdp1_commit_drawn_disc`) and copy each disc's
	`.cue` and `.iso` from `build/sdk/tests/vdp1_commit` into a folder of its own on the SAROO's SD card, the two
	folders' first letters not used by any other folder there (for example `C-906 commit` and `K-906 drawn`).
2. Start `C-906 commit` from the SAROO's menu. The page says `measuring...` for about a second (the 15 passes take
	about 50 fields), then shows the version line `vdp1_commit 0.2.0 (#906)`, a line with the disc's change
	(`COMMIT`), the passes and the late changes, a line with the changes and the callbacks, and one row a pass ending
	in `ok` or `NO`. Photograph the whole page.
3. What the page should read: `COMMIT passes 15 late 3` and `changes 15 callbacks 15`; the D0 rows `+1 +1 +1`, D1
	`+2 +1 +2`, D2 `+3 +1 +3`, CB `+1 +1 +1` (commit, end, change, in fields from the sync), and the LATE rows a commit
	of `+1`, an end of `+2` or later and the change equal to the end; every row `ok`. The last number of a row is its
	late changes, 1 in the LATE rows and 0 in the others; a CB row may read a change of `+2` and 1 (#977), and the first
	line's `late` counts it too.
4. The same for `K-906 drawn`: `DRAWN (control)` and `late 0`; every change equal to its end, so the D1 and D2 rows
	read a change of `+1` before their commit and `NO`, the others `ok`.
5. The photos go to #907, the console run of this sheet. The console's VDP1 draws at its own speed (#428): a LATE
	row whose end is `+1` is a list that ended before its commit, and the sheet asks for that disc again with more
	polygons.

Where the V blank's erase is asked for (#977): the console looks at TVMR's VBE once, about three quarters of a line
into the V blank, and a change whose VBE comes later brings back a buffer with an old frame in it: every sprite leaves a
trail. So Janus writes the variable mode's change before anything else the V-blank-in handler does, the pads' read
included, and one held for the commit in the display, before the blank starts. When the handler itself starts too late,
as with interrupts masked over the V-blank-in, the change waits for the next blank and `vdp1_sync_change_late_get()`
counts it. [`tests/vdp1_vbe`](tests/vdp1_vbe) runs twelve phases, each a small polygon that moves, with the
pads read each field: both changes, with the V-blank-in on time and held, a late list, a commit asked for in the
V-blank-in callback, a cap of two fields, the fixed mode, a commit asked for at 64 places around the display's line 0,
whose first cycles are still the last blank's change (#1263), and the V-blank-in let go at 64 places of the blank's
first line, around the last one Janus still writes VBE at (#1035). `tests/vdp1_vbe.py` builds it against a reference build,
reads each write of TVMR and FBCR from the native's events with its cycle, and checks that every blank with a change has
its erase where the console looks, that no other blank has one, and each phase's fields and late count; it prints where
each phase's VBE goes to 1, in lines from V-blank-in. `--control` runs it on a tree from before #977, whose held phases
must fail:

```
python3 sdk/tests/vdp1_vbe.py build/sdk
python3 sdk/tests/vdp1_vbe.py build/sdk --sdk <a tree at 41d235146>/sdk --control
```

[`tests/vdp1_vbe_sweep`](tests/vdp1_vbe_sweep) finds the place on the console: with interrupts off and FBCR written well
before, it sets VBE a sixtieth of a line later each field, from line 216 to four lines into the blank, and reads whether
the buffer that comes back was erased. Two more sweeps move FBCR instead, and a VBE cleared instead of set; two controls
never set VBE, or set it early. `tests/vdp1_vbe_sweep.py` runs it on an emulator and checks its controls, that each write
fell where it was asked for, and that Janus's bound (`VDP1_VBE_DOTS`, `vdp_sync.c`) isn't past the place; `--look 0.75`
also asks for that place, which chevoz takes since saturn-chevoz#329:

```
python3 sdk/tests/vdp1_vbe_sweep.py build/sdk/tests/vdp1_vbe_sweep --look 0.75
```

The console's run sheet (#977), on a US Model 2 with a SAROO, nothing in the cartridge slot but the SAROO and a pad in
port 1:

1. Build both discs (`cmake --build build/sdk --target vdp1_vbe_sweep_disc vdp1_vbe_disc`) and copy each disc's `.cue`
	and `.iso` from `build/sdk/tests/vdp1_vbe_sweep` and `build/sdk/tests/vdp1_vbe` into a folder of its own on the
	SAROO's SD card, the two folders' first letters not used by any other folder there.
2. Start the `vdp1_vbe_sweep` folder. The page says `measuring, about 30 seconds...`, and then shows the version line
	`vdp1_vbe_sweep 0.1.0 (#977)`, the controls, where the blank and its first H blank start, a chart and three lines
	`SET`, `FBCR` and `CLEAR`. Photograph the whole page once it says `complete!`.
3. What the page should read: `never 0/12  early 12/12  bad 0`, or the run doesn't count. In the chart, a row a display
	line and a mark a tenth of it, SET is `#` (erased) from the top to a place in line 224, and `.` (kept) from there
	on: that place is the answer, near the seventh or eighth mark, and the `SET` line gives it in hundredths of a line,
	between the last write that erased and the first that didn't. CLEAR is the other way round and should turn at the
	same place. FBCR isn't known: `#` to the end if only VBE has a place to be in time for.
4. Start the disc again and photograph it again: the same place, to a few hundredths.
5. Start the `vdp1_vbe` folder. After about five seconds the page lists eleven phases with their fields, late changes and
	frames that kept the one before, each `ok`, and `ALL OK`. Photograph it.
6. The photos go to #977. The place goes to `VDP1_VBE_DOTS` and to chevoz's `VDP1_VBE_TAKEN_AT`.

What the variable mode's erase leaves under it (#924): the change in the V blank erases the buffer it changes to, and
the blank has time for only the top rows, 179 of 224 at 320 x 224 on NTSC (ST-013-R3 Table 4.5, p. 50;
`vdp1_sync_erase_rows_get()`). The rows below keep what was drawn there two frames before unless the list covers them:
`vdp1_sync_erase_cover_set()` writes that polygon, which libgame2d and libmic3d put in their lists and a program on
`vdp1_sync` alone puts in its own (`vdp1.h`). [`tests/vdp1_erase_cover`](tests/vdp1_erase_cover) draws with `vdp1_sync`
alone in the variable mode: a yellow square moving along rows 16 to 31, inside the erase's rows, and a magenta one
along rows 200 to 215, under them, 24 dots a frame. After each list ends, and before it asks for the change, it reads
both bands of the buffer it drew: the square must be whole where it was drawn, and a dot of its colour anywhere else is
stale. Three discs, the same table skipped or not: `vdp1_erase_cover` opens its list with the covering polygon;
`vdp1_erase_cover_none` skips it (the OutRunners port's list before #924); `vdp1_erase_cover_area` skips it and cuts the
erase area to the erase's rows, so nothing erases the bottom band on any machine: the control, whose stale dots the
read must see. `tests/vdp1_erase_cover.py` runs the three and reads their records from the VDP2 VRAM dump. The
emulators erase the whole area at once (saturn-chevoz#315), so `vdp1_erase_cover_none` shows no trail on them and the
script only notes it; once chevoz erases at the console's reach, `--expect-reach` requires its trail:

```
python3 sdk/tests/vdp1_erase_cover.py build/sdk/tests/vdp1_erase_cover
```

The console's run sheet (#924), on a US Model 2 with a SAROO:

1. Build the three discs (`cmake --build build/sdk --target vdp1_erase_cover_disc vdp1_erase_cover_none_disc
	vdp1_erase_cover_area_disc`) and copy each disc's `.cue` and `.iso` from `build/sdk/tests/vdp1_erase_cover` into a
	folder of its own on the SAROO's SD card, the three folders' first letters not used by any other folder there.
2. Start the `vdp1_erase_cover` folder from the SAROO's menu. For two or three seconds the squares move across the
	screen and the page says `measuring...`; then it shows the version line `vdp1_erase_cover 0.1.0 (#924)`,
	`POLYGON  rows 179  covers 1`, `frames 60`, the top and bottom bands' `found 60 stale 0`, `first stale --`,
	`last frame's stale dots 0`, and `ok`. Under the page, one yellow square near the top and one magenta square near the bottom. Photograph the whole
	screen.
3. The same for `vdp1_erase_cover_none`: what #924 is about. The page says `NONE`, and on the console the bottom band
	should keep the squares of the frames before, a row of magenta squares at the bottom of the screen, its line
	`bottom found 60 stale` 60 or near it and the verdict `trail`; the top band one yellow square and `stale 0`.
4. The same for `vdp1_erase_cover_area`, the control: `AREA`, the bottom band's stale count 60, the trail at the
	bottom, `last frame's stale dots 3072` (the twelve squares of the frames before, 16 x 16 each), and
	`ok: stale seen`, as on the native.
5. The photos go to #924. A `NONE` page with no trail says the console's erase reached row 215 in that run, past the
	~190 the OutRunners port showed.

What a load or a store that hits the cache costs at different spacings (#227): [`tests/cache_timing`](tests/cache_timing)
times kernels of 8 longword loads or stores on a cached line, each followed by 0 to 3 NOPs, and 8 loads from the data
array, the master alone, with bus_timing's method, and shows each case's figure and ticks on one page. The SH7604
manual says an access's states grow when it contends with an instruction fetch (table 2.12's note, p.32) and gives no
rule; the console's run (29-11-2026) does, and the native's rule is built from it (docs/decisions.md). Built as a
project; `tests/cache_timing.py` builds it from the SDK's build, runs it and compares each case with the console's
ticks (in the script); stores with one or two NOPs after each are known (#325). `--keep <folder>` leaves
`cache_timing.cue` in `<folder>/build` for the console, and `--control flat` expects every access to cost 1.00:

```
python3 sdk/tests/cache_timing.py build/sdk
python3 sdk/tests/cache_timing.py build/sdk --control flat
```

The native emulator's per-CPU counts and profile against the SH7604 manual (cheviman/saturn-chevoz#229 and #292):
[`tests/cpu_profile`](tests/cpu_profile) masks the interrupts and runs three kernels forever on the master: A (DT,
four NOPs, BF/S and its slot), B (A with one NOP more, the control) and a thrash kernel whose five blocks, 1024 bytes
apart, are five lines for one cache entry's four ways. `tests/cpu_profile.py` builds it from the SDK's build and runs
it twice on the native, once with `--counts` and `--profile 1250:<file>`: every PC of A and B must read its runs times
its states (table 2.17), B's iteration one NOP's state more at that NOP, every run of a thrash block's first
instruction a miss, the master's cycles over ten frames ten fields of 320 mode as `field_length` measured them, the
profile's rows the `--counts` line, chevoz's `tools/profile_symbols.py` the kernel's rows under its symbol, and every
frame hash the same with the options and without them. Native only: the options are chevoz_headless's.

```
python3 sdk/tests/cpu_profile.py build/sdk --emulator <chevoz>/build/chevoz_headless
```

A field's length in master SH-2 cycles, for the console (#197): [`tests/field_length`](tests/field_length) sums the
FRT at phi/32 over 600 VBLANK-INs and shows the cycles a field takes on the screen (and sends them through stdout):
`field_length` in 320 mode, `field_length_352` in 352 mode, the clock the BIOS's clock change routine sets. Built as a
project (`cmake -S sdk/tests/field_length ...`, its CMakeLists.txt says how), its discs are for a console, NTSC or PAL
by its BIOS. Each disc measures twice (#241): reading the FRT first thing in VBLANK-IN's interrupt with the master
asleep, the sum checked, and polling TVSTAT as #197 did, whose delay after VBLANK-IN moves with where the code sits.
The check, `tests/field_length.py`, builds the project from the SDK's build and runs both discs on the
native emulator with `--sci-out` (the discs print through the SCI): their ticks must be within one of the console's
(a US Model 2, 26-11-2026: 449,204.00 and 478,659.95 cycles a field, 263 lines of 1708 and of 1820), and
`--control swapped` compares each disc with the other mode's ticks and must see both fail. The native before #197
(447,523 cycles a field in both modes) fails it.

```
python3 sdk/tests/field_length.py build/sdk
python3 sdk/tests/field_length.py build/sdk --control swapped
```

The same field by the sound's clock, in the modes libsgl's slInitSystem leaves (#269):
[`tests/sgl_field`](tests/sgl_field) counts the SCSP's samples of 300 fields with its timer B, so a TV mode left on
the wrong clock shows, which the FRT can't tell. `sgl_field_224` and `sgl_field_704` show the count on a console's
screen; [`tests/sgl_field.py`](tests/sgl_field.py) runs them on the native emulator, and its control, 352 dots on the
320 mode's clock, which must read 6.6 % more.

Whether the pads bring a new reading at every field (#423): [`tests/pad_rate`](tests/pad_rate) counts them over 600
fields at one field a frame and shows the count, then the buttons held; [`tests/pad_rate.py`](tests/pad_rate.py) runs
it and its control, a field more each frame.

```
python3 sdk/tests/sgl_field.py build/sdk
python3 sdk/tests/pad_rate.py build/sdk
```

The frame a press is seen in (#998): the pads' collection is whole soon after VBLANK-OUT, about where a loop that waits
for the VDP1 calls `input_update()`, so by what each frame did before the call the same press shows in one frame or in
the next. `smpc_peripheral_steady_set(true)` (`smpc/peripheral.h`) gives the collection that was whole at the last
VBLANK-IN, wherever in the frame the call is; libgame2d asks for it. [`tests/pad_frame`](tests/pad_frame) runs the loop
with the same work before the call and with one that changes, both ways, and
[`tests/pad_frame.py`](tests/pad_frame.py) presses at known fields and gives each press's delay. Its control is the
default with the changing work, which must show two delays.

```
python3 sdk/tests/pad_frame.py build/sdk
```

A program's first state (#584): `first_state_set` (`<sys/first-state.h>`) runs a description, a list of steps in
the program's order: the clock through the BIOS's clock change routine, VDP2 VRAM cleared, bytes copied and words
written where the program says, VDP2's register shadow whole or word by word, the TV mode (TVMD's LSMD, VRESO and
HRESO, and the size `vdp2_tvmd_display_res_get` gives), the shadow to VDP2, VDP1's command tables by a mask of
their words, their clipping corner and local origin for the display's size, VDP1's registers, and a call of the
program's at its place. Janus's base state (`first_state_base_*`, written by `kernel/sys/gen_first_state_base.py`
from spec/sgl/system.md) and its cell set (`first_state_cells`, `gen_first_state_cells.py`, 151 cells of 256 colors
from dbgio's font) are data any program can describe with; libsgl's slInitSystem is one such description.
[`tests/first_state.py`](tests/first_state.py) runs both generators with `--check`, builds
[`tests/first_state`](tests/first_state) from the SDK's build and runs its disc on the native emulator: VDP2 VRAM,
VDP2's registers, VDP1's tables and grey tables, color RAM (the dump at frame 1380), VDP1's registers (`--events`
between two marks around the init) and the clock (`--audio`'s samples over 300 fields, the console's field on the
352 mode's clock, #197) must be the description's, computed from its sources and the manuals' rules. Its control,
built and run by the same command, changes one thing of each part after the init and asks for the 320 mode's clock:
every part must fail, and its `main` must differ in size (nm).

```
python3 sdk/tests/first_state.py build/sdk
```

Waiting for fields with the display off (#416): with TVMD's DISP 0, TVSTAT's VBLANK reads 1 all the time (ST-058-R2,
TVSTAT, p.21), so `vdp2_tvmd_vblank_in_next_wait` counts them by the V counter then, latched by reading EXTEN, against
the lines VRESO says the display has. `vdp2_tvmd_vblank_in_wait` returns at once with the display off, and
`vdp2_tvmd_vblank_out_wait` never returns. The check, [`tests/field_wait`](tests/field_wait), samples the flag and
the V counter with the display on and off and times the same fields counted by the wait in both states, by the FRT,
which must agree within 1 %; its control, the wait as it was, waits for no field with the display off. A US Model 2
agrees: its V counter reads 0 to 511 with the display off and six fields take 100,038 us in both states
([`tests/tvstat_dispoff`](tests/tvstat_dispoff), 21-12-2026).

```
python3 sdk/tests/field_wait.py build/sdk
```

The external screen (#1061): `vdp2_scrn_external_set` has the VDP2 take the 24 bits of colour a card in the cartridge
slot drives (EXBG0-23) in NBG1's place. No emulator has one and no console has run it yet. The disc,
[`tests/external_screen`](tests/external_screen), has the five steps for a board that ties those lines high or low, a
sprite in front and a plane behind: A goes to the next step and B back, and the page says what to look for. The check
presses A and reads each step's registers from the dump, and asks for the same picture after turning the external
screen off as before any call; its control, step 2's picture, is another.

```
python3 sdk/tests/external_screen.py build/sdk/tests/external_screen
```

The SCSP's envelope rates, for the console (#202): [`tests/scsp_envelope`](tests/scsp_envelope) plays every AR, D1R,
D2R and RR value on slot 0 with the 68000 stopped, and the master times every change of the slot's envelope in the
monitor word's low bits ($408 bits 6-0: the segment and the level's top 5 bits, as the console showed), with the
SCSP's timer A and the FRT. It shows, a page each 8 s once its 8 minutes are over ("complete! page N of 11"), for each
rate the sample and bits of the first change into the segment, the first past half the levels and the segment's end,
then four whole curves, for a photo. Built as a project like field_length; `scsp_envelope_quick` is the same program
with 4-tick windows, to see its pages on the native in a minute; `scsp_envelope_krs` measures key rate scaling (a
release at RR 08H for seven KRS values at every OCT, FNS's top bit 0 and 1: 8 pages); `scsp_envelope_timer` times
timer A alone, every slot keyed off, and prints 8 runs of 64 requests: the cycles a sample the SH-2 sees with no
envelope in the loop (609.4 at NTSC 320, #221). What the console gave is in docs/decisions.md, and the native's
envelope follows it, checked by `emu/tests/scsp/envelope.cpp` against the console's numbers. On the native the disc
reads the native's envelope; its fast rates are blurred there, because the native's SCSP runs a block of samples a
line. Its windows read about 8,400 cycles a sample on the native until the SH-2's FRT got its TEMP register: the
disc's two byte reads of the FRC tore at a carry (#221, #313).

The SCSP's timer A and sample request, for the console (#289): [`tests/scsp_timers`](tests/scsp_timers), the 68000
stopped, times with the FRT the first request after a TIMA write (16 writes half a sample apart, at TACTL 0 for TIMA
00H, 80H, F0H and FEH and at TACTL 3 for F0H and FEH) against the manual's (255 - TIMA) counts, and counts MCIPD bit
10's requests over 1,024 samples against the manual's one a sample. Its control is timer A's period, 16 x 256 samples,
in the SH-2's cycles a sample (609.390 at NTSC 320), and the 128 samples between TIMA 00H and 80H. One screen in
under a second after boot, ending in "complete!" (or "TIMEOUT at" the step that stopped), and the same lines on
stdout. Since #515 the native's SH-2s see the chip at every sample: it counts 1,024 bit 10 requests over 1,024 samples
and its first requests land within a sample of the console's (06-12-2026). The console's screen stays the reference.
Built as a project like field_length.

```
python3 sdk/tests/frt_perf.py build/sdk
python3 sdk/tests/frt_perf.py build/sdk --control slot
```

What a `mac.l` and a `dmuls.l` take with no other instruction after them and with one, two and three (#954):
[`tests/mult_timing`](tests/mult_timing), a disc for the console. The SH7604 manual gives them 3 and 2 states, up to 4
"when there is contention with preceding or following instructions" (table 2.13): what other instructions can do in
that time decides whether libmic3d's loop over the points is worth interleaving. Each loop of eight is timed against
the same one with a `nop` in the multiplication's place, and the table's one page has both: the control's figures must
be the instructions' own states (1, 2, 3 and 4; with the `sts` 1 more). A figure that falls from left to right is time
the console gives back. The native charges 4 whatever comes after (cheviman/saturn-chevoz#327), so
`tests/mult_timing.py` checks there that the disc measures that, plus the cycle of a `mac.l` at 4n + 2 (#75), and its
control, which expects 2, must fail every figure:

```
cmake --build build/sdk --target mult_timing_disc
python3 sdk/tests/mult_timing.py build/sdk
python3 sdk/tests/mult_timing.py build/sdk --control
```

### The benchmark

What every change made for speed is measured with (#698): [`tests/bench`](tests/bench), one disc with five fixed
scenes on our libraries and our own assets, and `tests/bench.py`, which runs it on the native and compares two builds.

| Scene | What it is | What it is bound by |
|---|---|---|
| `cpu` | 120 small lit meshes, 1,280 faces, each turning | the transform, the light and the sort on the SH-2s |
| `fill` | 8 textured quads that cover the screen several times | the VDP1's drawing |
| `mixed` | the 3D tech demo's valley, its camera once round (its own code, included) | what a game's frame has |
| `texture` | 768 KB of pictures through the 431 KB of VDP1 VRAM, 24 KB new a frame | the texture cache and its copies |
| `load` | #34's sources and three files of a game's size, packed, read from the disc | the drive and the unpacking |

Each drawn scene is 64 frames of a path that goes by frames drawn, not by time, so a slower build draws the same
pictures. A frame gives the master's time drawing (`draw`: libmic3d's calls, `render_end` and the texture's copies) and
in all (`work`), the slave's, the VDP1's, the fields it took, commands, faces, bytes copied and memory. A file of `load`
begins as the sector before it comes, which is read first and not timed: the drive gives one every 6.67 ms, and a read
waits for what is left of the step it begins in, so without that a file's time had in it whatever ran before.

A change is measured against the discs kept from before it, or against a build of another tree:

```
cmake --build build/sdk --target bench_disc
python3 sdk/tests/bench.py build/sdk --save build/bench/before
#   ... the change, and the target again
python3 sdk/tests/bench.py build/bench/before build/sdk                     # all of it
python3 sdk/tests/bench.py other/build/sdk build/sdk --scene cpu            # one scene
python3 sdk/tests/bench.py build/sdk --define render.c:NAME=1 --scene cpu   # one tree, B with a define
```

It links each side four times, each with its functions in another order (`tests/placement.py`, #880), as where two
functions fall in the cache moves a time by some per cent, runs them A B B A, and prints each figure's median and
spread on both sides, the difference and how many orders went up and down. It says slower or faster only when all the
orders agree; for a change under a per cent, `--orders 8`. It also says whether every run drew the same pictures. Its two controls: a build against itself must have
no difference, and one with a loop in every frame must be slower.

```
python3 sdk/tests/bench.py build/sdk build/sdk
python3 sdk/tests/bench.py build/sdk --control
```

`bench_still` shows one frame of each scene, and no times, so `janus check` (#658) has a picture to compare whatever the
build's speed; [`tests/bench/check`](tests/bench/check) has a folder a scene (`fill`, `mixed`, `texture` and `load`
are run as `cpu` is):

```
cmake --build build/sdk --target bench_still_disc
janus check sdk/tests/bench/check/cpu --disc build/sdk/tests/bench/bench_still.cue --config sdk/tests/emulator.ini
```

[`baseline.md`](tests/bench/baseline.md) is the table of the revision it names, and `baseline.json` the figures with
their spread. The same build again gives them back; a later one says by `--baseline check` what left the spread since:

```
python3 sdk/tests/bench.py build/sdk --baseline check
python3 sdk/tests/bench.py build/sdk --baseline write      # when a change moved it for good
```

On a console the same disc shows its table, four pages of 8 seconds each, with the hash of the program: the times'
median of three passes, their spread, the work and the memory, and the files. The rows stay at the start of VDP2 VRAM,
and `bench.py --record <dump>` prints them. The native's own limits are printed with every table: the SCU DSP takes no
time (#602), the VDP1's times aren't the console's (#607), and both SH-2s' misses at once aren't charged
(cheviman/saturn-chevoz#227).

### What a model costs

Every build says what a model is **estimated** to cost (#1050), and writes it in `<symbol>.costs.json` beside the header: the
bytes it takes of work RAM, VDP1 VRAM and colour RAM, and with `VIEW`, for each frame, the VDP1's commands, the dots it writes (one
covered twice counts twice) and the milliseconds of the VDP1 and of the master SH-2, from the place of the view where they are
most. A budget stops the build when the model goes over it, and says the frame and its figures; each chip has all of `MAX_MS`,
since they work at the same time. `MAX_FACES` is a frame's faces:

```cmake
saturn_add_asset(walker walk_0.dae FORMAT mesh FRAMES ${_frames} FRAME_NORMALS faces NAME walk VIEW walk.view FIXED MAX_MS 0.9)
```

```
satasset: walk_0.dae: over its budget: frame 3 takes the VDP1 0.976 ms, estimated, with 51 commands and 8522 dots, more than --max-ms 0.9
```

Every figure is from a measurement, and [`mesh_cost.c`](../tools/asset/mesh_cost.c) says which: the VDP1's from a console, the master
SH-2's from the native emulator, for a model wholly on the screen, unlit or lit a colour a face, the program in high work RAM.
How much the slave SH-2 takes off the master has no figure yet, and is told as not known (`null` in the file).

The model is **measured** with a disc of its own (#1048, #1050), which `saturn_add_model_cost()` makes from the model's
file, the words `saturn_add_asset` takes for a mesh, and a view that says where it is seen from:

```cmake
saturn_add_model_cost(cost_runner runner.gltf ANIMATION run FRAME_NORMALS faces VIEW runner.view FIXED)
```

[`cost/model_cost.c`](cost/model_cost.c) draws each frame from the place of the view where satasset says it takes the VDP1
longest, and times the master SH-2, the slave and the VDP1's drawing, the median of three: libmic3d's usual way on the master
alone and on both SH-2s, and from the model's lists with `FIXED`. It takes off what a list with no model costs, and compares
the pictures dot by dot. The disc shows its tables, the worst frame of each column marked, so on a console a photo has them;
`tests/model_cost.py` reads them on the native beside satasset's estimate, whose commands must be the disc's, frame by frame:

```
cmake --build build/sdk --target cost_walker_disc cost_viewer_disc
py sdk/tests/model_cost.py build/sdk/tests/model_cost/cost_walker.cue
py sdk/tests/model_cost.py build/sdk/tests/model_cost/cost_walker.cue --control
```

The walker sample's robot, 72 faces and 8 frames, from 0 to 60 degrees and 32 units of height (27-12-2026); each figure is
its worst frame's:

| Drawn | Commands | Master | Slave | VDP1, native | VDP1, console | Dots not the usual way's |
|---|---:|---:|---:|---:|---:|---:|
| the usual way, the master alone | 38 | 1.609 ms | | 0.672 ms | not measured | |
| the usual way, both SH-2s | 38 | 1.356 ms | 0.648 ms | 0.672 ms | not measured | 0 |
| from its lists, the master alone | 51 | 1.144 ms | | 0.974 ms | not measured | 37 to 206 a frame, 1.2 to 6.9 % |

The lists take the master 29 % less and the VDP1 45 % more: they have 40 to 51 faces where the camera sees 35 to 38. The dots
that differ are mostly the usual way's own, which sorts a face by its middle: against the nearest face of each dot, satasset
counts 0.37 % of the lists' wrong, 37 dots in the worst picture.

Before choosing how a model is converted, look at it: `--sheet`, with `--view`, writes a PNG with a row a frame, four at most and
the one that takes the VDP1 longest among them, and the model as its file has it beside the same converted, drawn libmic3d's usual
way, and with `--fixed` from its list (#1051). The `janus` skill of a project's template has the steps, from the file to the screen
([`models.md`](template/.claude/skills/janus/reference/models.md)):

```
satasset mesh runner.obj look.c look.h model --view runner.view --costs look.json --sheet look.png
```

#### Estimated and measured

The estimate of the discs in `tests/model_cost` against what they measure on the native (27-12-2026): the worst
frame of each, in milliseconds, and how far off the frame furthest off is. The commands are equal in every frame of all of them.
The master's figures are taken from the discs marked *fit* (`model_cost.py --fit` works them out again); the others say how far
they are from a model that isn't in them.

| Model | Points, faces | Drawn | Commands | Master, est. | Master, native | Off | VDP1, est. | VDP1, native | Off | Console |
|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|
| the walker sample | 96, 72 | usual | 38 | 1.551 | 1.609 | -3.6 % | 0.674 | 0.672 | +0.3 % | not measured |
| the walker sample | 96, 72 | list | 51 | 1.092 | 1.144 | -5.6 % | 0.976 | 0.974 | +0.3 % | not measured |
| the viewer sample's | 24, 6 | usual | 2 | 0.357 | 0.335 | +6.6 % | 0.614 | 0.614 | +0.0 % | not measured |
| a ball | 86, 96 | usual | 28 | 1.020 | 1.042 | -2.1 % | 0.623 | 0.621 | +0.3 % | not measured |
| a room | 75, 59 | usual | 55 | 1.113 | 1.054 | +5.6 % | 1.536 | 1.528 | +0.5 % | not measured |
| a room | 75, 59 | list | 49 | 0.840 | 0.854 | -1.6 % | 1.431 | 1.422 | +0.6 % | not measured |
| a cask, *fit* | 362, 360 | usual | 132 | 3.917 | 3.917 | +0.0 % | 0.995 | 0.994 | +0.1 % | not measured |
| a cask, *fit* | 362, 360 | list | 130 | 2.738 | 2.788 | -1.8 % | 0.982 | 0.981 | +0.1 % | not measured |
| loose faces, 4 frames, *fit* | 160, 40 | usual | 40 | 1.843 | 1.843 | -1.8 % | 0.688 | 0.688 | +0.0 % | not measured |
| loose faces, 4 frames, *fit* | 160, 40 | list | 40 | 1.435 | 1.449 | -1.5 % | 0.688 | 0.688 | +0.0 % | not measured |
| the loose faces, half turned, *fit* | 160, 40 | usual | 20 | 1.187 | 1.180 | +0.6 % | 0.344 | 0.343 | +0.3 % | not measured |
| the loose faces, still, *fit* | 160, 40 | usual | 40 | 1.264 | 1.259 | +0.4 % | 0.688 | 0.687 | +0.1 % | not measured |
| a sheet, 4 frames, *fit* | 117, 96 | usual | 96 | 2.445 | 2.460 | +1.3 % | 1.633 | 1.632 | +0.2 % | not measured |
| a sheet, 4 frames, *fit* | 117, 96 | list | 96 | 1.489 | 1.495 | +2.2 % | 1.633 | 1.631 | +0.1 % | not measured |
| the sheet, half turned, *fit* | 117, 96 | usual | 48 | 1.249 | 1.266 | -1.3 % | 0.818 | 0.815 | +0.4 % | not measured |
| the sheet, still, *fit* | 117, 96 | usual | 96 | 1.432 | 1.426 | +0.4 % | 1.633 | 1.632 | +0.1 % | not measured |
| the sheet, merged, *fit* | 26, 12 | usual | 12 | 0.506 | 0.506 | +0.0 % | 1.324 | 1.323 | +0.1 % | not measured |
| the sheet, merged, *fit* | 26, 12 | list | 12 | 0.380 | 0.384 | -1.0 % | 1.324 | 1.323 | +0.1 % | not measured |

The VDP1's estimate is a console's, so its difference is the emulator's as much as its own. The console's column waits for the
discs to run there: they show these same tables on the screen.

### The order of the functions

Where the linker puts the functions that run in a frame decides which take each other's lines out of the SH-2's cache:
some 4 KB of code and data run over 4 KB of cache. `tests/function_order.py` (#703) makes an order for a program from
the program itself:

```
python3 sdk/tests/function_order.py build/sdk samples/demo3d/demo3d_lists_master --frame 1360 --frame 1480 \
    --frame 1600 --out game.order
```

It runs the disc on the native to each frame, traces what each SH-2 reads for the same time (some 3 fields), and has
`satsym order` ([`tools/README.md`](../tools/README.md)) try orders on a simulated cache for each, to make the sum of their
misses least. The file is a list of names for ld, and
goes in the program's `saturn_add_disc`:

```cmake
saturn_add_disc(game
	SOURCES main.c
	FUNCTION_ORDER game.order
)
```

The code is the same at other addresses, and without the keyword the program is byte for byte the one it was. Make the
file from a build without it, at frames where the game is slow and that do different work
(`chevoz_headless --frame-hashes` says on which frames the picture moves). When the code changes the file still links,
and what it gives wears off: make it again before a release. `bench.py --function-order <file>` and
`demo3d.py --layouts 8 --function-order <file>` measure one against the same build without it.

On the native, the master's milliseconds a frame over 8 placements of the rest of the functions (24-12-2026), the same
pictures or command lists in every one:

| | the linker's order: median, least to most | ordered | |
|---|---|---|---|
| benchmark, `cpu` | 32.037, 31.333 to 32.873 | 30.582, 30.553 to 30.851 | 4.6 % less, 8 of 8 |
| benchmark, `mixed` | 9.096, 8.952 to 9.177 | 8.803, 8.784 to 8.842 | 3.3 % less, 8 of 8 |
| demo3d, the master alone (means) | 9.490, 9.377 to 9.843 | 9.274, 9.268 to 9.278 | 2.3 % less, 8 of 8 |

`--slave-weight 4` (or `--master-weight`) says which CPU the frame waits for. A disc that waits for a pad takes
`--input <steps.json>`, the frame checks' file. An overlay's functions have an order of their own: `--overlay NAME
race.order`, and `saturn_add_overlay(game NAME ... FUNCTION_ORDER race.order)`. `tests/function_order_check.py` measures
it in runs: in the 3D demo the render takes 3.5 % less on the master and 5.5 % less on the slave; with all of it in an
overlay, 4.1 % and 3.8 %. The same functions in any other order win about half of that, since the file puts them together.

//? The console's: not measured.

### Profiling zones

`janus/sys/profile.h` marks zones of a program for the native emulator to time on each SH-2 (#693):
`PROFILE_ZONE("name")` times the rest of its block, `PROFILE_BEGIN("name")` and `PROFILE_END("name")` a stretch that
crosses blocks. A disc built with `saturn_add_disc(... PROFILE)` has them; without `PROFILE` the macros are nothing and
the binary is the one without them, byte for byte. The headless writes the zones with `--zones <file>` as a Chrome
trace JSON that Perfetto (ui.perfetto.dev) opens: a thread for the master, one for the slave and one for the VDP1's
drawings, the V-blank in marked, each zone with its cycles. A zone costs 10-12 cycles over what it times on the
native. On a console the macros' writes go nowhere and nothing is timed yet (#712).

The check, [`tests/profile_zones`](tests/profile_zones): three zones of loops whose cycles come from the SH7604
manual's tables (frt_perf's) on the master and the slave, 8 rounds, each zone within 0.05% of the tables from the
second round on (the first runs with a cold cache), the trace's times matching its cycles, no zone inside another;
the binary without `PROFILE` must equal one built from the source with the macro lines removed, and the 1380 frames'
hashes with the zones must equal those without them. `--control length` expects one cycle more an iteration and must
fail every zone. It needs the native emulator.

```
python3 sdk/tests/profile_zones.py build/sdk
python3 sdk/tests/profile_zones.py build/sdk --control length
```

### Jobs on both SH-2 and the SCU DSP

`cpu/job.h` shares work between the master, the slave and the SCU DSP (#49). The master posts jobs
(`cpu_jobs_post`: a function, its argument, what it writes, and the workers that may run it) and the first free one
takes each; `cpu_jobs_wait` runs jobs on the master too until all are done, and `cpu_jobs_job_wait` waits for one.
A job only the slave may run (`CPU_JOB_SLAVE`) is handed to it when it is posted, so the slave does all of them, in
order, while the master is busy with something else; one the master may run too is handed to the slave while it holds
fewer than two, and otherwise waits for the master's next call to the job system (#976).
The job system takes care of the caches at the hand-off: the slave purges a job's argument block, and the master what
the slave or the DSP wrote; anything else a job reads that another CPU wrote, the job purges itself. It takes
cpu_dual's two entries, so a program that uses it sets neither, and `cpu_jobs_perf_set` times each worker. A job may
also have a form for the DSP: a program already loaded, the parameters the master writes to its data RAM, and a
function to read what it leaves there.

The DSP's programs are written in the SCU User's Manual's mnemonics and assembled by `satdsp` (`tools/README.md`).
`saturn_add_dsp_program(<program> <source.dsp>)` does it in the build: the program includes `<symbol>.h` for the
words `scu_dsp_program_load` takes and each label's address. `chevoz_headless --dump` writes the DSP's registers,
its data RAM, and its program as `satdsp` reads it; `--scu-dsp-trace` and `--scu-dsp-break` follow it command by
command (`emu/README.md`).

The test, [`tests/jobs`](tests/jobs): 2048 points through a 3x4 matrix in 32 jobs, 24 steps of them three ways (the
master alone, with the slave, with the slave and the DSP) in every order. `jobs.py` builds it from the SDK's build,
runs it on the native, and checks every result against its own model of the arithmetic, each worker's jobs, that the
slave's way is the faster one, and the DSP's program, trace and breakpoints against `satdsp`'s words. On the native
a step takes 9,762 us on the master alone and 6,518 us with the slave (1.50). Its figure with the DSP (3.38) is not
the console's: the native runs a whole DSP program in no time. After the steps the master posts jobs and stays away from
the job system for three fields, five times: what the slave has run when it comes back must be what `cpu/job.h` says it
was handed (#976). The controls `arg` and `out` leave one of the job system's two purges out, and its coherence probes
must read stale data; `depth` never hands the slave more than two jobs, as before #976, and the rest must be waiting:

```
python3 sdk/tests/jobs.py build/sdk
python3 sdk/tests/jobs.py build/sdk --control arg
python3 sdk/tests/jobs.py build/sdk --control out
python3 sdk/tests/jobs.py build/sdk --control depth
```

`--keep <folder>` leaves `jobs.cue` in `<folder>/build` for a console. Its first page must say `results equal: 24 of
24` for the three ways, `probes right: slave 8, DSP 8 of 8`, the first hash 5EC6D1CA, the fold hash 38C9E27C and
`away: 3/3 2/3 3/4 32/32 3/3` (`jobs_depth.cue`, the control: `2/3 2/3 2/4 2/32 2/3`); the two speedups there are what
#49 asks for. The console gave them on 08-12-2026: 11,918 us a step on the master alone,
1.59 with the slave and 2.02 with the DSP, which takes 14 of a step's 32 jobs there (`docs/decisions.md`).

A DSP job's `collect` that posts a job, or asks for one while another waits for the DSP, must read its own job's result,
and every job must be done (#949, [`tests/jobs_collect`](tests/jobs_collect)); the control, a second disc of the same
run, is the code of before:

```
python3 sdk/tests/jobs_collect.py build/sdk
```

A notification between the two SH-2 is a flag of the other CPU's FRT and nothing else, so neither side waits on it alone:
the master looks now and then at the slave's count of jobs done, and the slave at its queue (#992,
[`tests/notify_lost`](tests/notify_lost)). The disc clears the flag by hand on each side while the job system waits for
it, and the job must be done with the wait ending by itself; the control has the waits of before, and the disc has to
end them. It also puts notifications between a read of FTCSR and the write back, and counts the ones lost: none by the
SH7604's manual (11.2.5) nor on the native. Its line `again`, a second notification with the flag at 1 and already
read, is the console's to answer (`--keep <folder>` leaves `notify_lost.cue`; the native loses 1000 of 1000):

```
python3 sdk/tests/notify_lost.py build/sdk
```

The slave's start clears that flag, so `cpu_dual_comm_mode_set()` returns once the slave is past it (#1089):
[`tests/cpu_dual_restart`](tests/cpu_dual_restart) restarts the slave and notifies it 0 to 20,000 cycles later, in both
modes, and every notification must be answered:

```
python3 sdk/tests/cpu_dual_restart.py build/sdk/tests/cpu_dual_restart
```

The first read after the CD block's start is a sector right after `cd_block_init()`, or an overlay in a program that never
called it, and both must come right (#1111, [`tests/cd_first_read`](tests/cd_first_read)). Its failure shows only on an
emulator from before cheviman/saturn-chevoz#365:

```
python3 sdk/tests/cd_first_read.py build/sdk/tests/cd_first_read
```

The driver paths written again for speed (#931: the cache's purges, the SMPC's report, the VDP1's preamble) are run beside
the code they replaced over every case, against what the manual says each must leave, with the cycles of a call of each
([`tests/driver_paths`](tests/driver_paths)); the control's new paths are broken copies, and every one must fail:

```
python3 sdk/tests/driver_paths.py build/sdk
```

`cpu_jobs_perf_set(true)` starts the FRT's counting (`cpu_perf_init`) only on a CPU where it isn't counting yet
(`cpu_perf_counting`), so a program's `cpu_perf` interval on the master across the call keeps its wraps (#390), and
`cpu_jobs_perf_enabled` says whether the job counters are on (libmeter reads it). The check,
[`tests/jobs_perf`](tests/jobs_perf): two intervals of the same six fields, the second with the call in its middle,
must give the same ticks within 2,000 (a wrap is 65,536); the control does `cpu_perf_init` there, what the call did
before, and must come out short by whole wraps:

```
python3 sdk/tests/jobs_perf.py build/sdk
```

`libmic3d` counts the same way (#415): its slave starts the FRT's counting only where `cpu_perf_counting` says it
isn't running, and the master's side counts nothing of its own, so a program's `cpu_perf` interval across
`mic3d_init` keeps its wraps. libmic3d's own master counters, built only with `MIC3D_PERF=1`, are gone (#430): no
call read them, so a program times libmic3d with `cpu_perf` around its calls, as `tests/mic3d`'s scenes do
(`frame_time.h`), and with `render_slave_perf_get` for the slave. The check, [`tests/mic3d_perf`](tests/mic3d_perf),
measures as `jobs_perf` does, with `mic3d_init` in the second interval's middle; the control calls `cpu_perf_init`
after it, what that build's `__perf_init` did before #415, and must come out short by whole wraps:

```
python3 sdk/tests/mic3d_perf.py build/sdk
```

A rotation table's translation counts from one of two centers (#825): `vdp2_scrn_rotation_matrix_set` takes the
table's own Cx and Cy (Mx = x - Cx, so the translation counts from the pivot), and
`vdp2_scrn_rotation_matrix_center_set` takes a center kept apart (Mx = x - the kept center, so Cx and Cy only move the
pivot and the unturned picture stays where x puts it: libsgl's `slScrMatSet` passes the one it keeps). The check,
[`tests/rotation_center_perf`](tests/rotation_center_perf), times both on the master over 2048 calls an interval at
interrupt mask 15, the two in each order in turn, with the same call in both slots as the floor and eight NOPs as a
difference it must see. On the native (15-12-2026) the kept center took 58.99 cycles a call and the table's 60.08, the
kept one shorter in all 16 reps in both orders; the floor read -0.01 and the NOPs 12.04 (from 12.01 to 12.06); the
arithmetic is the same, the cycle is the loops' scheduling. `slScrMatSet` around them takes 2009:

```
python3 sdk/tests/rotation_center_perf.py build/sdk
```

### The performance meter

libmeter shows where each frame's time goes and how much memory is used (#29), over a running program. A program
takes it with `LIBRARIES meter`, starts it with `perf_meter_init` before its planes, and calls `perf_meter_update`
once a frame, after its waits. The buttons in its config show and hide it, and it starts hidden:

```c
#include <perf_meter.h>

static const perf_meter_config_t config = { .buttons = INPUT_L | INPUT_R | INPUT_Z };
perf_meter_init(&config);
```

```
FRAME        33431 us    2 fields
MASTER work   3123 sync     14351
       wait  15916 self        42
SLAVE         1493
VDP1         13508
BYTES         used           free
WRAM-H      190140         858436
...
```

- **The master's four times add up to the frame.** `wait` is inside Janus's waits for the VDPs, `sync` is Janus's
  V-blank handlers with the program's callbacks, `self` is the meter, and `work` is the rest. Janus waits for line 0
  after each change of frame buffers, and that is in `sync`. On the native that wait lasts the whole display (#357),
  so `sync` is large there and the work isn't.
- **SLAVE** is its jobs (`cpu/job.h`), or what the program puts between `perf_meter_slave_begin` and
  `perf_meter_slave_end`. With neither it is `?`.
- **VDP1** goes from the drawing's start to the sprite draw end interrupt, as `vdp1_sync_time_get` gives it (#1178). `>` is a drawing cut by the change of
  frame buffers, or still going (at least this long), `<` an end seen late (at most this long), and `-` a frame with
  no drawing.
- **The memory** is in bytes. `?` is what the SDK doesn't keep count of (#388).

Its text is dbgio's: NBG3, its 16 KB at the end of VRAM-B1, and 16 colours. `perf_meter_init` takes the first two,
with NBG3 off. Showing it turns NBG3 on and changes the 16 colours, and hiding it undoes both, so the program's
planes, sprites, colours and registers are as they were. A program that uses any of them itself draws the text its
own way (`PERF_METER_OUTPUT_PROGRAM`, `perf_meter_row_get`).
[`perf_meter.h`](janus/libmeter/perf_meter.h) says exactly what each figure counts and what each call costs. A
program without libmeter doesn't change by a byte. With `PERF_METER_OUTPUT_PROGRAM` and a config the compiler can read,
the program doesn't link dbgio either (#1178).

A program that only wants to know how long the VDP1 took with its last list doesn't need libmeter: libjanus's
`vdp1_sync_time_init` and `vdp1_sync_time_get` give it (`<janus/vdp1.h>`, below).

A frame of more than 999 fields shows them as `>999`, and a frame with `mic3d_init` in it keeps its figures (#415,
#29, #430). [`tests/meter_limits`](tests/meter_limits) checks both on the native
(`--mednafen-debug`), the second against a control that puts the FRT's count of wraps back to 0:

```
python3 sdk/tests/meter_limits.py build/sdk
```

The make build (#29): with libjanus, libmeter, liblayer2d and libmic3d installed by make (`sdk/janus/Makefile`,
`<library>-install-release`), [`tests/meter_limits/make/Makefile`](tests/meter_limits/make/Makefile) builds the same
two discs, and `meter_limits.py build/sdk --make <folder>` checks them as the CMake ones.

The test, [`tests/perf_meter`](tests/perf_meter), has 13 steps with a known load on each CPU and for the VDP1. Among
them are a frame of three fields, one with nothing to draw, a drawing that is cut and one with the meter shown.
`perf_meter.py` compares every figure with the emulator's own cycles, never the FRT: marks in `--events` for the
master, the SCI's characters in `--sci-out` for the slave, and the start of the drawing and the end of the frame for
the VDP1. It also checks the memory (the heaps against their blocks in the dumps, the rest against what
`perf_meter_test.h` says the program takes: VDP1 VRAM's regions, dbgio's VDP2 VRAM and colours, a bit map's plane
and its palette, the program's own ranges and a sound RAM it fills, #388), the text on the screen and the costs, and
compares dumps before the meter is
shown, while it is, and after it is hidden, in colour RAM modes 1 and 0. Its tolerances come from the FRT's tick and
the cost of reading it, and were set before the results were seen. The program looks for reads of FRC that go back, as
one torn between its two bytes does (#313, #837), and one is a failure. For the VDP1 the test checks the interval the
machine gives, and not how long a list takes: the native's times for a list aren't the console's yet
(cheviman/saturn-chevoz#226). An interval that ends at the sprite draw end interrupt has the interrupt's latency in its
tolerance, up to a mark in that interrupt's own handler, some hundred cycles (#1069).

The figures disc runs with a 1 MB RAM cartridge in the slot (`--cart ram-1m`, the default; `ram-4m` and `none` are
the others): the cartridge's heap is walked in its DRAM, which the native's `--dump` writes as `cart-dram.bin`, and its
one used block is the program's (#388). //? The cartridge is the native's, measured on no console yet.

The jobs on the slave are known on every frame but the first after a `cpu_jobs_init`, which turns the job counters
off and whose jobs ran untimed (#390); its control marks the second frame unknown too, and must be found.

`perf_meter_walks` counts the walks of each heap one page of the meter makes, in a copy of Janus's `tlsf.c` (#605): the
three heaps on the page once each and Janus's own never.

Each control has to fail for its own reason: `stale` keeps the first frame's figures and reads the memory before the
program takes any (the sound RAM before its driver, the cartridge before `dram_cart_init`), `wrong_counter` reads FRC
without its wraps, `vdp1_off` adds 4,000 cycles to the VDP1's times, `colours` doesn't give the colours back, `shown`
leaves the meter on, and `walks` walks every heap for each memory row:

```
python3 sdk/tests/perf_meter.py build/sdk
python3 sdk/tests/perf_meter.py build/sdk --control stale
python3 sdk/tests/perf_meter.py build/sdk --control wrong_counter
python3 sdk/tests/perf_meter.py build/sdk --control vdp1_off
python3 sdk/tests/perf_meter.py build/sdk --control colours
python3 sdk/tests/perf_meter.py build/sdk --control shown
python3 sdk/tests/perf_meter.py build/sdk --control walks
```

With `--bios eur` it runs on PAL (#29): the events' window starts earlier, as the program's first frame comes at
about the same time and so at a lower frame number at 50 fields, and the microseconds are checked at PAL's 320-dot
clock, 26.6875 MHz. The run's own `detected region` line must agree with the BIOS taken, or the test stops. A Debug
reference build (`-DCMAKE_BUILD_TYPE=Debug`) runs the discs in Debug.

For a console, `perf_meter.py build/sdk --build-only --keep <folder>` leaves `perf_meter_times_console.cue` in
`<folder>/build`. It repeats the steps with the meter shown, for 300 frames each, and START hides it and shows it.
`perf_meter_times_console_walks` is the same disc with each memory row walking every heap, as before #605: `self` in one
against the other is what the walks cost there. Under the meter it gives the step's name and its loops, before the list, after it and on the slave. Compare these:
- **`work`** is the two loops' iterations x 8 cycles, plus what the step does besides them. An iteration is 0.298 us at
  26.8741 MHz, so the loops alone are 2,977 us in `light` (10,000), 5,954 in `heavier`, 11,907 in `late_list` and
  24,410 in `long_frame`. Above them the console read about 190 us more in the three first and 330 in `long_frame`
  (#29, 08-12-2026: 3,164-3,173, 6,142, 12,094-12,104 and 24,739-24,747 us), and so did that day's native. The native
  of 24-12-2026 reads about 145 (3,122, 6,100 and 12,052), with the Janus of that day; no console has run this one
  yet. Of those 145, some 45 are the list's build and the calls (`times.c`'s marks around `light`), and some 45 more
  what the meter counts as work around its waits and an interrupt between them (#555). //? The rest is only in the
  console's disc, which also reads the pad and shows the meter, and wasn't taken apart.
- **SLAVE** is the slave's iterations in the same way (`light_marked` 1,488, `longer_job` 4,465).
- **VDP1**: `many` has to take longer than `light`, and `end_only` the least: 181-183, 8,188 and 18 us on the console
  (#29). The native's differ by list too, since cheviman/saturn-chevoz#157, but aren't the console's: 205, 9,559 and
  14 us; closing that is cheviman/saturn-chevoz#226. `nothing` shows `-`, and `cut` shows `>`.
- **`sync`** was 216-225 us on the console (#29), and is about 290 on the native of 24-12-2026: a few hundred at most.
  Thousands would be a wait for the wrong line, as when the native's VCNT didn't start at the display's first (#357).
- **`FRC reads that go back`** has to be 0 (#313).

### A loading screen that moves by itself

A blocking load leaves the screen still for seconds, and liblayer2d's `loading.h` moves it meanwhile, from Janus's
V-blank-in handler (#914): a plane that scrolls, a range of colours that turns, a screen or all the sprites that blink,
or words of VRAM (pattern names) that take each frame's values. A colour offset that fades the screen in and out is
a piece too (#1187): `LOADING_FADE` steps it once a field and leaves it where it ends, in the VDP2 and in Janus's
shadow; `loading_fade_to()` sends it elsewhere while the load goes on, and `loading_fade_done()` says when it is there.

```c
#include <fs_load.h>
#include <loading.h>

static uint8_t level[0xA0000];                                  /* what the file unpacks to */
static loading_piece_t pieces[] = {
	LOADING_SCROLL(VDP2_SCRN_NBG0, 1, FIX16(1.0f), 0),      /* a dot a field */
	LOADING_BLINK(VDP2_SCRN_SPRITE, 30)                     /* the text, half a second on and off */
};

loading_start(pieces, 2);
fs_load("LEVEL1.BIN", level, sizeof(level), NULL);
loading_stop();                                                 /* the screen as it was */
```

It writes the VDP2's own registers after the frame's commit, so Janus's shadow stays the program's, and takes none of
its callbacks; a program that doesn't call it doesn't link it. libgame2d has it as `startLoading` and `stopLoading`,
with its maps and sprites as the pieces. What the program leaves alone meanwhile, and that the VDP1's picture stays
still, is in the header. [`tests/loading`](tests/loading) loads 600 KB with `fs_load()` for each kind of piece and reads
the hash of every frame's picture: another one in each of the load's 136 to 139 frames, and the first one again after
the stop, with liblayer2d's calls, with libgame2d's in both syncs, and with a program that commits its registers in every
field too. Its control, the same discs without the start, must be frozen in every frame:

The fade's disc (`loading_fade`) has a fade out of white in one blocking read and to black in the next, and one that
is sent back on its way: every frame has to be one of the offsets the disc showed by itself first, in order, one frame
a step. Its control, without the piece, stays white.

```sh
py sdk/tests/loading.py build/sdk
py sdk/tests/loading.py build/sdk --control
```

The console's sheet (`//?` the console hasn't run it), on a US Model 2:

1. Build the disc (`cmake --build build/sdk --target loading_console_disc`), copy `loading_console.cue` and
   `loading_console.iso` from `build/sdk/tests/loading` into a folder of their own on the SAROO's card, and burn the same
   two files on a CD-R.
2. From the SAROO's menu, start it. The title says `loading 0.1.0 (#914)`, and seven rows load a file each, again and
   again. While its row says `loading`: the background slides up and to the left (`NBG0 scrolls`), only the white dots
   slide to the right (`NBG2 scrolls`), the background's colours run (`colours turn`), the background, and then the red
   box, go and come three times in two seconds (`NBG0 blinks`, `sprites blink`), the seventh row of tiles turns over
   (`names change`), and the background slides again (`with vdp2_sync`). Nothing jumps or tears at a row's end, and the
   picture between two rows is always the same.
3. What each row must read once it has loaded: two equal numbers and `ok`, the fields it moved in and the load's.
   Photograph the page in its second round.
4. The same with the CD-R in the console's own drive, started without the SAROO (its loads are longer: 142 fields on
   the native).
5. The photos and what was seen go to #914.

### The screens every game needs

liblayer2d's `notice.h` (#1095) tells the player what is wrong: the RAM cartridge isn't there, the disc can't be read, the
backup memory is full, unformatted or failing, the game stopped by an error of its own. The backup memory's wait for A and
give the program's screen back; the rest never return. Janus brings the texts, in English, the letters and a background
that moves, all in the program, and a game puts its own in their place with `notice_text_set` and `notice_style_set`:

```c
#include <dram-cart.h>
#include <fs_load.h>
#include <notice.h>
#include <save.h>

static save_work_t save_work;
static uint8_t level[0xA0000];
static uint32_t progress;

dram_cart_init();
notice_cartridge_need(0x400000);                                /* goes on only with 4 MB */
if (fs_load("LEVEL1.BIN", level, sizeof(level), NULL) != FS_LOAD_OK) {
	notice_stop(notice_text_get(NOTICE_DISC));
}
save_init(&save_work);
notice_save_ask(save_read(SAVE_DEVICE_INTERNAL, "MYGAME", &progress, sizeof(progress), NULL));
```

`notice_halt(text, picture)` (#1204) is `notice_stop` for a game that finds its end with a frame half done, or inside an
interrupt (a watch over a wait that doesn't end). With `picture` the last picture stays behind the text, darker;
`notice.h` says which screens it can keep. `tests/notices_halt.py` stops a disc in five states, and its `--control` leaves
out what stills the machine, which must show.

A wait that never ends is neither an exception nor an assert, so it leaves the last picture and nothing to look at.
`watch_start()` once and `watch_alive()` once a frame (`<janus/watch.h>`, #1203), and a program that stands still says what
each SH-2 was waiting for: Janus's own waits have names, and the program's take one with `WATCH_SCOPE("what it waits for")`.
A sector that comes is a sign of life. On, it takes 181 cycles a field on the emulator; a program that doesn't start it has
nothing of it. `tests/watch.py` hangs a disc in each way, and builds the controls that must not name the wait.

The programs `janus new` starts with call `notice_save_ask` already. [`samples/notices`](samples/notices/README.md) is a
game's start whole, with Janus's look and with a game's. Its test makes each thing go wrong for real: no cartridge, a file
of the disc with another name, data that make no sense, and a backup memory full, unformatted and with a file of another
size. It compares every screen, checks that an A held since before doesn't skip one, and that the screen, VRAM and colour
RAM come back as they were. Its control takes the damage out, and every case has to fail:

```sh
py sdk/tests/notices.py build/sdk
py sdk/tests/notices.py build/sdk --control
```

`//?` No console has run it.

### A frame's task list

libtask (`LIBRARIES task`, `#include <task_list.h>`, #570) keeps a list of tasks that `task_list_run` calls in the
list's order, where the program calls it: each task a function given its own task, with memory of its own
(`task_memory`), added at the end (`task_list_add`) or after another (`task_list_add_after`), and closed
(`task_close`), also by itself while the list runs. A pool of work blocks of one size goes with the list: a task
takes one (`task_block_take`) and gives it back (`task_block_give`), and closing a task gives back what it holds.
`TASK_LIST_STORAGE` declares the memory; nothing is malloc'd. [`task_list.h`](janus/libtask/task_list.h) says
what a run calls when a task adds or closes during it, and which entry or block each take returns.
[`tests/task_list`](tests/task_list) checks every order and count it states on the native, with a control whose
run stops at a task that closed itself:

```
python3 sdk/tests/task_list.py build/sdk
```

### Sockets, the link cable and rollback

libnet (`LIBRARIES net`, #47) is POSIX's sockets on the Saturn: `<sys/socket.h>`, `<netdb.h>`, `poll` and the rest, over lwIP,
between two consoles joined by the link cable or inside one. [`samples/net_echo`](samples/net_echo)'s `echo.c` is a client and a
server that a PC builds as they are, and [`samples/net_pong`](samples/net_pong) a Pong of two consoles that plays each frame at once and
goes back when it guessed the other player's buttons wrong ([`net/rollback.h`](janus/libnet/rollback.h)). The library's guide, with what it
costs and what isn't POSIX, is [`janus/libnet/README.md`](janus/libnet/README.md). **It has not run on a console yet.**

It also drives the NetLink's modem (`net_modem_open()`, `net_modem_dial()`, cheviman/saturn-chevoz#355) as the line of
`net_ppp_open()`, from public third-party sources and no console yet.
[`tests/netlink.py`](tests/netlink.py) has a disc call a provider on the PC through the native emulator's modem, bring PPP up
and exchange bytes over TCP at 28,800 bit/s, with no lag and with 100 ms, and the cases of no modem, nobody listening and the
provider hanging up:

```
cmake -S sdk/tests/net -B build/net
cmake --build build/net --config Release --target isp_server
cmake --build build/sdk --target netlink_guest_disc
python3 sdk/tests/netlink.py build/sdk build/net/isp_server
python3 sdk/tests/netlink.py build/sdk build/net/isp_server --wrong    # the control: it must fail
```

[`tests/net`](tests/net) and [`tests/rollback`](tests/rollback) are built and run by the PC's own compiler, each with its controls.
[`tests/net_disc.py`](tests/net_disc.py) runs the discs on the native emulator, two of them joined by their SCIs, and needs its
`--sci-link` (cheviman/saturn-chevoz#348):

```
cmake -S sdk/tests/net -B build/net
cmake --build build/net --config Release
ctest --test-dir build/net -C Release --output-on-failure
python3 sdk/tests/net_disc.py build/sdk --alone
python3 sdk/tests/net_disc.py build/sdk
python3 sdk/tests/net_disc.py build/sdk --rate-apart
```

`--rate-apart` is the control: the two machines at two rates, whose link must not come up.

### The C library, and each SH-2's thread-local storage

Janus's C library is picolibc's (#48): `<stdio.h>`, `<string.h>`, `<stdlib.h>`, `<math.h>` and the rest are the
standard ones, and libjanus adds what picolibc leaves to the system: the malloc family over TLSF, `_exit`, `abort` and
`__assert_func` (a failure's screen, "When a program fails" below) and `stdin`, `stdout` and `stderr` (below).
`memalign` is in `<malloc.h>` and `aligned_alloc` in `<stdlib.h>` (below). A NULL of the allocator for lack of memory
leaves `ENOMEM` in `errno` ([`malloc_errno.py`](tests/malloc_errno.py), #1231). picolibc keeps `errno` and the rest of
its state thread-local, through GBR, and each CPU has a block of its own, filled from the program's `.tdata` and
`.tbss` before anything else runs on it (`janus.x`, `__sys_init`, `_slave_init`). The check, [`tests/tls`](tests/tls):
the master and the slave read and write a `__thread` variable of each section and `errno` (set by `strtol`), and each
must see the initial values in its own block and keep its own values, whatever the other wrote (each CPU purges its
cache before it reads what the other may have written, as neither cache sees the other's writes, #378); `--control
shared` points the slave at the master's block, and its ten checks must all fail with the shared block's values.

```
python3 sdk/tests/tls.py build/sdk
python3 sdk/tests/tls.py build/sdk --control shared
```

`<malloc.h>` is Janus's own (#334): `memalign`, and `malloc`, `calloc`, `realloc` and `free` through `<stdlib.h>`.
picolibc's, which the toolchain also installs, declares nine more (`mallinfo`, `malloc_usable_size` and the rest)
that no Janus link defines; Janus's leaves them out, so a call to one fails at the compile, not at the link.
`aligned_alloc` (C11) is picolibc's `<stdlib.h>`'s, defined over `memalign`: an alignment that isn't a power of two
gives NULL, and the size needn't be a multiple of it (DR 460, which C17 took in). The check,
[`tests/memalign`](tests/memalign): a program built with `-Werror` that declares neither function makes 14 calls,
writes a pattern into the 10 blocks it gets and reads it back; `memalign.py` checks each address against its alignment, high work
RAM and the other blocks, and that the alignments that aren't powers of two, and 2^30, give NULL. `--control shift`
moves every block 4 bytes past its alignment: the 8 alignment checks above 4 must fail and the rest pass.

```
python3 sdk/tests/memalign.py build/sdk
python3 sdk/tests/memalign.py build/sdk --control shift
```

`memcpy`, `memmove`, `memcmp` and `memchr` are Janus's, written for the SH-2 (#926,
[`libc/string`](janus/libjanus/libc/string)): every program links them in place of picolibc's, with nothing to ask for.
With both addresses and the size even, `memcpy` stores only words and longwords, the only sizes the VDP2's color RAM
takes (ST-058-R2 1.2, p. 3). Cycles a call on the native, both addresses on longwords, picolibc's and then Janus's:

| bytes | `memcpy` | `memmove` | `memcmp` | `memchr` |
|---|---|---|---|---|
| 8 | 61, 37 | 98, 45 | 111, 38 | 97, 73 |
| 64 | 132, 95 | 664, 102 | 839, 136 | 713, 138 |
| 256 | 426, 291 | 2,601, 298 | 3,338, 472 | 2,825, 475 |
| 1,024 | 1,595, 1,080 | 10,351, 1,087 | 13,321, 1,824 | 11,273, 1,820 |

`memcpy` is slower than picolibc's in some short copies: by 12 cycles or fewer at 1 and 2 bytes, and by up to 42
unaligned, mostly between 11 and 48 bytes. Unaligned copies of 11 bytes or more store longwords, because into VRAM a
longword costs hardly more than a byte (11.6 cycles against 10.5 into the VDP1's): 128 bytes into VDP1 VRAM with the
source one byte off take 458 cycles, 1,091 with picolibc's. A constant size GCC copies inline and calls neither. The
test runs the four over every pair of alignments, short length and overlap against byte loops of its own, with functions
that must fail beside them, looks in the program's map for whose they are, and has the SH-2's user break controller
watch for a byte stored by an even copy:

```
python3 sdk/tests/string_functions.py build/sdk
```

`printf`, `puts`, `fprintf(stderr, ...)` and the rest go out through the serial port (SCI) of the CPU that
writes them, the master's or the slave's, at 9600 bit/s, 8 data bits, no parity, one stop bit (the divisor of the
CPU's clock, which `vdp2_tvmd_display_res_set()` sets again when 320 and 352 dots change it, #1079): each CPU sets
its SCI so at its start, and a program may change it (stdout follows) or clear TE to silence it; a program
that logs has its lines sent first (below). Where the SCI doesn't send (Mednafen 1.29 has none: its registers read
0), the text is lost and the program goes on: the first character that finds it so waits, 18 ms at 9600 bit/s on the native,
and the next ones don't (#1117). stdout and
stderr are the same line, unbuffered, with no newline translation; stdin reads nothing yet. `%f` takes a
`double` (libyaul's took a fix16). On the native emulator, `--sci-out` holds what each CPU sent (above). The
check, [`tests/stdio`](tests/stdio): the master writes known texts with `%d %s %f` and others through `printf`,
`fprintf(stderr, ...)` and `puts`, the slave one with `printf`, and the file must hold each CPU's bytes, every
character at least one character time at 9600 bit/s after the one before, the closest exactly one; the control,
each CPU clearing its SCI's TE first, sends nothing. A fourth disc, `stdio_out_stopped`, keeps the SCI from freeing TDR for
0.7 s: one character waits, for less than 50 ms, the rest of that text is lost at once, and the next line, with the SCI
sending again, goes out whole.

A program that prints no number with a point asks for `INTEGER_PRINTF` in `saturn_add_disc` (#1031) and has picolibc's
integer `printf` and `scanf`, 7 to 9 KB of high work RAM less: `%f`, `%e` and `%g` then print `*float*`. The disc
`stdio_out_integer` is the same program with it, and the check compares its texts and its size.

```
python3 sdk/tests/stdio.py build/sdk
```

### The libraries' asserts

Janus's libraries stop a program on what the hardware won't take, with an assert that says the expression, the file, the
line and the function. Those words are in the program. One made to be played has no reader for them, and asks for the
libraries without them in `saturn_add_disc` or `saturn_add_program` (#1149):

```cmake
saturn_add_disc(game SOURCES main.c LIBRARIES layer2d ASSERTS QUIET)
```

| `ASSERTS` | a refused condition | the words | `tests/asserts`' program (a scroll plane, a `draw_list` shape, a line of text) |
|---|---|---|---|
| `WORDS`, the default | stops, and the screen and the SCI say which | in | 96,744 bytes |
| `QUIET` | stops on the crash's screen, `Assertion "?" failed`, its PR in the function that asserted | out | 79,944 bytes |
| `NONE` | goes on | out | 78,872 bytes |

- **No other install.** Each library is there built the three ways, in `lib/`, `lib/asserts-quiet/` and
  `lib/asserts-none/`, and the program's link takes one.
- **What a wrong value from outside the program could reach is checked in all three**, and stops with no words where the
  words are out: the CD's volume descriptor and directory records, and how deep its folders go (`cdfs`), a song and a
  sound as they are loaded (`loadMusic`, `loadSound`: not a song, no samples, too big for sound RAM), and the file of the
  sections in low work RAM. In `NONE` the whole files of the first three (`cdfs.c`, `music.c`, `sound.c`) are built as in
  `QUIET`. Backup memory's reads have no assert: they return a status.
- `NONE` also takes out libmic3d's checks under `DEBUG`, as a Janus built with `LIBJANUS_DEBUG_RELEASE=0` does, and past a
  refused condition the program does what the hardware or the buffer then does.
- The program's own asserts are its own: there when it defines `DEBUG`, as before.

```
py sdk/tests/asserts/asserts.py build/sdk --run
py sdk/tests/asserts/asserts.py build/sdk --control
```

The first reads the three builds for the words, with the one that has them as the control, and runs `asserts_stop`, a
`QUIET` program with a prohibited draw mode. The second reads the build with words as one without, and must fail.

### The log

`<sys/log.h>` (in `<janus.h>`) has `log_error`, `log_warn`, `log_info`, `log_debug` and `log_trace` (#26): printf's
format and arguments, no newline. `log_warn("%d left out", n)` sends `warn: 3 left out` through the serial port (SCI)
of the CPU that calls it, and the program goes on.

- **The threshold is the build's**: `saturn_add_disc(... LOG_LEVEL info)`, or `saturn_add_program`'s; by default
  `debug` in a Debug build and `warn` in any other. A call below it isn't in the program: no text, no call, and its
  arguments aren't evaluated. libjanus and its tree's libraries have their own, `-DLIBJANUS_LOG_LEVEL=<level>` when
  Janus is built, with the same defaults. `log_level_set` can only leave more lines out while the program runs.
  `LIBJANUS_DEBUG_RELEASE=0` takes libjanus's asserts out and leaves the log alone.
- **A call never waits for the SCI.** The line goes whole into that CPU's 1024-character FIFO, and the SCI's transmit
  interrupt (TXI) sends it, at level 1 on the master and 15 on the slave. A line that doesn't fit is lost whole, and
  once there is room `error: log overflow, lines lost: N` goes out before any newer line.
- **stdout, the log and dbgio's `DBGIO_DEV_SCI` share the SCI in the order written.** stdout waits, also
  for the lines ahead of it, up to 1.07 s with the FIFO full, and loses nothing while the SCI sends. `exit` and `abort`
  send what the FIFO holds.
- **An assert** sends what the FIFO holds and then its text through the SCI, by polling with interrupts masked, before
  it draws the same text on the screen: the screen comes later by as long as the SCI takes to send them.
- **On the screen too**: `log_output_set(dbgio_puts)`, with dbgio on one of its screens, also gives it each line.

The check, [`tests/log`](tests/log), builds its discs in Debug, in Release, and in Release without libjanus's asserts
and with `LIBJANUS_LOG_LEVEL=debug`. What each must send is worked out from its source and libjanus's, and compared
with `--sci-out`: the levels, the runtime threshold, a line cut at 160 characters, the assert's text (also on the
screen, every character), full FIFOs and their counts, the order beside stdout, an interrupt, dbgio and the slave, and
the lines left at `exit`, the screen as a second output, a program that clears TE and then asserts, and a C++ program.
A program whose calls are all below the threshold must be byte for byte the one with none. A
field that logs more than the FIFO holds must take what one that logs nothing does, within one FRT tick. Each check has a
control that must fail it, which the script runs every time. It needs the native with the SCI's interrupts (#351).

```
python3 sdk/tests/log.py build/sdk
```

A program starts and ends through GCC's own start files (#48): `crti.o`, `crtbegin.o`, `crtend.o` and `crtn.o`
around Janus's `janus-crt0.o` and `init.o` (`janus-main.specs`). `__sys_init` calls `_init`, which registers the
unwinder's tables and runs the constructors, C's `constructor` functions and C++'s static objects alike, in
GCC's order (by priority, then the default ones); `exit`, or returning from `main`, runs the `atexit`
functions and then `_fini`, the `.dtors` (C++'s global objects' destructors, with `-fno-use-cxa-atexit`, and
C's `destructor` functions). The C++ runtime is GCC's: libsupc++ and libstdc++ (`janus-main-c++.specs`
links them with libjanus and picolibc), so `std::nothrow`, over-aligned types, `<vector>`, `<string>` and
the rest of the library are the standard ones, with `-fno-exceptions -fno-rtti` in the program. What would
throw or catch is libjanus's own (#193, `common/c++-runtime.cxx`), so a program links no exception runtime:
`new` and `delete` in all their forms, `std::terminate` and its handlers, `__cxa_pure_virtual` and
libstdc++'s `std::__throw_*`. Where the standard throws (a `new` that fails after the `new_handler`, a
`<vector>` too long), nothing could catch it, and the program ends in `std::terminate`, which calls the handler
`std::set_terminate` gave, or `abort`; the `std::nothrow` forms return `nullptr`. A program's own `operator new`
and `delete` replace Janus's (they are weak), and the other forms reach them as the standard's defaults do. A
pure virtual call reaches `__cxa_pure_virtual` and `std::terminate`. `std::string`'s and `std::wstring`'s
members, which `<string>` declares extern templates and libstdc++ builds with exceptions (they catch and rethrow
inside), are libjanus's too (#240, `common/c++-string.cxx`): the same explicit instantiations, built without
exceptions, which ld takes before libstdc++'s (about 24 KB less in [`tests/cxx_runtime`](tests/cxx_runtime)).
A program may compile with `-fexceptions`
(`janus.specs` gives `-fno-exceptions` only when it doesn't): it then links libsupc++'s exception runtime and
libgcc's unwinder and catches what it throws itself, while what Janus's runtime would throw still ends the
program (a `new` that fails, libstdc++'s `std::__throw_*`). The check, [`tests/cxx_runtime`](tests/cxx_runtime): constructors
with and without a priority, a global object, a function-local static, `new`/`delete`, a sized `delete[]`
a thousand times, an over-aligned `new`, a `std::nothrow` `new` that fails, `<vector>`, `<string>`, the
destructors after `main` returns, and a pure virtual call on the slave, each against the standard or GCC's
manual, through `printf` and `--sci-out`; the control stops the constructors of default priority, and their
three checks must fail.

```
python3 sdk/tests/cxx_runtime.py build/sdk
```

And [`tests/cxx_new`](tests/cxx_new) (#193): `new` and `delete` in the forms `cxx_runtime` checks and a class with
a pure virtual function, whose map must hold none of libsupc++'s exception objects nor libgcc's unwinder (its
control links `__cxa_throw` and must show them); a plain `new` that fails, which calls the `new_handler` and then
the `std::set_terminate` handler (its control's `new` fits and returns); and a program's own `operator new` and
`delete`, the plain forms only, which a plain, an array and two nothrow `new`s and their four `delete`s all reach
(its control has none, and counts 0); and a program built with `-fexceptions` that throws an `int` two frames
down and catches it in `main`, a destructor run on the way (its control throws with no handler and must end in
the `std::set_terminate` handler, as the throw would if the unwinder found no frame); and `std::string` and
`std::wstring` (#240), whose map must hold no exception runtime either (its control links `-lstdc++` before
libjanus, takes the members from libstdc++'s `string-inst.o` and `wstring-inst.o`, and must show it), both
writing what the standard gives for the same operations.

```
python3 sdk/tests/cxx_new.py build/sdk
```

`main` takes either of C's two forms (#499): `main(void)`, or `main(int argc, char *argv[])`, which gets what C17
5.1.2.2.1 gives a host with no command line, argc 0 and argv an array of one null pointer, the program's own to
modify. Janus's start declares `main` without a prototype, which both forms are compatible with, so LTO takes
either without a type warning. The check, [`tests/main_args`](tests/main_args): a `main(int, char *[])` prints
argc, argv and argv[0] and writes argv[0] and reads it back, and `main_args.py` checks them against the standard and
work RAM's bounds; every disc links with `-Werror`, a `main(void)` among them, so a declaration LTO took for another
type would stop the build (the start before #499, which declared `main(void)`, fails it). The control,
`--control old-call`, calls the same `main` as the old start did, with r4 and r5 as that start left them on the
native (0x060E6BD4 and 0), and the argc and argv checks must fail.

```
python3 sdk/tests/main_args.py build/sdk
python3 sdk/tests/main_args.py build/sdk --control old-call
```

Janus's start takes a description (#583): a program that defines `const sys_start_t sys_start` (`<sys/init.h>`)
says what main starts with, every field it doesn't name Janus's own start. `chips`: started before main, the VDPs'
memories cleared, or left as the BIOS left them, no chip register written before main, for the program to start
with `__sys_init_kept`. `exceptions`: the master's vectors 4 to 12 Janus's exception screen with its stack guard,
or the BIOS's (`sys_crash_screen_set` puts the screen there later). `intc`: the master's VCRs and IPRs Janus's
numbers and levels, or the BIOS's. `stack` and `gbr`: main's R15 and GBR, the thread-local block that far above
GBR. `sr`: the SR main starts with, loaded whole. `heap_end`: the heap's end. main always gets argc 0 and argv
{NULL}. libsgl has no start of its own: its `start.c` is SGL's description (R15 and GBR at `MasterStack`, SR
000000F0, the heap to 060FB800, chips left, the BIOS's exception vectors), which the link takes before libjanus's.
The check, [`tests/start_options`](tests/start_options): `main` in assembly keeps R15, SR, GBR, VBR, r4 and r5 at
its first instruction, and the program reads the master's vectors 4 to 12, its VCRs and IPRs and channel A of its
user break controller as the BIOS left them (`user_early_init`), at main and once the chips have started, hashes
color RAM and VDP1 VRAM at main, and prints them over the SCI; `start_options.py` checks five discs (Janus's own
start, every field given, chips started with the BIOS's vectors and levels, chips left with Janus's, libsgl's)
against sys/init.h, the SH7604 hardware manual, spec/sgl/system.md and a `bios` disc's dump. The control,
`--control default`, builds every disc with another description: each check of an option the swap changed must
fail, every other one pass, and each disc's link map must show the other `start.c` taken. The control's libsgl disc
also reads main's arguments from registers no start sets, as libsgl's own start left them before #583 (#567): its
argument check must fail.

```
python3 sdk/tests/start_options.py build/sdk
python3 sdk/tests/start_options.py build/sdk --control default
```

C11's atomics link and work (#497): GCC's default atomic model on the SH-2 is none, so every read-modify-write of an
`_Atomic` object, and every load or store wider than a word, is a call to an `__atomic_*` or `__sync_*` function,
and libjanus gives them all ([`libc/atomic/atomic.c`](janus/libjanus/libc/atomic/atomic.c)), for 1, 2, 4 and 8 bytes
and the generic size. Each one masks its CPU's interrupts (SR's mask at 15) and takes a lock byte with `TAS.B`, whose
read and write the bus doesn't let the other SH-2 between (SH7604 hardware manual 7.10, p. 202), so an operation is
atomic against both an interrupt and the other CPU. The cache has no snooping (8.5.3, p. 227): an object both CPUs
share is reached through its cache-through address (`__uncached`, or `CPU_CACHE_THROUGH`), as any data the two
share. `atomic_flag` is a `TAS.B` of its own byte, lock-free; `atomic_is_lock_free` says no for the rest. The check,
[`tests/atomics`](tests/atomics): every operation at every size against the value C11 gives (97 cases), and two races
of `atomic_fetch_add` on one counter, the main program against an FRT interrupt and the master against the slave,
whose sum must be every add; the control, `--control plain`, links an `__atomic_fetch_add_4` that is a plain read,
add and write, and both sums must come out short.

```
python3 sdk/tests/atomics.py build/sdk
python3 sdk/tests/atomics.py build/sdk --control plain
```

The setters of what an interrupt calls hold against that interrupt and against the other CPU (#741, #761, #762, #781).
[`tests/isr_setters`](tests/isr_setters) checks that every handler an interrupt reads through a setter is the one the
program set. [`tests/isr_race`](tests/isr_race) races them. In the timer disc, `scu_timer_t0_set` and `t1_set` are
called 512 times at every point after a fire, and the old handler must never get the first call. In the callback disc,
`callback_set` is called 200000 times against an FRT interrupt about every 320 cycles, and no call may see one pair's
handler with the other's work. In the dual disc, the slave calls `callback_shared_set` 100000 times while the master's
FRT interrupt calls the slot with `callback_shared_call`, and no call may see a mixed pair or one the slave has long
replaced (the SH-2's cache doesn't see the other CPU's stores). Then the slave adds 20000 callbacks to a list of 4
slots with `callback_list_shared_callback_add` while the interrupt calls and clears them with
`callback_list_shared_process_clear`, and every add must be called once. `callback_set` and `callback_call` are for a
slot one CPU sets and reads, as every slot of Janus's is, and cost no more than before #781 (#794). The callback disc
also runs the other way round (#805): the program calls the slot 200000 times with SR's mask at 4, as a handler of a
level-4 interrupt does, while the FRT, at 8, sets the other pair at each fire; `callback_call` reads its pair with the
interrupts masked, and no call may mix two pairs. Each disc carries the code as it was before its fix as a control, and
the control must fail.

```
python3 sdk/tests/isr_setters.py build/sdk
python3 sdk/tests/isr_race.py build/sdk
```

[`tests/dma_refused`](tests/dma_refused) breaks each rule of what the SCU's DMA takes (#1154) at its call, one disc a rule, and
the assert must name it; `--host` checks the rules alone on the PC. [`tests/cd_read_end`](tests/cd_read_end) reads to a disc's
last sector and past it (#1179), and past it with a blocking read, the display on and off (#1197).
[`tests/mic3d_gst_cart`](tests/mic3d_gst_cart) draws a lit scene with its Gouraud tables in the 4 MB cartridge (#1195).
[`tests/mic3d_link`](tests/mic3d_link) draws faces given in the wrong order with `link_type`
0 (#1174), and [`tests/mic3d_divu`](tests/mic3d_divu) has libmic3d in two overlays whose second one overflows (#1168).

```
python3 sdk/tests/dma_refused.py build/sdk
python3 sdk/tests/dma_refused.py --host
python3 sdk/tests/cd_read_end.py build/sdk
python3 sdk/tests/mic3d_link.py build/sdk/tests/mic3d_link
python3 sdk/tests/mic3d_divu.py build/sdk
python3 sdk/tests/mic3d_gst_cart.py build/sdk
python3 sdk/tests/saturn_asset_bones.py build/tools/satasset
```

A V-blank-in callback that lasts past the V-blank-out delays that interrupt and doesn't lose it (#1006): masked in the
SCU's IMS by the BIOS's trampoline, it waits in IST until the handler ends. [`tests/vblank_late`](tests/vblank_late)
holds each of Janus's V-blank-in callbacks until some 8 lines into the display, in 60 fields, and counts as many
V-blank-outs as V-blank-ins. What loses one is a 0 written to its IST bit meanwhile, which its two controls do:
`vdp_frame`'s `after_ist` at 0080 and `scu_ic_status_chg` as it was, a read of IST and then the write, which once a
field is made to wait for the V-blank-out between the two (#1185). With
`vdp_frame`'s `after_pass` the V-blank-out is let through at the callback's end (#1045), and the same 0080 loses none.

```
python3 sdk/tests/vblank_late.py build/sdk
python3 sdk/tests/vblank_late.py build/sdk --sdk <a tree before #1006>/sdk
```

`vblank_late_console` is the disc for a console (#1011): the same cases, on the screen and not on the native's debug port.

A slave stopped while it holds one of the locks both CPUs take, callback-list.c's or atomic.c's, would leave it taken,
and the master's next take would wait for good (#793). Every path of Janus's that stops the slave gives both back once
it is off: SSHOFF in `cpu_dual_comm_mode_set` and `__cpu_dual_restart`, the clock change of
`vdp2_tvmd_display_res_set`, and the crash screen's reset. [`tests/slave_stop_locks`](tests/slave_stop_locks) stops the
slave inside each lock, `callback_list_shared_callback_add` scanning 32768 slots and the generic `__atomic_store`
copying 64 KB, through SSHOFF and through a clock change, and the master's take must return; its control is SSHOFF
alone, as every stop was before, and its take must wait for good. What the slave was writing may be left half written.

```
python3 sdk/tests/slave_stop_locks.py build/sdk
```

picolibc's clocks have a source (#498, [`libc/sys/time.c`](janus/libjanus/libc/sys/time.c)): `time()`,
`gettimeofday`, `timespec_get(TIME_UTC)` and `clock_gettime(CLOCK_REALTIME)` read the SMPC's RTC, a second at a time
and taken as UTC; `clock_gettime(CLOCK_MONOTONIC)` and `timespec_get(TIME_MONOTONIC)` count the FRT of the CPU that
asks, from 0 at its first read, in nanoseconds at the CPU clock in force (which takes the FRT's overflow interrupt,
as `cpu_perf` does); `clock_getres` gives 1 s and one FRT tick. `clock()` is that count in microseconds
(`CLOCKS_PER_SEC` 1,000,000, picolibc's), through Janus's `times()` (#564). A program that reads the pads has the RTC from every
frame's INTBACK; one that doesn't has `time()` ask the SMPC for its status in the window ST-169-R1 gives an INTBACK
(300 us after V-BLANK-IN to V-BLANK-OUT), a wait of up to a frame, and carry the answer on by `CLOCK_MONOTONIC`: a
loop of `time()` calls waits every frame until it has seen one of the RTC's seconds change, and once a second from then
on (#1012). With the display off TVSTAT shows no V-BLANK-IN, so `time()` finds the window on the V counter, as
`vdp2_tvmd_vblank_in_next_wait` does; the console's SMPC answers that INTBACK (#566). `CLOCK_MONOTONIC` needs
no feature macro: Janus's `sys/cdefs.h` defines `_POSIX_MONOTONIC_CLOCK`, which picolibc's `time.h` shows it for
(#565); a strict C11 program asks for POSIX with `_POSIX_C_SOURCE`, as on any system. The check,
[`tests/clocks`](tests/clocks), against the emulator's RTC: the first `time()` within the frames its line left in,
the other calls against it and `gmtime` against Python's, the resolutions, an unsupported clock's `EINVAL`, the
display off's time within 40 ms, one wait a second at most in a loop of `time()` calls with the display off, the clock
the program sets with `smpc_rtc_settime_call()` given at once, the monotonic time between two of the RTC's seconds five apart within three
frames of 5 s (`--span` times another span), `clock()` between two monotonic reads at each end of that span, and
`CLOCK_MONOTONIC` read from a file built as strict C11 (and compiled alone: without Janus's `sys/cdefs.h` it must not
build), on a disc that asks the SMPC and one that reads the pads; the control,
`--control none`, has the clocks Janus had before, none, and every check but the last line must fail.

```
python3 sdk/tests/clocks.py build/sdk
python3 sdk/tests/clocks.py build/sdk --control none
python3 sdk/tests/clocks.py build/sdk --span 30
```

An existing C library builds against Janus as it is and its own tests pass (#48): cJSON (MIT), at the commit the
submodule [`tests/cjson/cJSON`](tests/cjson) pins (v1.7.19; `git submodule update --init sdk/tests/cjson/cJSON`).
Its Unity suite is one disc per test program, as cJSON's own CMake makes one executable per test, with Janus's
flags, and Unity's report goes out through `printf` and `--sci-out`. It exercises `strtod`, `sprintf`'s `%1.15g`
and `%1.17g`, `sscanf`, `localeconv`, libm and `malloc`. Every test passes but one, which the check expects:
`print_number_should_print_positive_reals` wants glibc's `3.1415926535897931` for `%1.17g`, and picolibc prints
the shortest digits that read back as the same double, `3.141592653589793`
([`../docs/decisions.md`](../docs/decisions.md)). `parse_examples` and `json_patch_tests` read their inputs with
`fopen`, from `inputs/` and `json-patch-tests/`, which their discs hold (`FOLDERS`, below). The discs put the
master's stack at the top of low work RAM, because `misc_tests` nests calls 10,000 deep, more than the default
stack holds (#194). The control wraps `strtod` so that every number cJSON reads comes back one more, and must fail
`parse_number` as the same control fails it on the host; the files' control changes one byte of
`inputs/test9.expected` on its disc, and must fail `parse_examples`' test9 as the same file fails it on the host.

```
python3 sdk/tests/cjson.py build/sdk
```

An extended standard library builds against Janus with a Saturn platform and its own tests pass (#95): libGimbal
(MIT), the fork cheviman/libgimbal, branch saturn, at the commit the submodule
[`tests/libgimbal/libgimbal`](tests/libgimbal) pins (#845), with its own three submodules tinycthread, tiny-regex-c and
lz4 (`git submodule update --init --recursive sdk/tests/libgimbal/libgimbal`); `--libgimbal DIR` takes another
checkout of it. The fork's Saturn platform is `GBL_SATURN`, set from `__SH2__` (and from
`CMAKE_SYSTEM_PROCESSOR sh2` in its CMake). Janus has libfiber, cooperative fibers with no scheduler and no mutex, so
libGimbal is built threadless: tinycthread's `TINYCTHREAD_ENABLE_THREADS` off, as libGimbal's GameCube and Wii builds
do; its atomics are Janus's `__atomic_*` calls (#497). Loads of
unaligned words go through `memcpy` on the Saturn (`GBL_STRICT_ALIGNMENT`), since the SH-2 takes an address error on a
longword access off a 4-byte boundary. The suite is libGimbal's own GimbalTests, 52 suites and 1126 cases on the host;
it does not fit in the 1 MB of high work RAM (about 2.2 MB of suites and 1 MB of library code), so the fork's
`test/CMakeLists.txt` makes 13 discs, one per range of suites in the scenario's order (`GimbalTests_<first>_<last>`),
and the ranges' reports one after the other must be the host's report case for case, in order, and every disc's verdict
must pass; a suite skipped whole fails the check. `GblBitViewTestSuite` used to skip itself on a big-endian CPU, but
GblBitView only reads and writes bytes, so the fork runs it on the SH-2 too, with a case across a 32-bit word's end
that a read by words would get wrong on a big-endian CPU (#503): the Saturn runs all 1126 of the host's cases. The
host control is the fork's own CMake build with the host's compiler, threads off as well. The discs never turn the
display on: `time()` finds its window on the V counter (#566). The test times printed are whole seconds, as GblTimer
times with `TIME_UTC`, which is the RTC's.
The scenario gets argc 0 and an argv holding only NULL from Janus's start (#499). The control is the range that holds
`GblHashTestSuite` built with `LIBGIMBAL_CONTROL=ON`, which puts back the plain unaligned load; only
`GblHashTestSuite_murmur_` changes (0x320 to 0x2dc bytes), and the disc must stop with the CPU's address error inside
`GblHashTestSuite::murmur`, after the same cases as the check's disc. [`tests/libgimbal/ram.c`](tests/libgimbal/ram.c)
registers libGimbal's types against the same program without the call: `.text` +337,288 bytes, `.rodata` +25,116,
`.data` +1,968, `.bss` +960; the type registry's init takes 55 heap blocks, 15,244 bytes, for 19 types.

```
python3 sdk/tests/libgimbal.py build/sdk
```

A library that brings its own CMake, added with `add_subdirectory`, makes its targets with the toolchain alone, so
they would compile with none of what a program's sources get. `saturn_target_compile(<target>...)` (#500) gives each
target a program's compile: Janus's options and its Release or Debug flags, `janus.specs` and `janus-assert.specs`,
the stage's include folders (system folders, as a program's are) and definitions, and the stage built before it; not
a program's log threshold, so a library's log lines take `<sys/log.h>`'s default. It takes them as properties and
doesn't link `saturn_program`, so it serves a library that installs and exports its target (cglm, whose export would
need `saturn_program` too) and one whose CMake links with either signature of `target_link_libraries` (libGimbal the
plain one, sh4zam the keyword one), which CMake doesn't let one target mix; the discs link `saturn_program`
themselves. It refuses a name that is no target and an INTERFACE library, which compiles nothing.

```cmake
add_subdirectory("${LIBGIMBAL_DIR}" libgimbal)
saturn_target_compile(libGimbal tinycthread TinyRegexC lz4_static)
```

How much stack and heap these discs take is measured (#535): the same discs with
[`tests/memory_peaks/peaks.c`](tests/memory_peaks/peaks.c) added, which counts malloc's blocks inside the allocator,
paints the stack before `main` and prints both peaks when the program ends; any program can add it to its `SOURCES`.
libGimbal's go 28,092 bytes down the stack and take 126,584 of heap at most, sh4zam's 18,444 and 48,612. The control
holds a block of 4 KB and makes a call 96 KB deep, and every disc's figures must show both:

```sh
py sdk/tests/memory_peaks.py build/sdk --sh4zam <sh4zam's fork> --cglm <cglm> [--control]
```

The linear algebra of sh4zam (MIT) builds on its Saturn target and its own tests pass on the float API (#96): the
fork cheviman/sh4zam, branch saturn, given as `--sh4zam DIR`, with the libGimbal fork above as its test framework
and cglm (MIT, at the commit sh4zam's submodule pins, `--cglm DIR`) as its reference. On `__SH2__` the fork's target
is `SHZ_SH2`: its float functions are sh4zam's C code, which the SH-2 runs on libgcc's soft float; the Saturn's own
fixed-point functions are apart (`shz_fixed.h`, below). The tests are C++23, which the fork's discs
compile with `-std=gnu++23` after Janus's `-std=c++17`, and a disc per suite, as the eight are 1.8 MB of code at -Os.
The eight suites run (scalar, trig, vector, quat, matrix, XMTRX, memory, complex) and each gives the host's cases,
in order and with the same status. The XMTRX suite's disc is larger than high work RAM, by 183,120 bytes at Release:
every disc puts the functions and tables whose names hold `xmtrx` in low work RAM (`LOW_WORK_RAM_SECTIONS`, below,
#502), and libstdc++'s ryu tables too, which leave that disc's heap 138 KB (21 KB with the first alone, not enough for
libGimbal), with the master's stack, 640 KB, above them. The memory suite's `.bss` ran 93 KB past high work RAM's
end: its memcpy buffers, 211 KB, go to low work RAM's zeroed part with `.bss` patterns (#532), but those its
alignment sweeps copy over 33,792 times, which run faster from high work RAM. The benchmarks are
off on both sides. The control links the scalar
suite with [`tests/sh4zam/control_mulsf3.c`](tests/sh4zam/control_mulsf3.c), a `__mulsf3` one unit in the last
place off, and must fail `shz_scalar_test_suite::sqrtf`. The host's run is C++23 too and includes `<print>`, so it
needs a host compiler whose library has it: on Windows MSVC from Visual Studio 2022 17.7; on Linux GCC 14 or later
(Ubuntu 24.04's g++ is 13: `apt install g++-14`), or clang with libc++ 18 or later; on macOS Xcode 16's clang is
not confirmed (the script's header says why). The script tries CMake's default compiler, then `g++-14`, `g++-15`
and `clang++` with libc++, each with a one-line test compile, and fails in one line when none has `<print>`.

```
python3 sdk/tests/sh4zam.py build/sdk --sh4zam <fork> --cglm <cglm>
```

The fork's fixed-point API (`<sh4zam/shz_fixed.h>`, #96) is the same shape on 16.16 numbers, over gamemath and the
SH-2's divider: `shz_fx_vec3_normalize`, `shz_fx_quat_slerp`, `shz_fx_mat4x4_mult`, 213 calls. Each has its tolerance
written before it in the header: how many steps of 1/65536 it may be from cglm on float. `sh4zam_fixed.py` checks
that on the emulator and on the PC, that both give the same numbers, and that a control five steps off fails; then
prints what each call takes against the float API. It needs GCC or clang for the PC's half, as `host.py` does.

```
python3 sdk/tests/sh4zam_fixed.py build/sdk --sh4zam <fork> --libgimbal <fork> --cglm <cglm>
```

A program reads the disc's files with stdio (#195): `fopen(path, "rb")`, `fread`, `fseek`, `ftell` and `fclose` are
picolibc's, over libjanus's `open`, `read`, `lseek` and `close`, which find the path with `cdfs_path_find`
(`kernel/fs/cd/cdfs.h`) and read through the CD block (the first `open` initializes it). A `read` takes all the
sectors it touches with one Play (`cd_block_bytes_read`, #911): the whole ones go straight to the caller's buffer, at
any address, and the first when the bytes start inside it and the last go through the file's one-sector buffer, which
keeps the last for the next `read` (2,048 bytes of the heap, taken by `open` and given back by `close`, #1220); before
#911 each sector was a Play of its own, a seek a sector. picolibc's `fread` goes through its own 512-byte buffer,
built with its fast-bufio option (#917): it copies what the buffer holds, and hands the rest of the request to `read`
whole when it is 512 bytes or more, so a big `fread` is one Play; a smaller rest refills the buffer with a `read` of
512 bytes. A file read in order, from its start or from the sector after the last one read, has the drive go on to the
file's end, so whatever the pieces it takes one Play (#1023, `cd_block_ahead_read`, below); a `read` anywhere else
asks for its own sectors and no more. A toolchain built before #917 takes each byte through `getc` and calls `read`
512 bytes at a time, a Play a sector. `saturn_add_disc(... FOLDERS <folder>...)` puts each folder in the disc's root
under its own name with all it holds, and `FILES` puts files there; any name goes: satdisc gives the BIOS's ISO 9660
tree an 8.3 name for each and keeps the names as they are in a Joliet tree, which is where `fopen` looks, so a program
opens `"<folder>/<path>"` exactly as the build's folder names it (case included). `ISO9660_FULL_NAMES` gives the
BIOS's tree full ISO 9660 names instead of 8.3 ones (up to 31 characters with the '.', as SaturnRingLib's discs have
them, #248): what a program that reads that tree itself (GFS) sees; `fopen` still finds the Joliet names. On the
console (SAROO) such a disc boots and shows what the native shows; the console's own drive is pending (#324,
`docs/decisions.md`). The disc folder (`<name>.cd`) doesn't say which names the build chose, so the native emulator
boots one built with `ISO9660_FULL_NAMES` with `--full-names`.

`saturn_add_disc(... DISC_ORDER <file>...)` puts those files' sectors one after another, in the order given, right
after the program's, and the rest after them (#912): a load that reads its files one after another then finds them
under the pickup. Without it the root's files go first, by name, and then each folder's. A file is its path on the
disc or, for one of `FILES` or `COMPRESSED`, the file as it is written there:

```cmake
saturn_add_disc(mygame
	SOURCES main.c
	FILES data/TITLE.BIN data/MENU.BIN
	FOLDERS MAP
	DISC_ORDER data/TITLE.BIN data/MENU.BIN MAP/LEVEL1.BIN MAP/LEVEL2.BIN
)
```

A name that isn't a file of the disc, or comes twice, stops the build. The directories stay in ISO 9660's order, so the
program is still the root's first file, the one the BIOS reads; a root file whose name would come before `A.BIN` there
(`01TITLE.BIN`) is refused, with or without an order. The order is the image's: the disc folder has none, and the
native emulator charges no seek by distance (cheviman/saturn-chevoz#284), so what an order saves is measured on a
console's own drive. The check, `tools/tests/satdisc_test.py`, reads the files' sectors out of the image's directories;
its control is the same disc without the order.

`fopen` only reads: a mode that writes (`"w"`, `"a"`, `"r+"`) gives `NULL` with `errno` `EROFS`; a missing file
`ENOENT`, a folder `EISDIR`, a file in the middle of a path `ENOTDIR`, a ninth file open at once `EMFILE`
(`FILE_OPEN_MAX`, `libc/sys/file.c`), and a heap with no room for the file's buffer `ENOMEM`. The check,
[`tests/file`](tests/file): the program opens and reads files of [`tests/file/data`](tests/file/data) (lower case, a
space, a long name, a file of three sectors read whole, across a sector's end and past its end, two read in turns)
against the same file linked into the program, every error above, eight files read at once, the heap after 32 opens
and closes and with no room, and by nm what naming `fopen()` brings (#1220); the control's disc has one byte of the
long file changed, and only the check that reads it must fail.

```
python3 sdk/tests/file.py build/sdk
```

The check of `fread`'s reads, [`tests/file_reads`](tests/file_reads) (#911): a pattern file of the OutRunners pack's
size (2,834,640 bytes, 1,385 sectors; cd_reads' pattern, every word naming its sector and its place in it) read
through `fread` at odd places and lengths: one byte, part of a sector, across a sector's end, whole sectors, a record
that starts and ends inside sectors, both into an odd address, 40 reads in turns, the file's end, a record with a
read hook set (one that reads as the CD block does and counts its calls), two reads within the buffer's sector, the
whole file in one `fread` into the 4 MB RAM cartridge, and 5,000 bytes at 8 places. Every byte is checked against
the pattern; the whole file's read and each place's are timed. `tests/file_reads.py` writes the file, builds the two
discs, runs them with `--cart ram-4m` and counts the Plays each read sends between the program's marks (Get Filter
Mode, in the native's `--events`) against a model of the two layers a read goes through: picolibc's 512-byte stdio
buffer, with or without its fast-bufio option as the toolchain's `picolibc.h` says (`--fast-bufio` names it), over
`read()` after #911 (one Play for what the buffered sector doesn't hold, three hook calls at most) and #1023 (none for
the piece after a read in order) or before it (a
Play a sector). The control disc has one byte changed, and only the reads that cover it must fail; `--control` runs
the same discs built on the SDK before #911, where the bytes pass and the Plays are the old ones. On the native's ODE
drive the whole file takes 36.9 s and 1,385 Plays with the toolchain built without fast-bufio, before #911 and after
it; with fast-bufio's `fread`, 18.5 s before #911 and 9.2 s, one Play, after it. With the toolchain built with
fast-bufio (#917), the console's drive reads it in 9.4 s with one Play, 184.7 s before.

```
python3 sdk/tests/file_reads.py build/sdk
```

`cdfs_index_make("/", files, capacity)` (`cdfs.h`, #1115) reads a folder once and finds its files from memory from then on,
for every caller: `cdfs_path_find`, `fopen`, `fs_load`, the overlays and libcodec's streams. `cdfs_path_find` keeps the last
folder's sector by itself, but not while a read hook is set, as libcodec's is while a stream plays from the disc: each file
opened then is a seek to the folder and another back, some 0.4 s on the console's drive. A game that loads under its music
makes the index at the start. It takes 12 bytes a file, in the program's memory; it ends with `cd_block_init()`, a changed
disc or an open tray, and what it hasn't is looked for on the disc.

The check, [`tests/cd_index`](tests/cd_index) (#1115): the disc's 17 files, one with a name only Joliet has, looked up with a
read hook set that counts the sectors. Each must be the one the disc gives, with none read; a missing file and every file
after `cd_block_init()` must read. Its control, the same disc with no index, must read for each:

```
python3 sdk/tests/cd_index.py build/sdk
```

A file read in pieces, in order, is one trip of the drive with `cd_block_ahead_read(fad, offset, buffer, length, sector,
ahead)` (`cd-block.h`, #1023). `cd_block_sectors_read` ends its Play with what it reads and the drive pauses; on the
console's drive the next piece then waits 131 ms for it to read again, as long as 19 sectors take. This one takes how many
sectors the program will read `ahead` of the piece, the rest of the file's: the Play goes on for them, they wait in the CD
block (partition 0, of its 200 sectors), and the call that begins where the last one ended takes them from there. `read()`
and `fread` use it, and libsgl's `GFS_Fread`. Nobody else sees those sectors: any other read, a background one
(`cd-block/read.h`), a sound or a movie from the disc, `cd_block_init()`, a command of the program's that would meet them
(a Play, a pause, a filter's or partition 0's) and a changed disc end the trip first, by itself, and the next piece starts
another. Get Status and the other commands that only ask leave it, and so do the ones on the program's own partitions. A
program that writes the CD block's registers itself calls `cd_block_ahead_end()` before. For a read while the game runs,
`cd-block/read.h` is the one: this one waits for its sectors.

The check, [`tests/cd_ahead`](tests/cd_ahead) (#1023): a file of 305 sectors in one go, in pieces of 5 with a Play each and
in pieces with `cd_block_ahead_read`, 10 ms of work after each, and with `fread` a sector at a time; then with each other
use of the CD block in the middle, the CD block left to fill, the drive stopped behind Janus's back, and commands from the
V-blank-in handler. Every byte, the Plays of each case and its time are checked. On the native's console drive the file
takes 2,165 ms in one go, 10,611 in pieces with a Play each and 2,209 in one trip. Its controls: the pieces with a Play
each, and a trip that doesn't end for the program's own Play, which then gets the file's sectors for its own:

```
python3 sdk/tests/cd_ahead.py build/sdk
```

The console's run sheet (#911), on a US Model 2 with a SAROO (a 4 MB RAM cartridge by default):

1. Build the disc with `--keep <folder>` and copy `file_reads.cue` and `file_reads.iso` from `<folder>/build` into a
	folder of its own on the SAROO's SD card (`ISO`), its first character used by no other folder there, the files
	renamed to a name of their own (the cue's FILE line with them). List the folders before and after; no game is
	deleted.
2. Start it from the SAROO's menu. The page shows `file_reads 0.1.0 (#911)`, then a line a check as each ends, the
	hook's calls, the whole file's time, each place's time and `file_reads: 13 of 13`. Photograph the whole page.
3. What it should read: every check `ok`; `hook calls 4` from a toolchain without fast-bufio, `hook calls 3` with
	it; the whole file's and the places' times, recorded: the SAROO serves sectors at its own pace, not a drive's, so
	they aren't compared with the native's.
4. The console's own drive, with the same disc on a CD-R: every check but `the whole file` (no RAM cartridge, unless
	one is in the slot) must be `ok`; the places take a seek each (#911 asks whether its Get Then Delete Sector Data
	gets WAIT while the drive plays, #821: the read now asks it again, and the bytes must still be right).
5. The photos go to #911.

The check of full names, [`tests/long_names`](tests/long_names): a disc with `ISO9660_FULL_NAMES` and the data folder
of SaturnRingLib's sample "VDP2 - RBG0 Rotation Parameters" by its names, whose program lists the folder through
the primary volume with libjanus's `cdfs_filelist` (each record with the file it points at), finds there the names
the sample opens through GFS and opens every file with `fopen`; the control is the same program on a Level 1 disc,
where the long names are the 8.3 ones (#248). The program also prints its version and the root's A.BIN and
ABS.TXT sizes, so a photo of a console run says which build's disc ran. Each disc runs as its image and as its disc folder (`--full-names` for
the full names one), and that folder without `--full-names` must be refused, as satdisc refuses it in Level 1:

```
python3 sdk/tests/long_names.py build/sdk
```

The check of the file listing sample, [`tests/files_sample`](tests/files_sample): a port of libyaul-examples' cd-block, which lists the disc's root and scrolls it (#80). The program runs on discs of 8 and 154 entries, checking the initial listing and the scroll; the control is the SDK before the fix, where the 154-entry listing scrolls wrong.

```
python3 sdk/tests/files_sample.py build/sdk --emulator <chevoz_headless> --bios us --bios-dir <folder>
python3 sdk/tests/files_sample.py <build of the SDK before #80> --control --emulator <chevoz_headless> --bios us --bios-dir <folder>
```

The check of the software blending sample, [`tests/blend_sample`](tests/blend_sample): a port of libyaul-examples' vdp1-software-blending, which moves an additive flare with the pad (#79). The test compares the frame dot by dot with a model at start, after Down held, and after Down and Right held; the control is the SDK before the fix, where the flare is added twice, and the control-clamp is the current SDK with the example's original clamp, where the writes go past the frame buffer.

```
python3 sdk/tests/blend_sample.py build/sdk --emulator <chevoz_headless> --bios us --bios-dir <folder>
python3 sdk/tests/blend_sample.py <build of the SDK before #79> --control --emulator <chevoz_headless> --bios us --bios-dir <folder>
python3 sdk/tests/blend_sample.py build/sdk --control-clamp --emulator <chevoz_headless> --bios us --bios-dir <folder>
```

The check of the VDP1 render callback's count, [`tests/vdp1_callback`](tests/vdp1_callback): a program that syncs 20 lists per interval mode (0, -1, -2, -3, 1, 2) and counts the render callback's calls (#79). The fixed SDK gives 20 callbacks for 20 lists in every mode; the control is the SDK before the fix, where the count is wrong for modes -2, -3, 1, and 2. Two more sets check a render callback longer than the V blank (#437): `long` runs every mode with a callback of 190 lines and the pad's Down held, read at every list, then released after them while the disc syncs more lists until it reads the release; `vblank` syncs every list of the automatic mode inside the V blank. Every list must finish with one callback, and the long discs must read Down and its release. Their control is no flag: run against the SDK before #437, `--set long` must fail (0 never finishes its first list, -1 never reads the release) and so must `--set vblank` (no callback for its lists).

```
python3 sdk/tests/vdp1_callback.py build/sdk --emulator <chevoz_headless> --bios us --bios-dir <folder>
python3 sdk/tests/vdp1_callback.py <build of the SDK before #79> --control --emulator <chevoz_headless> --bios us --bios-dir <folder>
python3 sdk/tests/vdp1_callback.py <build of the SDK before #437> --set long --emulator <chevoz_headless> --bios us --bios-dir <folder>
python3 sdk/tests/vdp1_callback.py <build of the SDK before #437> --set vblank --emulator <chevoz_headless> --bios us --bios-dir <folder>
```

The check of the VDP1 order lists, [`tests/vdp1_orderlist`](tests/vdp1_orderlist) (#726, #727, #759): a program
allocates two lists of 5 entries with `vdp1_cmdt_orderlist_alloc`, with a guard after each block, ends one with
`vdp1_cmdt_orderlist_vram_patch` and the other with `vdp1_cmdt_orderlist_end`, and sends each to VDP1 VRAM through
`vdp1_sync_cmdt_orderlist_put`, the SCU's indirect DMA as vdp_sync starts it; past each list's last entry a trap entry copies a marker table, so a list whose end the
SCU misses shows it in VRAM. What each must give is Sega's list of SCU specification changes, item 25: 12 bytes an
entry, the table on the boundary of the power of two its size rounds up to (32 at the least), and bit 31 of the
last entry's read address ending it, the same word both ways. `--control alloc` builds the program with the
allocation as it was before #726 (one entry): its size and guard checks must fail and the rest pass;
`--control patch` with `vram_patch` as it was before #727 (the bit in the byte number): its end word, its trap
and the two lists' agreement must fail and the rest pass; `--control assert` with the asserts `_vdp1_dma_transfer`
had before #759 (DxR and DxC not 0, which an indirect handle never has): the first list stops on the assert, so
the lines after it, the done line and the check that no assert came must fail, and the rest pass.

```
python3 sdk/tests/vdp1_orderlist.py build/sdk
python3 sdk/tests/vdp1_orderlist.py build/sdk --control alloc
python3 sdk/tests/vdp1_orderlist.py build/sdk --control patch
python3 sdk/tests/vdp1_orderlist.py build/sdk --control assert
```

The VDP1's two frame buffers share one CPU window, `VDP1_FB(offset)` from 0x25C80000 for 256 KB: the CPU reaches
only the screen being drawn, and the 256 KB after it are reserved (ST-013-R3, p. 18). `VDP1_FB_POINT`, which put
the other buffer there, is gone (#725). The check, [`tests/vdp1_fb_point.py`](tests/vdp1_fb_point.py), compiles a
file that includes `<janus.h>` and `<vdp1/vram.h>` against a build's headers and stops if the macro is defined;
`--control` runs it on a build of a tree from before #725, where it must be found.

```
python3 sdk/tests/vdp1_fb_point.py build/sdk
python3 sdk/tests/vdp1_fb_point.py <build of the SDK before #725> --control
```

The check of a lost INTBACK answer, [`tests/intback_drop`](tests/intback_drop) (#443): the `drop` disc reads the pad's Down, masks the SMPC's interrupt across one VBLANK-IN so that the INTBACK issued at the first gets no answer, counts the fields of the next 60 that complete a collection and waits for Down released; the `none` disc does the same without the mask. Both must read Down, complete collections after it and read the release. An INTBACK still pending at the VBLANK-IN after its own, with SF ready, ran out of time (ST-169-R1 p.50) and is dropped and issued again. The control is no flag: run against the SDK before #443, `drop` must fail (no collection after the drop, the release never read: the pads stay dead) and `none` pass.

```
python3 sdk/tests/intback_drop.py build/sdk --emulator <chevoz_headless> --bios us --bios-dir <folder>
python3 sdk/tests/intback_drop.py <build of the SDK before #443> --emulator <chevoz_headless> --bios us --bios-dir <folder>
```

A program whose V-blank-in work goes before the peripheral read asks for the INTBACK after its VBLANK-IN callbacks
(`smpc_peripheral_intback_t`'s `after_callbacks`, #835): it goes at the end of Janus's handler, in ST-169-R1's window
(p. 17; p. 56), with acquisition time optimized not before 300 us from VBLANK-IN, and none goes out where the
callbacks end past VBLANK-OUT, or in the last 50 us before it, which the send itself takes (`missed` is called,
and may send one itself). The check,
[`tests/intback_after`](tests/intback_after), runs a callback of 0, 1500 and 3500 us and reads the native's
`--events`: every field whose callback ended before VBLANK-OUT has one INTBACK after it, in the window, and the ones
that ran past it none. Its controls must fail: `intback_after_sends` sends past the window from `missed`, `intback_after_off` doesn't
ask for the option. libsgl asks for it with slIntFunction's function set, and sends past VBLANK-OUT too, as SGL does
(`sgl_system.py`'s intf_f1_6400 and intf_f1_6800).

```
python3 sdk/tests/intback_after.py build/sdk --emulator <chevoz_headless> --bios us --bios-dir <folder>
```

A program that wants a command sent in the INTBACK's own order asks for it with `smpc_smc_queue` (`smpc/smc.h`, #932): up
to 4 wait, and the VBLANK-IN handler sends one a field, 300 us in, and then that field's INTBACK (ST-169-R1 pp. 17 and
18). The ports are `smpc/port.h` (#932): a port's seven pins, their directions, who drives it and its latch of the
VDP2's counters. A port the program took is asked for in 0-byte mode, so the INTBACK leaves it alone. What an INTBACK
brought is whole when `smpc_peripheral_intback_t`'s `complete` is called, with the SMPC's status too after
`smpc_peripheral_intback_status_request`.

A program that needs more asks for it (#948): `smpc_smc_queue_config_set` gives the queue memory of the program's and
sends all of it in one VBLANK-IN; `smpc_peripheral_intback_t`'s `due` is asked at each VBLANK-IN whether its INTBACK goes
out, so a program of 2 fields a frame can have one a frame, and its `status_ready` gets the status as soon as it
comes; `smpc_peripheral_intback_status_every_set` asks for the status every time; and with
`smpc_peripheral_guns_auto_set(false)` the program puts a Virtua Gun's port in direct mode itself.

A wheel can push back (#1071): `smpc/wheel_force.h` plays a spring, a constant force and a shake on the wheels whose
adapter makes them. The adapter is ours, an Arcade Racer to the SMPC, and
[`../docs/wheel-force.md`](../docs/wheel-force.md) is its protocol: lines, bits, times, checksum, limits and versions,
all an adapter needs to be built from. The program says a force once and Janus sends it after a field's INTBACK, again
every 4 fields while it lasts, for as long as the program reads its peripherals. Only a port with a wheel directly on it
is asked, so the other devices never have a line driven. A message takes the master 9,800 cycles (0.37 ms) and what the
adapter takes to answer, 0.1 ms at 2 us an answer and 0.48 at the 10 it may take (native emulator; //? the console's
time for an access to the SMPC isn't measured).

[`tests/wheel_force`](tests/wheel_force) builds the sender on the PC against a model of the adapter written from the
document: every bit and time of a message, a fault at each of its 48 edges, a late adapter, a program that hangs, other
devices. Its controls spoil a bit, a time and the timeout, and break the library one rule at a time.
[`tests/wheel_force_disc.py`](tests/wheel_force_disc.py) runs the input sample's 15 cases asking for forces on both
ports, which must give the same frames, and times the message:

```
cmake -S sdk/tests/wheel_force -B build/wheel_force
cmake --build build/wheel_force --config Release
ctest --test-dir build/wheel_force -C Release --output-on-failure
py sdk/tests/wheel_force_disc.py build/sdk
```

libsgl's port functions, slRequestCommand, Smpc_Peripheral and Smpc_Status are these.
[`tests/sgl_smpc`](tests/sgl_smpc) checks each register access of a call against the record, and
[`tests/sgl_entries`](tests/sgl_entries) the entries and the status at each slSynch and the commands of each frame.

```
python3 sdk/tests/sgl_smpc.py build/sdk --emulator <chevoz_headless> --bios us --bios-dir <folder>
python3 sdk/tests/sgl_entries.py build/sdk --emulator <chevoz_headless> --bios us --bios-dir <folder>
```

A program's SMPC command and the INTBACK Janus sends at VBLANK-IN don't meet (#556): `smpc_smc_*_call` reads SF at 0
and sets it with this CPU's interrupts masked, so the VBLANK-IN handler finds SF busy and skips that field's INTBACK.
The check, [`tests/smpc_race`](tests/smpc_race), on the native emulator: SNDOFF and SNDON sent at a phase swept
across VBLANK-IN (388 shots) while the pads are read every field; in the native's `--events` no command may reach
COMREG without a read of SF at 0 since the one before (ST-169-R1 p. 19), and every answer's OREG31 must be its
command. The control, `smpc_race_control`, sends them as before #556 and must show such dual issues. The other CPU
doesn't meet them either (#745): the read of SF and its write are taken under a TAS.B lock in work RAM that both
CPUs and the VBLANK-IN handler take (`smpc_smc.c`); the handler tries once and skips its INTBACK
when the slave holds it. `smpc_race_slave` sweeps the same commands from the slave, and `smpc_race_slave_control`
sends them as after #556 (the slave's own interrupts masked, nothing against the master) and must show dual issues.
Nothing takes SF between a command's end and the read of its result either (#757): the SMPC writes a command's code
to OREG31 when it begins one (ST-169-R1 p. 21), so `smpc_smc_call` and `smpc_rtc_settime_call` keep the lock from the
take of SF until OREG31 is read (`smpc_smc_hold`, `smpc_smc_release`), with interrupts on: the VBLANK-IN handler
skips that field's INTBACK and the other CPU waits for the lock. The `_tail` discs (`smpc_race_tail` and
`smpc_race_slave_tail`) time each shot's SNDOFF to end at VBLANK-IN instead of starting there; their controls send the
commands as before #757 (OREG31 read after the lock is given back) and must read OREG31s that aren't their command's.
A handler that sends a command never meets one taken and not yet sent (#779): once SF is taken only a command clears
it, so `smpc_smc_send` and `smpc_smc_hold` write the parameters and COMREG under the take's own mask, and a handler
comes before the take or after COMREG. The `_nested` discs sweep the master's FRT compare across main's SNDOFF, its
handler sending SNDON: `smpc_race_nested` must end, with handlers on both sides of main's take and COMREG, and
`smpc_race_nested_control`, which sends as before #779 (`raw.h`'s take, then COMREG), must hang there, as the
slave reports on its SCI. Not measured on the console.

```
python3 sdk/tests/smpc_race.py build/sdk
```

After its sweep each disc but the nested ones shows its shots and its wrong answers, for a photo of a console: 0 on
Janus's discs, more than 0 on the two `_tail_control` (133 and 174 on the native, 24-12-2026).

INTBACK's port 2 in 0-byte mode through `smpc_smc_intback_call` (#791): the call masked IREG1 with 7FH and dropped bit 7,
P2MD1, so P2MD 11 (ST-169-R1 p. 37: the port is not accessed and its data is left out of the result, figure 3.11, p.
63) went out as 01. The mask is now FAH, the fields p. 37 defines (bits 7-4, 3 and 1). The disc,
[`tests/smpc_intback_p2md`](tests/smpc_intback_p2md), puts a 6P multitap of six pads on each port, so the result is 38
bytes against a batch's 32 OREGs: with port 2 in 15-byte mode the first batch is full (NPE) and a second brings the
rest, and with P2MD 11 the result is port 1's 19 bytes, one batch, no NPE. Its control disc sends as the call did before
#791 and must read the 38 bytes in two batches with P2MD 11 too. The bytes past the result aren't read: ST-169-R1 doesn't
say what they hold (the native leaves the last batch's, and OREG31 reads the command's code). The SR's port mode bits
aren't read either: the manual shows them (figure 3.13) without saying they echo IREG1.

```
python3 sdk/tests/smpc_intback_p2md.py build/sdk
```

SETTIME's parameters where ST-169-R1 puts them (#749): `smpc_rtc_settime_call` writes the day of the week in IREG2's
bits 7-4 with the month and the day in IREG3 (p. 46), the layout INTBACK's status gives back in OREG1-7 (p. 39);
before #749 the day went in IREG2 and the day of the week in IREG3. `smpc_rtc_time_bcd_to` also put the year's BCD
digits in reverse order (1996 became 6991H). The disc, [`tests/smpc_settime`](tests/smpc_settime), sets Saturday
05-12-2026 12:34:56, reads it back from Janus's INTBACK and compares every field; its control sets the same date the
old way and must read day 06; it puts the clock back at the end (the time it had plus the disc's seconds) and the
check reads that date back. On the console (SAROO, 13-12-2026) the fix read every field back and the control
read day 06; the SMPC keeps the day of the week it is sent (the control's 5) where the native counts it from the
date (0), so the check shows that day of the week without failing on it.

```
python3 sdk/tests/smpc_settime.py build/sdk
```

Two console discs with no check of their own, since their answer is the console's (SAROO). The first is
[`tests/smpc_intback_when`](tests/smpc_intback_when) (#744). ST-169-R1 p. 17 says INTBACK goes out 300 us after
VBLANK-IN or later, while p. 56 allows it before that. The disc sends 30 counterbalanced rounds at 300 us before
VBLANK-IN, at VBLANK-IN and at 600 us after it (the control). It counts the status, the RTC and the pad data each
case gets back. On the console (13-12-2026) all three got 30 statuses, RTC times and pad answers out of 30: p. 56
holds, and Janus keeps sending INTBACK at VBLANK-IN. The second is [`tests/smpc_pad_dump`](tests/smpc_pad_dump) (#747): it shows both ports' status,
ID and data bytes as Janus collects them, and every distinct frame it saw. A 3D pad goes in port 1 with its mode
switch flipped both ways, and a standard pad goes in port 2 (the control).

The same folder builds `smpc_intback_when_ope0` (#826), libsgl's INTBACK (the pads alone, acquisition time
optimized; p. 56 issues it from 300 us after VBLANK-IN) at the same three points, a standard pad in port 1, 30
rounds each in rotation and then 30 shots in a row at each point, one a field as libsgl sends it (every other
field at -300 us, where a shot waits two fields for its answer). It counts the pad answers, and as late the ones
that came at or after the next VBLANK-IN (p. 50's time over). The control was -300 us, outside the window, expected
30 late from the console's #426 run; the console (16-12-2026) gave no answer there at all, and 30 pad answers, none
late, at the other two points: libsgl's INTBACK stays at VBLANK-IN ([`decisions.md`](../docs/decisions.md), #826;
the native's difference is #839).

The check of Janus's frame, [`tests/vdp_frame`](tests/vdp_frame) (#582): `vdp_frame.h` paces a program's frames
(a count of fields run down at each VBLANK-IN, the wait for the frame's end) and makes the frame's steps at the
VBLANK-IN (the VDP2's registers from Janus's shadow by the CPU or an SCU DMA, the rotation tables, the count) and
at the VBLANK-OUT (FBCR, the program's list), and calls the program's function after Janus's VBLANK-IN handler at
a mask of its own, each an option. `count_at` picks the V blank's end that steps the count: the VBLANK-IN, the
default, or the VBLANK-OUT, where the list then goes when the count runs out. `list_each_wait` keeps the list of every
`vdp_frame_wait()` waiting, returned at once or not, the newest in place of the one before (#550,
[`tests/sgl_synch.py`](tests/sgl_synch.py)). A Janus program that doesn't start a frame keeps `vdp_sync`'s pacing. The disc
runs sixteen phases: four of the hand-over (registers by DMA and by the CPU, at every V blank of the count's with no
frame ended, and none), seven of the count's rule
at 0 (kept, made up, made up with frames too short for it, reloaded, interlace's own rule, and a wait in the V blank
with a count that stays and one that goes on), five of the rotation tables, and the DMA's end with and without the
wait. `vdp_frame.py` runs it on the native with `--sci-out` and `--events`, and judges what it prints against the
rule in `vdp_frame.h` (each wait's V-blank-ins and V-blank-outs, the count at every VBLANK-IN, the mask the
function runs at, the tables' first longword) and the hand-over phases' bus events against the manuals: the 144
register writes in order inside the V blank (ST-058-R2), the function's mark after them and the SCU's IST write
after it (SCU User's Manual Table 3.8, p. 59), FBCR within a line of the VBLANK-OUT (ST-013-R3 4.2, p. 38), and the
list after FBCR at the first VBLANK-OUT after a frame's end. `--controls` builds fifteen discs, each with one
option's step changed in a copy of `vdp_frame.c`, and every one must fail.

```
py sdk/tests/vdp_frame.py build/sdk
py sdk/tests/vdp_frame.py build/sdk --controls
```

A file can go on the disc compressed (#34): `saturn_add_disc(... COMPRESSED <file>...)` packs each with
`satpack file` (`tools/pack`) and puts it in the disc's root under its own name, as `FILES` does, and the program
loads it with one call, `fs_load(path, destination, destination_size, &size)` (libbcl's `fs_load.h`; a disc with
`COMPRESSED` files links libbcl by itself). It finds the file with `cdfs_path_find`, reads it whole with
`cd_block_sectors_read` (the CD block initialized first, `cd_block_init()`) into a buffer of `malloc`'s, checks it
and unpacks it into the destination, writing nothing past `destination_size`; `fs_load_size(path, &size)` reads
only the header, so a program can allocate the destination first. The format is LZ4, which loads
a program file fastest on the console's own drive (110,644 bytes in 340 ms, against 378 as LZSA2 and 524 as the file
is; `docs/decisions.md`), and it is named in one line, `FS_PACK_FORMAT` in libbcl's `fs_pack.h`, which satpack and
`fs_load` both follow. A packed file is a 16-byte header (`fs_pack.h`: "SPK", the
version, the format, the stream's CRC-8, the size unpacked and the stream's size) and the stream. Every status has
a name (`fs_load_status_name`): `FS_LOAD_NOT_FOUND`, `FS_LOAD_READ_FAILED`, `FS_LOAD_NO_MEMORY`,
`FS_LOAD_NOT_PACKED` (a file without the header: `fs_load` loads only packed files, so a damaged header can't pass
for the data), `FS_LOAD_OTHER_FORMAT` (packed by a build with another format), `FS_LOAD_SIZE_MISMATCH` (the file's
size against its header's, or the bytes unpacked against the header's), `FS_LOAD_BROKEN` (the stream's CRC, or the
decoder refused it) and `FS_LOAD_DESTINATION_TOO_SMALL`. Into VRAM an LZ decoder takes several times what it
takes into work RAM: load there and copy. The check, [`tests/fs_load`](tests/fs_load): a disc built with every file of
#34's corpus (`tests/compress`'s) as `COMPRESSED`, whose program loads each with `fs_load` and compares it with the
same file as it is on the disc, byte for byte and by its CRC, with 64 guard bytes after it, and asks
`fs_load_size`; the controls are a file whose header says one byte more and one a byte longer than its header says
(`FS_LOAD_SIZE_MISMATCH`), one byte of the stream inverted (`FS_LOAD_BROKEN`), a destination one byte short, a file
not packed, a path the disc doesn't have and a file packed as LZSA2 (`FS_LOAD_OTHER_FORMAT`), each of which must give
its named status; and every packed file on the disc must say LZ4 in its header:

```
python3 sdk/tests/fs_load.py build/sdk
```

Every Get Then Delete Sector Data (0x63) Janus sends asks for one sector (#392): `cd_block_sectors_read()`,
`cd_block_transfer_data()` and `cd_block_transfer_data_dmac()` take a longer read one sector a command, because a
SAROO answers a command of several sectors with the first and loads the next ones while the SH-2 reads them. The
check, [`tests/cd_load`](tests/cd_load) (native only: it reads `chevoz_headless --events`), has a disc for each of
#392, #393, #394 and #409; its `sectors` disc reads a file with `cd_block_sectors_read()` three ways and asks
`cd_block_transfer_data()` and `cd_block_transfer_data_dmac()` for 4 sectors each, and every 0x63 in the native's
command log must ask for 1, with the bytes right. The control is the SDK before the change (`--control`, given the
build of that SDK), where each of the two transfer calls sends one 0x63 for its 4 sectors:

```
python3 sdk/tests/cd_load.py build/sdk
python3 sdk/tests/cd_load.py <build of the SDK before #392> --control --disc sectors
```

`cd_block_transfer_data_dmac()`'s buffer starts in the cache as zeros, so a line the call doesn't purge fails its hash
(#938). [`tests/cd_hirq`](tests/cd_hirq) counts a flag of HIRQ that rises by itself while the library clears its own
(#956); its control, the read and write of before, must lose some:

```
python3 sdk/tests/cd_hirq.py build/sdk
```

Files are read in the background with `cd-block/read.h` (#682): `cd_read_start(&read)` queues a read (a file's
first FAD, from `cdfs_path_find`, a byte offset, a length and a buffer) and returns at once; the program calls
`cd_read_update()` once a frame, and each read that has ended since is told through its `done`, in the order they
ended. Reads go one after another, by their `priority` (`CD_READ_PRIORITY_LOW`, `_NORMAL`, which is 0, and `_HIGH`)
and, in one priority, as they were started (#943). One started while a read of a lower priority is under way goes
before what is left of that one, which ends the range it asked of the drive first, 64 sectors at most (0.43 s of a 2x
drive), or, with `cut` set in the new one, only the sector being taken. The read set aside keeps its bytes, is still
"reading", and goes on once nothing goes before it: a long read that can wait (a sound's samples) is started low, and
what this frame lacks with `cut`. Each change of read costs the drive's seeks there and back, and a low read ends only
once the others leave it the drive; `cd_read_stats_get()` counts the reads that went first (`before`) and the times one
was set aside (`aside`), with the longest wait of each kind (`held`, `behind`). Its `bytes` grows as sectors come and
its `state` says where it is (queued, reading, done, cancelled or failed); `cd_read_cancel` takes one back. The sectors
are taken by the master SH-2's free-running timer (its compare B): each tick sends a command or reads an answer and
returns, never waits, and every interrupt above level 7 (`cd_read_config_t`'s `copy_level`) is taken during it: a tick
that runs as the blank comes doesn't hold the frame buffer's change back a field (#982), and an H-blank-in handler comes
31 us late at worst, on the native, and never loses its line (#996). Nor is a sector begun that would still be under way at a V blank:
the DMAC's copy makes each bus access of the V blank's handler wait. `stats.blank` counts the blanks that found one, 0
with the DMAC's copy. A sector's bytes are copied by the SH-2's DMAC, on channel 1, while the master runs the program
(#925): one tick starts the transfer and a later one ends it and purges the sector from the cache, in either work RAM,
the cartridge or sound RAM, which the SCSP shares out access by access (ST-077-R2 3.2, p. 20) and is written in 16-bit
words only (3.1, p. 19), or in the VDP2's VRAM or colour RAM or the VDP1's VRAM, whose rules `read.h` gives (#1120); the
VDP1's frame buffer is refused. While a read is queued channel 1 is the reads' (Janus's own transfers are on channel 0). Where
the DMAC can't take a sector the CPU copies it, in the tick; `CD_READ_COPY_CPU` (`cd_read_config_set`) asks for that copy always. `cd_read_stats_get()` says how many each
copied, what a sector costs the master (`master`) and how long the DMAC's transfer takes (`transfer`). The CD block's
own interrupt would be the natural trigger, but with a SAROO none reaches the SH-2 (#288). The sectors are taken in the
frame's free time (#715): the program calls `cd_read_idle()` once the frame's list is committed (after `vdp1_sync()`,
before waiting for the next frame), which opens a window to the end of that wait, and a sector is begun only while its
measured cost fits in what is left of it (1.1 ms a sector on the console with the CPU's copy). In a program that waits
for the V blank the wait ends a whole number of fields after the frame's `cd_read_update()`, at 50 or 60 Hz, so the
window ends at the first of those after `cd_read_idle()`, and goes on to the next if the program still waits (#940); in
one that doesn't, at the next frame's start as the last four foretell it. A read that has had no sector for 60 ms
(`CD_READ_STARVED_US`) because no window had room for one takes one from the next update with no window, so it goes on
in a program with no idle at all; `stats.starved` counts them. A program that never calls `cd_read_idle()` gets the
window at `cd_read_update()`, the whole frame: the DMAC's transfers then go beside the frame's work, for a game with no
idle to give, and slow it by the ticks and the bus they take. At most `sectors_per_update` sectors (3) are taken
between two updates, 180 a second at 60 frames, over a 2x drive's 150 (`cd_read_config_set`;
`CD_READ_SECTORS_PER_UPDATE_MAX` lets the window alone decide). The drive is one: while a sound plays from the disc
`cd_read_start()` refuses (`CD_READ_ERROR_STREAM`), and while a read is queued `codec_stream_play()` does
(`CODEC_STREAM_ERROR_BUSY`), unless the sound has a buffer of its own and shares the drive (`codec_stream_config_t`'s
`shared`, #1224); a `cd_block_sectors_read()` in the middle of a read (`fs_load`, `fopen`) is made, the read
stopping for it and going on after. What doesn't fit in memory is read in chunks while it is used with `cd-block/store.h`
(#1222, [`cd_store.py`](tests/cd_store.py)). A packed file read this way is unpacked with `fs_unpack(file, file_size,
destination, destination_size, &size)` (libbcl's `fs_load.h`, `fs_load`'s checks).

```c
extern uint8_t buffer[];                        /* the program's own, the file's length in whole sectors */
extern void game_update(void), game_draw(void); /* the program's own */

static void level_ready(cd_read_t *read, void *work) { /* read->state, read->bytes */ }

void game_run(void)
{
	cdfs_path_entry_t entry;
	cdfs_path_find("LEVEL2.BIN", &entry);
	static cd_read_t level;
	level = (cd_read_t){ .fad = entry.starting_fad, .length = entry.size, .buffer = buffer, .done = level_ready };
	cd_read_start(&level);
	while (true) {
		cd_read_update();                       /* once a frame, at its start */
		game_update();
		game_draw();
		vdp1_sync();
		cd_read_idle();                         /* the list is committed: the rest of the frame is free */
		vdp1_sync_wait();
	}
}
```

The check, [`tests/cd_read`](tests/cd_read), builds eight discs. `bg` reads 64 KB, 300 KB and 1 MB in the background
while a fixed workload draws a frame a field; `cpu` is the same with the CPU's copy, the control for what a sector
costs the master, which must be more than `bg`'s; `work` is `bg` with no `cd_read_idle()` and 3 sectors an update, the
transfers beside the frame's work; `alt` (#940) reads 300 KB under frames of one and two fields in turn, in 120 frames
at most, 64 KB under frames held to two fields, and 64 KB under frames with less idle than a sector takes, which must
come a sector every fourth frame; `order` (#943) reads 260 KB of a file into sound RAM at a low priority, with the sound
driver running, starts a read of 64 KB in its middle, once with `cut` and once without, which must begin a sector and
64 sectors later at most, with the low one standing still until it ends, and four short reads of three priorities, which
must end in their order; `sync`, the reads' control, reads the same files with `cd_block_sectors_read()` and
must lose frames; `drive` reads a byte range, cancels a read halfway and reads another, makes a
`cd_block_sectors_read()` in the middle of a read, plays a sound against a read both ways, and reads and unpacks a
packed file against `fs_load()`, reads a file into high work RAM, low work RAM and a cartridge (the native's `--cart
ram-4m`) while the master keeps the lines the sectors go to in its cache, and times 4,096 reads of the CD block's HIRQ
against a cached word's and a cache-through one's, the A-bus's cost; `video` (#1120) reads into the VDP2's VRAM, shown and hidden, colour RAM and the
VDP1's VRAM against the same reads into work RAM: the same bytes, nothing written around them, and the frame buffer
refused. With the CPU's copy (0.2.0, before #925), on the
native (20-12-2026): `bg` ran 274 frames in 274 fields while it read
668 sectors at 146 a second, in 273 windows (`sync`: 149, and 269 fields in its one frame); the ticks took 507 us of
the master a sector (`cd_read_stats_get`'s `frt`), and the game's free time fell 1.6 ms a frame, 9% of it
(docs/decisions.md). On the console through a SAROO (21-12-2026), whose reads come faster than a drive's: `bg` 145
frames in 145 fields, 668 sectors at 275 a second, 4.6 a window, 1.16 ms of the master a sector; `sync` 47 fields
for its frame; `drive` every check. Each disc's screen names its build (`--tag`) and says PASS or FAIL, for a
console's photo, with the turn's time, the base frames' and the read frames' work and draw, the windows, a take's cost,
`late` (the timer's compares found passed once written and set again: a compare written late would tick 19.5 ms later),
the sectors each copied, the DMAC's time for one and the master's:

```
python3 sdk/tests/cd_read.py build/sdk
python3 sdk/tests/cd_read.py build/sdk --discs bg,cpu
python3 sdk/tests/cd_read.py build/sdk --build-only --tag <name> --keep <folder>
```

`alt`'s control is the engine before #940: with `cd-block_read.c` as it was in b7a8e023 its first and third parts must
fail, their reads standing still after a sector at most, and its second pass. `order`'s is the engine before #943: with
`cd-block_read.c` as it was in 163e1106 its high reads must wait for the low one's end and the four short ones end as
they were started.

A program that can't go on without a read's data waits with `cd_read_wait(&read, fields)` (#994): the sectors are taken as
they come, with no window, the read is told, and its struct is the program's again when the call returns, so it may be on
the stack. A loop over the read's `state` in its place looks right and isn't: a tick may end the read after the loop's
last `cd_read_update()`, which leaves a struct of a function that has returned in the list of those to tell.
`cd_read_release(&read)` takes a read back and out of that list untold, for a struct that goes away.
[`tests/cd_read_wait`](tests/cd_read_wait) does each with a read on a function's stack, writes over that stack and calls
`cd_read_update()`; its control waits as programs did, and the dead stack is called:

```
python3 sdk/tests/cd_read_wait.py build/sdk
```

`tests/cd_read_hblank.py` (#996) builds [`tests/cd_read_hblank`](tests/cd_read_hblank), whose H-blank-in handler times
every line of 100 fields with no read, and during a read copied by the DMAC and by the CPU: no line may be lost. In its
control the ticks run at VBLANK-OUT's level, and lines are lost. The delays of a console are its own, longer than the
native's, which charges the A-bus nothing: the disc shows the same lines on the screen.

```
python3 sdk/tests/cd_read_hblank.py build/sdk
```

The console's run sheet (#925, #940, #943), on a US Model 2 with a SAROO (a 4 MB RAM cartridge by default):

1. Build the discs with `--build-only --tag 943-<commit> --keep <folder>`, and copy `cd_read_bg`, `cd_read_cpu`,
	`cd_read_work`, `cd_read_alt`, `cd_read_order` and `cd_read_drive`, each one's `.cue` and `.iso`, from
	`<folder>/build` into a folder of its own on the SAROO's SD card, its first character used by no other folder there.
	No game is deleted.
2. Start each from the SAROO's menu and wait for its page: `cd_read 0.5.1 (#943)`, the tag and the disc's name on top,
	`PASS` or `FAIL` and a line at the bottom. Photograph the whole page.
3. BG: `PASS`, `missed 0`, `by dma 668, <T> us  by cpu 0` and `master <M> us/sector`. **T and M are the figures the run
	is for**: how long the DMAC takes for a sector, and what the sector costs the master.
4. CPU, the control: `PASS`, `missed 0`, `by dma 0, 0 us  by cpu 668`, and its `master` near the 1,155 us of #715's run.
	BG's must be less; what is between them is what the DMAC gives back to the game.
5. WORK: `PASS`, `missed 0`, `by cpu 0`. `read work` and `draw` less the base frames' `work` and `draw` above them is
	what the reads take of a frame that works while they go on.
6. DRIVE: `PASS`. Its words 23, 25 and 27 are 00000000 (what the cache gave otherwise than high work RAM, low work RAM
	and the cartridge), and 29 the cartridge's bytes, 00400000 for 4 MB; with none in the slot 27, 28 and 29 are 0.
7. ALT: `PASS`. Its lines are each part's frames, fields and sectors taken with no window: ALTERNATE 120 frames at most
	and half as many fields again, HELD 40 at most and twice the fields, FULL 124 to 160 with as many fields and 32
	sectors. In the other discs `starved` is 0.
8. ORDER: `PASS`. CUT's low read took 2,048 bytes at most and PASS's 131,072, `then 0 st 2` in both, both hashes `ok`,
	`beside it ok`, CUT's `held` less than PASS's; `QUEUE 3241, bytes ok`; `before 5 aside 2`. Its low read is the
	DMAC's writes into sound RAM with the 68000 running, which no console has made yet: a `BAD` low hash says it can't,
	and `dma to sound <T> us` is what a sector takes it there, **the figure this disc is run for**.
9. The photos go to #925, #940 and #943.

### What libtask's calls cost

The disc [`tests/task_list_cost`](tests/task_list_cost) times each of libtask's calls on the master SH-2 with the
free-running timer, the least of 8 passes less an empty call's (#620); its control, a loop whose cycles the SH7604's
manual gives, must come out right. The native's figures are in `task_list.h`. The disc shows its rows on the screen too,
for a console.

```
py sdk/tests/task_list_cost.py build/sdk
```

### Memory zones

The console has several memories, and each has its own allocator (#39), so a program asks for memory in the zone it
needs and never places it by address:

| Zone | Where and how much | What Janus puts there | Allocator |
|---|---|---|---|
| High work RAM | 1 MB at `0x06000000` (`HWRAM`) | the program from `0x06004000`, the stacks below it (the master's 8,704 bytes down from `0x06004000`, the slave's 4,096 down from `0x06001E00`: "The stacks and their guard"), its own 40 KB pool | `malloc` and its family, from the program's end to the RAM's |
| Low work RAM | 1 MB at `0x00200000` (`LWRAM`) | nothing, but the sections a program places there ("A program larger than high work RAM") | `lwram_malloc`, `lwram_memalign`, `lwram_realloc`, `lwram_free` (`<mm/lwram.h>`), after those sections |
| VDP1 VRAM | 512 KB | the command tables, from `vdp1_vram_partitions_set` | `sprite_vram` (liblayer2d), `vram_pool` over any region, `texture_cache` for textures loaded as they are drawn |
| VDP2 VRAM | 512 KB in four banks | dbgio's top 16 KB of bank B1, 24 KB at 640 and 704 dots | liblayer2d's planes with `plane_banks`, which plans around the bytes a program keeps at a bank's end; `vram_pool` over a bank |
| Colour RAM | 4 KB, 2 KB in mode 0 | dbgio's last 16 colours | liblayer2d's planes, rotation screens and sprite formats from the entries the program gives them |
| Sound RAM | 512 KB | the sound driver, once `scsp_sound_init` loads it; until that, `scsp_init` or `scsp_dsp_stop`, the BIOS's DSP program writes 64 KB of it at `0x30000` (#973) | `scsp_sound_sample_load`, `scsp_sound_sample_take`, `scsp_sound_dsp_ring_take` and the streams, after the driver |
| RAM cartridge | 1 or 4 MB, once `dram_cart_init` finds it; on a SAROO 8 MB more, if the program asks ("A SAROO's 8 MB of RAM") | nothing | `dram_cart_malloc`, `dram_cart_memalign`, `dram_cart_realloc`, `dram_cart_free` (`<mm/dram_cart_heap.h>`) |

A program whose code calls plain `malloc` can send it to more than one memory (`mm_malloc_rule_set()`,
`<janus/mm/malloc_rule.h>`, #1202): from what size on a block goes to which memory, and in what order they are tried.
`memalign` stays in high work RAM, which is what the SCU's DMA reaches. `tests/malloc_rule.py` runs it with the cartridge,
without it and with no low work RAM, and its `--control norule` must fail.

The pads' driver takes 11 KB of high work RAM, sized for a 6-player multitap on each port with peripherals of 255
bytes. A program that needs one controller a port and no multitap writes `SMPC_PERIPHERAL_NO_MULTITAP();` once, at
file scope (`<smpc/peripheral.h>`, #919): the driver and `input.h` then take 0.55 KB, a port with a multitap reads as
nothing connected, and a peripheral gives its first 15 data bytes. Nothing else changes. `tests/smpc_no_multitap.py`
builds [`tests/smpc_no_multitap`](tests/smpc_no_multitap), adds up the driver's data with `nm` and reads pads, 3D pads,
a wheel and both ports' multitaps on the native emulator; its control, the same program without the line, must fail:

```
py sdk/tests/smpc_no_multitap.py build/sdk
py sdk/tests/smpc_no_multitap.py build/sdk --control
```

What is used of each (#388): the two work RAMs' and the cartridge's heaps walk with `mm_stats_type_walk`, one heap a
call (the cartridge's is `MM_STATS_TYPE_DRAM_CART`; `mm_stats_walk` walks them all, #605), VDP1 VRAM's with `sprite_vram_free_get`, sound RAM's with `scsp_sound_free_get`, which is
0 when it is full and before the driver, so `scsp_sound_loaded` tells the two apart. The VDP2 keeps no record of what
is in its memories, so `vdp2/usage.h` counts what it is told, once where it overlaps: dbgio's own while it is
started, the colour RAM the libraries' palettes take (what they tell dbgio, #355), and the ranges a program adds with
`vdp2_usage_add`, its own and its layers' (`plane_layer_usage_add`, `rotation_layer_usage_add`, after each
`plane_layer_set` or `rotation_layer_set`). It is a query and not a check of the memory: what nobody told is free.
A program that calls none of these links none of them.

dbgio's text is a page of 64 columns, 512 dots. On a screen of 640 or 704 dots the page would start again at dot
512, so dbgio shows a blank page there and takes 24 KB, not 16 (#444; `dbgio_vdp2_default_size`). Set a wide TV mode
before dbgio and the planes: a program that goes wide with dbgio started has its data under dbgio's 16 KB written
over at the next print. For text over a light picture, `dbgio_vdp2_background_set(colour)` before
`dbgio_dev_font_load` makes every cell the text writes solid in that colour (#445).

dbgio's 16 KB are not all it needs on the VDP2. With its default parameters it also takes NBG3 and two timings of
B1's cycle pattern, until `dbgio_dev_deinit`. It works beside a program's own planes (#345), and neither replaces
the other's reads:

- **dbgio first, then the planes:** the planes are planned with dbgio's two reads, which fit in hi-res and on the
  exclusive monitor too. `plane_layer_set` does it by itself, and keeps dbgio's bytes. A program that calls
  `plane_banks_set` sets `plane_banks_screens_t.dbgio` to `dbgio_vdp2_default_started()`, and the wrong value
  stops it. If dbgio is started first, the plan can keep the planes' pattern names out of VRAM-A1, the bank that
  can't be read beside B1 (ST-058-R2, Figure 3.3). `dbgio_display_set(false)` hides the text until it is wanted.
- **The planes first, then dbgio:** dbgio takes two free timings of B1 and moves nothing. The planes must have
  left its bytes free, as `PLANE_LAYER_CONFIG_DEFAULT` does, whose 16 KB the layer takes as 24 on a wide screen.
  A timing VRAM-B0 gives the CPU isn't free either, as the console doesn't make B1's read there (#1039). A plan with
  B0 in `cpu_banks` gives the CPU every timing neither B0 nor B1 reads: with one, start dbgio first.

What the VDP2 can't display stops with an assert that says why: pattern names in VRAM-A1, a plane on NBG3, no two
timings free in B1 that B0 doesn't give the CPU, RBG0 in B1 or RBG1, or colours or a reduction that take NBG3 off
the display. A program that writes the cycle patterns itself keeps dbgio's two reads, and `dbgio_flush` stops if they
are gone.
`dbgio/dbgio.h` has the details. An assert or an exception clears every bank's pattern before it shows its text
(#344). //? What the console shows with dbgio beside planes was not measured.

Nothing the SCU's DMA moves can be in low work RAM, which that DMA doesn't reach (#110): what Janus's VDP DMA queue
or `gst_put` loads comes from malloc.

The frame's transfer list (#788, `vdp.h`): what a program queues with `vdp_dma_xfer_enqueue` the SCU copies at the next
V-blank-in, after the registers, one transfer a call as given, with no split. `vdp_dma_capacity_set` gives the list
room for as many transfers as the program wants (16 to start with, 12 bytes each from its heap), `vdp_dma_table_set`
puts the list in memory the program gives, with no heap (#1025), and `vdp_dma_stride_set` how they are written: by
default each transfer takes the write step its destination needs to arrive whole (2 bytes on the B-bus, 4 elsewhere,
`scu_dma_write_stride_get`). libsgl's `slTransferEntry` is a call over it, with SGL's 20 transfers and SGL's 2-byte
step for every destination, an SGL exception. The check,
[`tests/dma_list`](tests/dma_list): two frames of 20 copies into VDP2 VRAM and into work RAM-H, counts 1 to 8 and 12,
a count of 0 and a 21st call refused. Its controls give every copy the 4-byte step (the copies of more than 2 bytes
into VDP2 VRAM must fail, and only those) and the 2-byte step (the copies of more than 4 bytes into work RAM-H don't
arrive whole on the console; //? the native writes them whole until #785). `sgl_transfer` checks libsgl's call, and
its control, Janus's settings given back after `slInitSystem`, must fail its "call 21" and "step" checks and only
those.

The same project checks the library's own callers of a full list (#823, #824) and the level
`scu_dma_level_unused_get` gives (#828): `dma_callers`, a window's line table, the back screen's and line colour's
tables and dbgio's text sent by a later call; `dma_text`, `text_vdp1_load` queueing both of its loads or neither; and
`dma_level`, which also checks that `gst_put` takes a free level, with `dma_level_held`, a put held over a V-blank-in.
The `_old` and `_unmasked` discs link the code as it was, or without `gst_put`'s interrupt mask, and must fail.
`dma_race` (#838) copies from main code on levels 0, 1 and 2, and through liblayer2d's send on level 1, each start
held over a V-blank-in that sets levels 1 and 2 up for the frame's list and VDP2's registers, 600 fields a level, every
copy checked, and has the V-blank-in find a long copy running on levels 1 and 2 and wait for it: `scu_dma_transfer` and
`scu_dma_config_start` mask interrupts from the level's registers to its start. `dma_race_old`, both as they were,
must lose the copies on levels 1 and 2 and only those. `dma_stale` (#851) lets a short copy's end request in after
a long copy has started on the same level, 200 times a level: the wait for the level must return at the long copy's
end and its callback run once, after it, since a level's end handler ignores an end while DSTA shows the level busy.
`dma_stale_old`, the handlers as they were, must fail on all three levels. `--disc` runs only the discs named.

```
python3 sdk/tests/dma_list.py build/sdk
```

`list_race.py` (#890) counts a disc's command lists sent while the VDP1 still draws the last one, on the native: a field
of those is half one list and half the other (#889). libmic3d's programs whose list changes take a variable interval, and
double-density interlace, which needs the automatic one, waits in `render_end` (`vdp1_sync_draw_wait`): 0 lists each.
Before, 301 of the viewer's 301 with the pad held, and 188 of `mic3d_mode20`'s 194:

```
python3 sdk/tests/list_race.py build/sdk/samples/viewer/viewer.cue --fields 1000-1300 --expect-none
python3 sdk/tests/list_race.py build/sdk/tests/mic3d/mic3d_mode20.cue --fields 850-1050 --expect-none
```

Low work RAM's heap (`mm/lwram.h`, #39): `lwram_malloc`, `lwram_memalign`, `lwram_realloc` and `lwram_free` give
blocks from the second MB of work RAM, a TLSF pool of its own made on the first call, while `malloc` stays in high
work RAM. With a CPU's stack top in low work RAM the heap is the part below that stack's end (its top less its
size, "The stacks and their guard"), from `0x00200000` (#218); with both stacks there, below the lower end. A stack
that leaves too little below it for TLSF's control and one block, as the cJSON discs' (all of low work RAM),
leaves no heap, and every call gives NULL. What is above a stack is not the heap's. The check,
[`tests/lwram`](tests/lwram): a disc takes twelve blocks of odd sizes, two aligned and a realloc'd one, writes a
pattern into each, walks the heap with `mm_stats_walk`, waits 60 frames and reads every byte back through the
cache-through partition, then fills the MB with 64 KB blocks twice. `lwram.py` works out TLSF's layout from
`tlsf.c` (its control block, the pool, 15 blocks of 64 KB) and checks the record against it. The same program with
its master's stack at the top of low work RAM, 256 KB of it, must pass the same twelve checks against a heap that
ends at the stack's end (11 blocks of 64 KB); the disc whose master's stack is all of low work RAM must get no
heap and still finish. `--control malloc` runs the same
program on `malloc`, whose blocks are in high work RAM: the six checks that need low work RAM must fail and the
other six pass.

```
python3 sdk/tests/lwram.py build/sdk
python3 sdk/tests/lwram.py build/sdk --control malloc
```

#### A program larger than high work RAM

The IP.BIN's loader reads one file, the program's binary, into high work RAM from `0x06004000`, so a program's code,
data and `.bss` must end by `0x06100000` (1 MB at `0x06000000`, SCU User's Manual, figure 1.3, p. 4). The link checks
it: `.text`, `.rodata` and `.data` in ld's region, and a `.bss` or a cache-through partition (`__uncached`) past that
end with `janus.x`'s ASSERT on the program's end, which ld reads on the layout it keeps (#501).
[`tests/bss_overflow.py`](tests/bss_overflow.py) links a program with 512 KB of `.bss`, which must link, and two with
1 MB, of `.bss` and of `__uncached` data, which must not; its control links the same two with `janus.x` as it was
before #501, and nm must show them past the end.

The binary ends where `.bss` starts: the cache-through partition is loaded before it, so the console reads no zeros of it
from the disc (#1112). One with the crash screen's symbols holds them, its table being after `.bss`.
[`tests/program_file.py`](tests/program_file.py) checks it over a build's programs; `--control` judges each file as the
layout of before wrote it, and must fail:

```
python3 sdk/tests/program_file.py build/sdk
```

A program on the SGL face (`LIBRARIES sgl`) ends sooner: SGL's system area runs from `0x060FB800` to `0x060FFC00`
(`spec/sgl/system.md`, "The memory map": `TransList` at its start, the master's stack below its end), and the heap
from the program's end up to it. `sgl-main.specs` puts libsgl's `sgl.x` on ld's line, a script that adds an ASSERT
to `janus.x`'s, so such a program's link stops past `0x060FB800` naming SGL's system area (#533); one without libsgl
keeps `0x06100000`. `bss_overflow.py` links an SGL program with a small array to see where its sections end, and
sizes three more from it: one ending 8 KB below the system area, which must link; one ending 8 KB into it, which must
not, with `sgl.x`'s message; and the same end without libsgl, which must link. The control links the second with
`sgl-main.specs` as it was before #533, without `sgl.x`: nm must show its end in the system area.

A stack moved up into high work RAM ("The stacks and their guard" below) lowers the limit too: a stack whose top is
above the program's start must end, at its lowest address, at or above the program's end, or the link stops with
`janus.x` naming that CPU's stack (#1123). Give it fewer bytes or place data in low work RAM. `bss_overflow.py` puts
each CPU's stack in turn at `0x06100000`, 40 KB of it, and links a program ending less than 256 bytes below the stack's
end, which must link, and one 256 bytes longer, which must not; its control links the second with `janus.x` without the
check.

The heap and the crash symbols stop at such a stack too (#1128). `malloc`'s pool ends at its lowest address, the
master's and the slave's, and at main's when the start's description gives one with an end set by then; a lower
`heap_end` still wins. `satsym embed` refuses a table that would reach it, naming the stack. The check,
[`tests/high_stack.py`](tests/high_stack.py): discs that take all the heap with each CPU's stack at `0x06100000` and
find the stack's unused part as they left it, the default stacks' disc whose pool still ends at `0x06100000`, one with a
lower `heap_end`, one on the SGL face, and a program whose symbols don't fit below its stack. It runs on the native
emulator. //? A stack a program moves to by hand is not known to either.

```
python3 sdk/tests/high_stack.py build/sdk
```

What doesn't fit goes to low work RAM (#502), with `LOW_WORK_RAM` or `LOW_WORK_RAM_SECTIONS` in `saturn_add_disc`:

```cmake
saturn_add_disc(mygame SOURCES main.c LOW_WORK_RAM_SECTIONS .text.*physics* .rodata.*physics*)
```

- **In the source**: a function or variable in one of the sections `janus.x` puts there, `.lwram.text.<name>`,
  `.lwram.rodata.<name>`, `.lwram.data.<name>` or `.lwram.bss.<name>` (zeroed), e.g.
  `__attribute__((section(".lwram.text.solve"))) void solve(void)`. The program then says `LOW_WORK_RAM`.
- **By name**: `LOW_WORK_RAM_SECTIONS` takes ld's input section patterns. Janus compiles with
  `-ffunction-sections` and `-fdata-sections`, so every function and variable is a section named after it,
  `.text.<name>`, `.rodata.<name>` and `.bss.<name>` (LTO keeps the names), and a library's code goes there
  unchanged. It implies `LOW_WORK_RAM`. The program links with its own copy of `janus.x`, the patterns in its
  `.lwram.sections`, ahead of `.text`'s, so they take the sections they name first; a program with its own
  `LINKER_SCRIPT` or `SPECS` puts them in its own script, as `janus.x` does. A pattern that starts with `.bss` (or
  `.sbss`, `COMMON`) names zeroed data and goes in `.lwram.bss` instead, ahead of `.bss`'s, so its zeros are in no
  file (#532): `.bss.*buffers*`. ld can't tell a `.bss` section from a `.data` one by its flags, so the build sorts the
  patterns by the name they start with, and one that could name both, as `*buffers*` could, stops the configure.

The binary leaves those sections out, and the build writes the loaded ones (all but `.lwram.bss`) as `LWRAM.BIN` in
the disc's root, a name a program's own file can't take. libjanus reads it back into low work RAM and zeroes
`.lwram.bss` before the program's constructors (`kernel/mm/lwram_image.c`, a constructor of priority 100, which GCC
keeps for the implementation), so `main`, C++'s static objects and constructors of priority 101 and up find them
there; `user_early_init` runs before. A disc whose `LWRAM.BIN` is missing or of another size stops there with the
assert screen. Two links stop with `janus.x`'s word: sections there without `LOW_WORK_RAM`, which nothing would load,
and a stack in low work RAM over them (`IP_MASTER_STACK_ADDR` or `IP_SLAVE_STACK_ADDR` there): a stack goes above
them. `lwram_malloc`'s heap starts after them. Nothing of Janus is in low work RAM; //? whether a BIOS call writes
there is not known (the cJSON, libGimbal and sh4zam discs ran with a stack over all of it on the native emulator,
never measured on the console). Low work RAM's bus is 16 bits wide, a longword two accesses (#117), and the SCU's DMA
doesn't reach it (#110): hot code, and what a DMA moves, stay in high work RAM.

The check, [`tests/lwram_sections`](tests/lwram_sections): a disc with a function, read-only data, data and zeroed
data placed in the source, and a function, a table and a 16 KB zeroed array placed by name; `user_early_init` writes
a pattern over the data and both zeroed arrays before the loader runs, then a constructor of priority 101 and `main`
call the functions and read everything back, and `lwram_malloc`'s block must be between the sections' end and the
stack's (512 KB at the top of low work RAM). `lwram_sections.py` reads the addresses with nm (each in low work RAM,
below `___lwram_end`, the zeroed array in `.lwram.bss`, past the loaded part), `LWRAM.BIN`'s size against
`___lwram_image_end`, and the disc's fifteen checks over the SCI. The control is the same program with nothing placed
there: nm must show it all in high work RAM, and on the native the seven address checks, the data's and both zeroed
arrays' must fail while the other five pass. A second control, `as_data`, puts the zeroed array's pattern in the
loaded part, as #502 did: its `LWRAM.BIN` must be larger by the array. Two programs must not link: the first without
`LOW_WORK_RAM`, and one with its stack over all of low work RAM. [`tests/program_specs.py`](tests/program_specs.py)
links a program with `LOW_WORK_RAM_SECTIONS` against an installed Janus (#534): nm must show its function in low work
RAM's loaded part and its zeroed array in `.lwram.bss`, and its control, without the patterns, both in high work RAM.

```
python3 sdk/tests/bss_overflow.py build/sdk
python3 sdk/tests/lwram_sections.py build/sdk
```

#### Several programs on a disc

A game whose menus and levels don't fit in high work RAM together can be two programs, each with all of it (#1138).
`program_exec()` (`<sys/program.h>`) reads another program of the disc and starts it in the place of the running one, with up
to 256 bytes the running one leaves it, and with the picture on screen until the new one draws if it is asked to. An overlay
(below) changes a part of a program and keeps the rest; this changes all of it.

```cmake
saturn_add_program(level SOURCES level.c)
saturn_add_disc(menus SOURCES menus.c PROGRAMS LEVEL level MENUS menus)
```

`PROGRAMS` takes pairs: the name on the disc, 1 to 8 of `A-Z`, `0-9` and `_`, and a program of the same folder declared before
with `saturn_add_program`. Each goes in the root as `<NAME>.PRG`, which `satsym program` writes: a header with a CRC, and the
binary without its longest run of zeros. The disc's own program goes there by the disc's name if another is to start it
again. A program's overlays go in the root with it; two programs with an overlay of the same name, or two with
`LOW_WORK_RAM`, stop the configure.

```c
#include <sys/program.h>

typedef struct { int32_t level; int32_t score; } hand_t; // both programs' own

// The menus, with "LOADING" on screen:
const hand_t hand = { .level = 3 };
const program_exec_t level = {
	.name = "LEVEL.PRG",
	.buffer = (void *)LWRAM(0), .buffer_size = LWRAM_SIZE,
	.message = &hand, .message_size = sizeof(hand),
	.picture_kept = true
};
int error = program_exec(&level); // comes back only if it couldn't, with this program as it was

// The level, from its first line on:
const hand_t *left = program_message_get(NULL); // NULL if nobody left one
```

- **The buffer** is the caller's: 4 bytes aligned, the `.PRG`'s size and `PROGRAM_BUFFER_EXTRA` (512) more, where neither
  program is. Low work RAM is the usual place. A program with `LOW_WORK_RAM` code or a heap there gives another part.
- **The new program starts as from power on**: its variables have their first values, the slave, the sound CPU, the SCSP's
  slots, the DMAs, the timers and the VDP1 are stopped, and nothing of the old one runs.
- **The picture kept is the VDP2's screens**; the sprites go, since the VDP1's list and frame buffers are the old program's.
  The new program's start leaves the VDP2's registers and VRAM alone, and its first `vdp2_sync()` writes every register: it
  sets its screens before that, and clears the VRAM it uses.
- **What fails comes back**: a file that isn't there, one that is no program or is damaged, a buffer too small or under the
  new program, and a message for a program that never calls `program_message_get()`, each with its own error.

The sample, [`samples/programs`](samples/programs/README.md), goes from a menu to a level and back. Its check has two
more discs: the sample with a loader that doesn't write the zeros back, which must fail, and a program whose calls must all be
refused. `//?` Not run on the console.

```
py sdk/tests/programs.py build/sdk
```

#### Code overlays

An overlay is code and data that the program reads from the disc when it needs them, into one region of memory that
all the program's overlays share: only one is in the region at a time. It is for a program whose code doesn't fit in
work RAM with its data (#905: the OutRunners port's). A program may have several regions, each with its own overlays
(#1119, below).

A program declares its overlays before it, with `saturn_add_overlay(<program> <NAME> SOURCES <files>... [LIBRARIES
<names>...] [REGION <region>])`, and their region on `saturn_add_disc(<program> ... OVERLAY_REGION HIGH|LOW <size>)`,
which `saturn_add_program` takes too. NAME is 1 to 8 of A-Z, 0-9 and _, the disc's file names at ISO 9660 level 1, and
a program has 255 overlays at most. The sources are C, C++ or assembly, and compile with the program's options,
definitions and include folders. They may include the headers of the program's assets. A header of your own that an
`add_custom_command` makes: list it among the program's sources, or make it in a target and
`add_dependencies(<program> <target>)` (#1232). What the whole program has once, `main`, `user_init()`, `malloc` and
C++'s global `operator new` and `delete` among it, goes in the program: the build stops an overlay that defines it
(`<mm/overlay.h>`).

In C++ (#1058) ld keeps one copy in the whole program of each inline function, template, inline variable and virtual
table that several files use (COMDAT groups), and an overlay's could be the one the resident code's calls go to. So the
build makes each overlay's its own ([`cmake/saturn_overlay_cxx.cmake`](cmake/saturn_overlay_cxx.cmake)): the overlay's
files share one copy, in the overlay, the resident code has another, and the build stops if a group or a weak name is
left. What that asks of the program:

- The functions of the overlay's that the resident code calls are plain ones: an inline one, a template's or a weak one
  is the overlay's alone, and undefined for the resident code.
- An inline variable, or a static one in an inline function or a template, is one for each side. A variable the whole
  program shares is an `extern` one, defined in a source of the program's.
- No static object with a constructor to run or a destructor, and no function's static variable whose type has a
  destructor: the build stops. An object made at compile time (`constexpr`, `constinit`) is data like any other, and a
  function's static variable with no destructor is made at its first use after each load.
- No exceptions: an overlay is compiled with `-fno-exceptions`, whatever the program has. A `try` or a `throw` in it
  doesn't compile, and one thrown by the resident code can't go through an overlay's function.
- An object with virtual functions, a function pointer or a lambda made in an overlay is good while that overlay is in
  the region: its virtual table and its code are there.

`OVERLAY_REGION HIGH` puts the region in high work RAM right after the program, past its `.bss` and its cache-through
partition, and the heap (`malloc`) starts after the region (after the crash screen's symbols, with `CRASH_SYMBOLS`);
`LOW` puts it in low work RAM after the program's sections there (at its start when there are none), and
`lwram_malloc`'s heap starts after it. The size is in bytes, a multiple of 4. The link places the region: the program
never names an address.

The build links every overlay at the region with the program, in one link, so an overlay calls the resident code and
reads its data directly. The link stops when an overlay is bigger than the region (`saturn.cmake: overlay <NAME> is
bigger than its program's OVERLAY_REGION`) and when an overlay refers to another (ld's NOCROSSREFS: `prohibited cross
reference`). The resident code may call into an overlay only while that overlay is loaded: nothing checks that.

Each overlay is written as its own file, `<NAME>.OVL`, which `saturn_add_disc` puts in the disc's root
(`saturn_add_program` leaves it in `<build>/<program>.overlays/`); the program's binary leaves the overlays out. The
file starts with a 32-byte header (`kernel/mm/overlay_file.h`): "JOVL", a version, the overlay's index, a CRC-8 of
the rest, its size and the program's build id (a SHA-1 of the program without its debug information and symbols, #1228).

In C, `#include <mm/overlay.h>`, and `overlay_load("NAME")` reads the file into the region and returns 0, or an error:
`OVERLAY_ERROR_UNKNOWN` (no overlay of that name), `OVERLAY_ERROR_SIZE`, `OVERLAY_ERROR_HEADER`, `OVERLAY_ERROR_BUILD`
(the file is another build's: a stale disc), `OVERLAY_ERROR_CRC`, or the CD's own error. After an error no overlay is
loaded. `overlay_loaded()` gives the loaded overlay's name, or NULL. The load blocks until the file is read. It may be
called with reads of the program's own queued (`cd_read_start()`, `<cd-block/read.h>`): they stop for it and go on.

`overlay_load_start("NAME", priority)` loads one while the program goes on (#908): it queues the file's read with
`cd_read` and returns `OVERLAY_BUSY`, or 0 when the overlay is in the region already. `overlay_load_poll()`, once a
frame beside the program's `cd_read_update()` and `cd_read_idle()`, gives `OVERLAY_BUSY` until the load ends, then 0 or
one of `overlay_load()`'s errors; it takes the file's CRC behind the read, 6 KB a call at most. From the start until
that 0 the region holds no overlay: `overlay_loaded()` gives NULL, and no overlay's code may be called or be running,
on either CPU. A load begun meanwhile, by either call, drops the one under way. While a sound plays from the disc
(`codec/stream.h`) the start gives `OVERLAY_ERROR_STREAM`, as `cd_read` can't share its drive; `overlay_load()` can.

A program may also bring an overlay's bytes itself (#1267). `overlay_load_begin("NAME", &size)` empties the region and
says where `<NAME>.OVL`'s size bytes go; the program writes them by whatever means, and `overlay_load_end("NAME", size)`
checks them as `overlay_load()` does (header, build id, CRC-8) and purges the caches, or `overlay_load_end_start()`
leaves the CRC to `overlay_load_poll()`. `saturn_overlay_file(<program> <NAME> <variable>)` gives the file's path for an
`add_custom_command` of the program's, whose output goes in `saturn_add_disc`'s `FILES`; nothing the program links or
includes may be made from it. Packed, unpack it into the region with `bcl_lz4_decompress()` or
`bcl_lzsa2_decompress()`, which write nothing past the size they are given; libbcl's LZ77, RLE, Huffman and PRS take
none. On the native LZ4 unpacks 200 KB in 70 to 84 ms.

The first load of each overlay looks for its file in the disc's root, which is blocking whichever call makes it. A
program that loads in the background calls `overlay_files_find()` once, at its start or on a loading screen: it finds
them all, and no load looks for one afterwards.

Loading the overlay that is already in the region reads nothing, so its data keeps what the calls before left; loading
it again after another one reads it from the disc again, so its data and zeroed data are the file's again, as at its
first load. A program that starts a level over and wants that of the overlay that is in calls `overlay_unload()` before
the load (#1059): the region then holds no overlay, whatever happens to the load, and the load, by either call, reads
the file. A load under way in the background is dropped by it, and `overlay_load_poll()` gives `OVERLAY_ERROR_UNLOADED`
until the next one.

**Libraries in an overlay** (#1155). A library that nothing but one overlay uses doesn't have to be in the program:
`saturn_add_overlay(game STAGE SOURCES stage.c LIBRARIES mic3d)` links in the overlay the members of libmic3d that its
sources need, with their `.data` and `.bss`, and leaves out what nothing there uses. The libraries are the program's
`LIBRARIES` but `sgl`, which is the program's, with what each brings: `game2d` brings `layer2d`, the overlay's own copy
even when the program has it. What a library calls and the overlay doesn't name, libjanus and the program's `LIBRARIES`,
is the resident program's.

- **The overlay's copy is its own.** The library's names are local to the overlay, so the program may have the same
  library, and so may every other overlay: they share no state, and the resident code can't call an overlay's copy. The
  state of a library in an overlay starts again each time the overlay is read.
- It is the archive's machine code, with no LTO, so it isn't the code the same calls make in a program.
- A weak default that a program replaces by defining the name (libcodec's stream buffers) is replaced, for the overlay's
  copy, by a definition in the overlay's sources.
- What a library keeps in cache-through data (liblayer2d's draw list on the slave, libmeter) can't be in an overlay: the
  link stops.

Before another overlay is loaded over a library, the program undoes what it left pointing into the region:

- **libmic3d**: `mic3d_init()` sets the master's DIVU overflow handler, and a mesh drawn split sets the slave's. Each is
  cleared with `cpu_divu_ovfi_clear()` on its own CPU, the slave's from a job of `CPU_JOB_SLAVE`; a copy sets the slave's
  only where none is on, so an uncleared one also takes the next copy's place. Its command tables are the VDP1's until
  `vdp1_sync_wait()` returns. With `RENDER_CPUS_SPLIT` the slave runs the overlay's code: after a load, its cache is
  purged (`cpu_cache_purge()` on the slave) before it draws again.
- **libcodec**: what plays is closed or stopped, which takes its hooks off the CD block, and after a stream or a video
  has been open, `scsp_sound_init_hook_set(NULL)`.
- **libgame2d**: after its last frame, `vdp1_sync_render_set(NULL, NULL)` and `vdp_sync_vblank_in_after_set(NULL, NULL)`.
- **libnet**: `net_sci_close()` or `net_modem_close()`.
- Whatever the library: the callbacks and jobs the program gave from the overlay, and a DMA from its memory.

**Several regions** (#1119), for overlays that must be in at the same time or in different work RAMs: `OVERLAY_REGION`
takes a name before each region's RAM and size, and each overlay says its own with `REGION`. A name is of A-Z, 0-9 and
_, and not HIGH or LOW. The regions of one RAM follow each other in the order given, and its heap starts after the last.

```cmake
saturn_add_overlay(game ZONE1 SOURCES zone1.c REGION ZONES)
saturn_add_overlay(game ZONE2 SOURCES zone2.c REGION ZONES)
saturn_add_overlay(game STAGE3D SOURCES stage.c REGION STAGE)
saturn_add_disc(game SOURCES main.c OVERLAY_REGION ZONES HIGH 0x18000 STAGE LOW 0x18000)
```

`overlay_load("ZONE1")` and `overlay_load_start("ZONE1", priority)` are the same calls: the overlay says the region. What
is in the other regions stays, code and data, and so do their loads in the background: each region has its own.
`overlay_region_load_poll("ZONES")`, `overlay_region_unload("ZONES")` and `overlay_region_loaded("ZONES")` are
`overlay_load_poll()`, `overlay_unload()` and `overlay_loaded()` for the region named; the ones with no name are the
first region's. A name the program doesn't have gives `OVERLAY_ERROR_REGION`, or NULL.

The link stops a reference between two overlays of one region, and lets one between overlays of two regions by: the
program answers for both being in, as the resident code does for the overlay it calls.

What an overlay leaves of its region is the program's, in a program with one region too: `overlay_region_rest_get(region,
&size)` gives where it starts, at a cache line, and its size, with NULL for the first region; the whole region when no
overlay is in it. A load writes its own overlay's bytes and no more, from the region's start, and
`overlay_size_get("ZONE2")` says how many before it is loaded.

An overlay has no constructors. `overlay_load()` purges the cache of the CPU that calls it; a slave that runs an
overlay's code purges its own (`cpu_cache_purge()`). The crash screen (`CRASH_SYMBOLS`) names no function in the
region: which overlay was in it is the running program's to know, not the table's.

```cmake
saturn_add_overlay(game ALPHA SOURCES alpha.c)
saturn_add_overlay(game BETA SOURCES beta.c)
saturn_add_overlay(game GAMMA SOURCES gamma.c)
saturn_add_disc(game SOURCES main.c OVERLAY_REGION HIGH 0x8000)
```

```c
#include <mm/overlay.h>

extern void alpha_run(int value); // a function of the overlay's

if (overlay_load("ALPHA") == 0) {
	alpha_run(1);
}
```

The same behind a screen that moves, with `overlay_files_find()` called before:

```c
#include <mm/overlay.h>
#include <cd-block/read.h>

extern void alpha_run(int value); // a function of the overlay's
extern void loading_draw(void); // the program's own

int alpha = overlay_load_start("ALPHA", CD_READ_PRIORITY_NORMAL);

while (alpha == OVERLAY_BUSY) {
	cd_read_update();
	loading_draw();
	alpha = overlay_load_poll();
	vdp1_sync();
	cd_read_idle();
	vdp1_sync_wait();
}
if (alpha == 0) {
	alpha_run(1);
}
```

The check, [`tests/overlay`](tests/overlay), driven by `overlay.py`: three overlays loaded in turn, each calling back
into the resident code, on a disc with the region in low work RAM and the same program with it in high work RAM; each
function's result is what the program computes from the overlays' tables, ALPHA loaded again gives its first result
again, ALPHA loaded while it is in keeps its data, and ALPHA loaded after `overlay_unload()` gives its first result
again, after a load made to read BETA's file in its place, which must fail and leave no overlay in (#1059). nm finds
the region, the overlays' functions in it and each `.OVL` the size the link gave it, and the program's binary holds
none of them. A region too small and a cross reference must not link, and a disc with each `.OVL` damaged in its own
way (ALPHA's index, a byte of BETA's code, GAMMA's build id) must have each load refused with its own error. On the native (saturn-chevoz 9c0e5bd, US BIOS 1.01a, 21-12-2026)
all of it holds, in Release and in Debug with `CRASH_SYMBOLS`; the damaged disc is the intact one's control: its four
loads give -770, -772, -771 and -770 (`OVERLAY_ERROR_HEADER`, `_CRC`, `_BUILD`, `_HEADER`).

overlay_cxx (#1058) is a program in C++ whose resident code and two overlays use the same inline function, template,
inline variable, template's static member and virtual table. The resident code's addresses must be out of the region and
each overlay's in it, the same in CXXA's two files, and the static variables of each side must count its calls alone. nm
must find each of the names once for each side, all of them local in the overlays' objects. A program in C with an
overlay in C++ must link, and three like it must not build: a static object with a constructor, one with a destructor,
and a function's static object with one. The controls of the check for what is left: CXXA's objects put together with
plain `ld -r`, which it must refuse for their weak names, and a COMDAT group with none, for the group. On the native (US
BIOS 1.01a, 26-12-2026) all of it holds, in Release and in Debug. `//?` Not run on the console.

overlay_background (#908) is the same program with each load made by `overlay_load_start()` and its frames counted
until `overlay_load_poll()` ends it: the same loads and checks, and no field lost in any. Then DELTA, 64 KB: its load
takes 11 frames at least, each in its field, with `overlay_loaded()` NULL in all of them. The control is the same load
by `overlay_load()`, which must lose fields. A load in the background dropped by a blocking one must write nothing
more, one dropped by `overlay_unload()` must leave no overlay in and its poll never give 0 (#1059), and a blocking one
in the middle of a read of the program's own must leave that read right. Its disc damaged as
overlay's must have the same loads refused with the same errors. On the native (US BIOS 1.01a, 26-12-2026) all of it
holds. `//?` Not run on the console yet.

overlay_bytes (#1267) brings ALPHA's bytes from files of its own, as they are, packed and by a background read, and each
refusal: a byte changed, another build's, another overlay's, a short one. overlay_bytes_control changes nothing and must
fail exactly the refusals.

overlay_regions (#1119) has three regions: ZONES (ALPHA and BETA) and NEXT (NEAR) in high work RAM and STAGE (GAMMA and
DELTA) in low. The overlay of one region is changed and the other's must go on from the data it had, both ways, by
`overlay_load()` and in the background, where the other region's overlay runs in every frame of the load; two loads at
once must both end, and a blocking one in one region must not drop the other's. NEAR calls ALPHA. The room after GAMMA,
filled by the program, must be as it was past DELTA's end once DELTA is loaded. The control is overlay_one_region, the
same program with the four overlays in one region: its nine checks that need two in must fail, and only they. An overlay
that calls one of another region links, and one that calls another of its own doesn't, in a program with two. On the
native (US BIOS 1.01a, 28-12-2026) all of it holds. `//?` Not run on the console.

overlay_slave (#1201) has two overlays that take turns in a region, run and read by the slave, with
`overlay_slave_purge_set()` on. overlay_slave_stale is its control: the same without the call, where the slave gets the
overlay before from its cache and ten of the nineteen checks must fail. `//?` Not run on the console.

```
python3 sdk/tests/overlay.py build/sdk
```

The console's run sheet (#905):

1. Build the discs, and copy `overlay.cue` and `overlay.iso`, and `overlay_high.cue` and `overlay_high.iso`, from
	`<folder>/build` into a folder of their own each on the SAROO's SD card:

	```
	python3 sdk/tests/overlay.py build/sdk --keep <folder>
	```

2. A US Model 2 with the SAROO in the cartridge slot.
3. Start overlay from the SAROO's menu. The back screen is blue while the program runs, and each load and check
	writes its line.
4. When the back screen turns green every load gave 0 and every check passed; red, something didn't. Photograph the
	whole page either way.
5. What the page should read: `load ALPHA 0`, `load BETA 0`, `load GAMMA 0` and `load ALPHA 0` three times; eighteen
	lines ending in `PASS`, the values `alpha_1 41FB3C5C`, `alpha_2 40F95D59`, `beta_1 552D4E70`, `gamma_1 5F5A5D7A`,
	`alpha_again 41FB3C5C`, `alpha_kept 41F85C59` and `reread 41FB3C5C`, which the native gave; then `overlay: end`.
6. The same with overlay_high: the same lines but the addresses (`addr_*`, `heap_after_region`), which are in high
	work RAM.
7. The photos go to #905.

The console's run sheet (#908), after the same build:

1. Copy `overlay_background.cue` and `overlay_background.iso` from `<folder>/build` into a folder of their own on the
	SAROO's SD card, and start it from the menu, on a US Model 2.
2. The back screen is blue while it runs. The first nineteen checks show only if one fails, so the page starts with the
	loads. Photograph it when the back screen is green or red.
3. What it should read: `load ALPHA 0`, `load BETA 0`, `load GAMMA 0`, `load ALPHA 0` three times and `load DELTA 0`;
	then `loaded_delta`, `delta_1 PASS AF83B9BE`, a `time DELTA` line, `delta_frames`, `delta_none`, `block_fields`,
	`dropped PASS 41FB3C5C`, `unload_drops`, `own_read` and `overlay: end`, every check `PASS`.
4. `time DELTA` has the frames the load took, the fields that went by meanwhile, which must be as many, and the longest
	a frame's `cd_read_update()` and poll took, in microseconds: the CRC's cost on the console, which nobody has
	measured. `block_fields`' value is the fields the same load takes with the program stopped.
5. The photo goes to #908.

### What a program takes of each memory, and its budget

`cmake --build <build> --target <name>_size` says what each memory of the Saturn holds of a program that `saturn_add_disc`
or `saturn_add_program` made (#692, `satsym size`):

- **`HIGH_WORK_RAM`** and **`LOW_WORK_RAM`**, from the ELF: each section, the biggest functions and variables with their
  source file, and each source file's share. Every byte is somebody's: what no symbol names (a string, a jump table) is
  its object's, from the link map, and what is between two things is `(alignment)`, so a memory's list adds up to its
  total, the link map's own. Each overlays' region counts once, whole, and `OVERLAYS` has what each one holds of it.
- **`VDP1_VRAM`, `VDP2_VRAM`, `COLOR_RAM`** and **`SOUND_RAM`**: the assets of `saturn_add_asset` and `saturn_asset_file`,
  each array in the memory its format is for (a sprite in the VDP1's, its palette in the colour RAM, a tile set and its
  map in the VDP2's, a sample or a song in sound RAM), and the sound driver. What a program makes there as it runs
  isn't counted, and a program that loads its files in turns has fewer of them there at once than the total says.
- **`DISC`**: the files of the disc's data track.
- The stacks of the two SH-2s and what is left for the heap of each work RAM.

An asset is found by its symbol. One nothing uses isn't in the program and isn't counted, and neither is a `uint8_t` array
that a `memcpy()` copies whole, whose bytes GCC puts among its own constants: the report names both under `Not counted`,
and a budget of that memory warns.

`saturn_budget` makes the build watch it:

```cmake
saturn_budget(mygame HIGH_WORK_RAM 900K VDP1_VRAM 400K SOUND_RAM 480K)
```

A build that passes one fails, naming the memory, its budget and the five biggest things in it:

```
satsym: error: build/mygame.elf: HIGH_WORK_RAM holds 936288 bytes, 14688 over its budget of 921600. The biggest:
        458752  _work_ram                                game/main.c
```

K is 1024 bytes and M 1024 K. The crash screen's symbols (`CRASH_SYMBOLS`, a Debug build's) go after the program and
aren't counted: `satsym embed` measures those against the heap's end.

`satsym size <new.elf> --diff <old.elf>` says what changed between two builds of a program, and only that; keep the old
`.map` beside its `.elf`, as the build leaves them. `--top 0` lists everything and `--tsv` writes it for a script.

`py sdk/tests/size_report.py build/sdk` checks them (15 s, no emulator): `hello`'s and `video`'s totals against their link
maps, two builds of a program with an array of 4096 bytes between them, its pictures in each memory, and each budget at
the size, which passes, and one byte under, which fails.

### Saving

`<save.h>` (in `janus.h`, #35) is the save API over the BIOS's backup library (`bup.h`): `save_init` once, with
its 24 KB work area wherever the program likes (low work RAM fits it); `save_connected` and `save_partitions` say
which devices are there (the console's memory, a backup cartridge); `save_space` gives the free space in bytes and
blocks and `save_fits` how many files of a size would fit; `save_list` and `save_find` list them;
`save_write` (name, comment, language, data; the date is the SMPC's clock at the write), `save_read`,
`save_verify` and `save_delete` work on one; `save_status_string` says a status in words. It never formats on its
own: an unformatted device is `SAVE_UNFORMATTED`, and `save_format` is a separate call, made after asking the
player. Names (1 to 11 bytes) and comments (up to 10) are checked before the BIOS sees them: in libjanus's default
build a bad one stops at a named assert, and without its asserts (`LIBJANUS_DEBUG_RELEASE=0`) it is
`SAVE_BAD_NAME` or `SAVE_BAD_COMMENT`. Any byte from 0x01 to 0xFF goes, which is what the BIOS takes: `save.c` has
the measurement.

The check, [`tests/save`](tests/save): run 1 starts with memories nobody formatted, has the BIOS format them
because the pad says a player agreed, writes three files of known bytes on the console's memory and on a 4 Mbit
and a 32 Mbit cartridge (one of them filling the free space to the last block; on the 32 Mbit cartridge, whose
free space is more than the console's RAM holds, pad files of 768 KB come first), checks that one block more is
refused as no space and leaves the listing as it was and one block less passes, verifies, reads and deletes one.
[`tests/save_image.py`](tests/save_image.py) then reads the images without the BIOS, after the community's
description of the format, and every name, comment, date, size and byte must be what was written. One byte of a
file is flipped in the images, and run 2, from them, must find it with verify and read while the other file
passes; C held on what run 2 left deletes the test's own files and run 1 passes again. The controls: memories
nobody formatted and no player's yes are reported unformatted and left untouched, an empty slot is no device, and
the name one character too long is refused with and without asserts.

On a console the memories hold the player's saves, so filling them takes X held while the disc's menu is up (about
5 seconds); without it a run writes two small files, deletes the first and leaves `SAVE_B`. It neither writes over
nor deletes another program's file: C deletes only files whose name and comment are both the test's, which the test
checks with a `SAVE_B` that has another comment. The screen says in fixed rows what runs now and "SAVE TEST DONE" at
the end, checked with more lines than it shows. **Do not hold X on a SAROO**: its own library, not the BIOS's,
answers there, and files as large as the pad files were on 29-11-2026 can damage its cartridge memory
(`docs/decisions.md`). With X the program asks first whether the library counts with a file's size and doesn't fill
the memory if it doesn't; that refusal has not been run on a SAROO. The disc has not yet run on a console with
the BIOS's own library: `T-35 save 22b09adb` (built from ef0ba5e) waits for a CD-R on the console's drive with
the SAROO out of the slot (#35; #324 has the burner). On a SAROO without X (30-11-2026) three boots, two with no
button and one with C, showed what the emulator shows, through the SAROO's library, and the SD's two save files
held `SAVE_B`'s 3,000 bytes as written (`docs/decisions.md`).

```
python3 sdk/tests/save.py build/sdk
```

A program that lends the library its 24 KB only while it saves (`save_end`, #1027):
[`tests/save_rounds`](tests/save_rounds) saves in three rounds, the library in another memory in each and both
overwritten between them, on the native and a formatted backup memory; `save_image.py` must find the last round's data
in the image. The control, without `save_end`, must fail from the second round on. The BIOS's own library has not run
it on a console:

```
python3 sdk/tests/save_rounds.py build/sdk
```

A saved game that doesn't fit in the backup memory (#1226, `save_pack.h`), [`tests/save_pack`](tests/save_pack):
`save_pack_put` takes the records one by one and `save_unpack_get` gives them back; `save_unpack_end` says whether
they are the ones packed. The disc round-trips streams with the work in work RAM and both VRAMs, gives every room too
small, and damages, cuts and makes up packed bytes; its control changes one byte and must fail:

```
python3 sdk/tests/save_pack.py build/sdk/tests/save_pack
```

For maps there is libbcl's `state_pack.h`: [which one](docs/guides/state_pack.md#which-one) to use.

### The stacks and their guard

Each SH-2 has a stack of its own, and `saturn_add_disc` says where each one's top is and how many bytes it has
below it (#194):

| | Top | Size | So it runs |
|---|---|---|---|
| Master | `IP_MASTER_STACK_ADDR`, default `0x06004000` | `IP_MASTER_STACK_SIZE`, default `0x2200` (8,704 bytes) | `0x06001E00` to `0x06003FFF` |
| Slave | `IP_SLAVE_STACK_ADDR`, default `0x06001E00` | `IP_SLAVE_STACK_SIZE`, default `0x1000` (4,096 bytes) | `0x06000E00` to `0x06001DFF` |

The defaults fill what the console leaves for stacks under the program: Sega's Technical Bulletin 35 gives
`0x06000000`-`0x06001FFF` to the system and lets `0x06000E00`-`0x06001FFF` be used for stacks, and the disc's
initial program at `0x06002000`-`0x06003FFF` is done once it jumps to the program at `0x06004000`. Measured on the
native emulator with the US BIOS on six of the SDK's discs, the BIOS's resident routines write nothing above
`0x06000AFF` once the program runs, except on the running stack (an interrupt's dispatch pushes there); the deepest
those discs go is 1,168 bytes on the master and 80 on the slave (`docs/decisions.md`). The BIOS's interrupt
dispatch runs on the program's stack, so a stack's size includes it.

**A stack that runs past its size stops the program with a message.** The last 256 bytes of each stack
(`CPU_UBC_STACK_GUARD_SIZE`, `<cpu/ubc.h>`) are watched by that CPU's user break controller, channel A: the
first write there is taken as vector 12, and the handler writes through the CPU's SCI (`--sci-out` on the native)

```
Exception occurred: Stack overflow (master)
stack 0x06001E00-0x06004000, sp = 0x06001EEC, pc = 0x06005D7A
```

and the rest of the crash's text, shows it on the screen and stops the program ("When a program fails" below). The
slave's overflow says `(slave)`. Before, the master's stack ran into the slave's and then into the BIOS's vectors at `0x06000000` without a
word (cJSON's `misc_tests` did, #48). What the guard can't catch is in `<cpu/ubc.h>`: a user break waits while
interrupts are masked at level 15, and a function with a frame bigger than the guard that writes none of it near
its top steps over it. Channel B is the program's.

A program that needs a deeper stack moves it and says its size; top and size are multiples of 256, as the guard is
a block the controller's address mask names. The cJSON discs put the master's in low work RAM, all of it:

```cmake
saturn_add_disc(game
	SOURCES main.c
	IP_MASTER_STACK_ADDR 0x00300000
	IP_MASTER_STACK_SIZE 0x00100000)
```

`cpu_dual_master_stack_end_get` and `cpu_dual_slave_stack_end_get` give each stack's lowest address;
`cpu_ubc_stack_guard_set` puts the calling CPU's guard somewhere else, for a program that switches stacks by
hand, and `cpu_ubc_stack_guard_clear` takes it away.

When the start's description gives main a stack (`sys_start_t`'s `stack`), its `stack_end` says where that stack
ends and the master's guard goes there; with no `stack_end` the end is unknown and the master has no guard (#663).
libsgl's start gives the end above SGL's transfer list (#746): `TransList` + 240 bytes, rounded up to the guard's 256,
from the program's own `TransList` and `MasterStack` (060FB900 with the default work area). A program on the SGL face
gets the guard, as Janus's screen, with `sys_crash_screen_set`.

The check, [`tests/stack`](tests/stack): eleven discs from one `main.c`. A recursion without end on the master must
write `Stack overflow (master)` with the stack's bounds, the stack pointer within the guard and the PC in the
program; the same on the slave, while the master goes on; the same recursion 100 levels deep must finish and
print the sum it got back; and a recursion that goes 256 bytes past the stack's end and comes back must be reported
by the guard, and with the guard taken away (the test's own control, one call apart) must come back and say how far it
went, with nothing that reports it. The same recursion on a stack the start's description gives main must be reported
with that stack's bounds, and with the guard at the IP's stack, as before #663 (its control), go past the end
unreported. Four programs on the SGL face write the transfer list's 240 bytes and go below its end: with the default
work area the report must name 060FB900 to 060FFC00, with the program's own `TransList` and `MasterStack` their bounds,
with libsgl's start as it was before #746 (no `stack_end`, the control) nothing may report it, and with the guard at
`TransList` (the other control) the list's own write must trip it. Each disc has a limit of 3 or 4 minutes (`LIMITS`):
one that doesn't end is stopped and fails by name (#377). `--control limit` gives every disc 1 second, and the eleven
must fail that way. On an emulator without the user break controller the seven discs that expect the guard's report
fail.

```
python3 sdk/tests/stack.py build/sdk
python3 sdk/tests/stack.py build/sdk --control limit
```

### When a program fails

An exception, a failed assert or `abort()`, on either SH-2, stops the program on a screen that says what failed, on
which SH-2, its registers, and the function and source line of the failure and of each caller (#25, #368):

```
Exception occurred: CPU address error
On the slave SH-2:
r0  E0F0DF03 r1  06012F90 r2  46013DC0
...
sp  06001DC4 pr  06004ED4 pc  06004EB8
sr  000000E1 gbr 0601E068 vbr 06000400
mch 00000000 mcl 00000000
06004EB4 job_level_three job.c:50
06004ED0 job_level_two job.c:61
06004EF0 job_run job.c:69
060069EA _slave_entry cpu_job.c:478
```

The same text goes out first through the SCI of the CPU that failed, after the log's lines that were still waiting,
and through the master's when the slave is the one that failed. The screen comes after it, about a second later, or
two with the log's FIFO full. Text that doesn't fit on the screen is on the SCI, and the last row says so.

- **The symbols.** The functions and lines are in the program's own binary: `saturn_add_disc(... CRASH_SYMBOLS ON)`
  (and `saturn_add_program`) runs `satsym embed` on it, which puts the table after the program. They are on by
  default in a Debug build and off in Release, each configuration's own under a generator with several. Without
  `satsym` a program with the default configures and its Debug `.bin` stops the build, naming it; one that asks for
  `CRASH_SYMBOLS ON` stops the configure. The program loads them with the rest and its heap starts after them, so
  they cost high work RAM: 34,512 bytes for hello's 43,640 of code. Without them the screen has the registers and
  the address of the failure, which `satsym lookup` or `addr2line` turns into a line on the PC. A program that writes
  over them shows `the symbols were overwritten` and no names. A program built with make asks for them with
  `CRASH_SYMBOLS=1` (`build.post.bin.mk` runs `satsym embed`, from the toolchain's `bin/` or `SATSYM`, and
  `CRASH_SYMBOLS_LIMIT` is the heap's end, 0x060FB800 on the SGL face), off by default (#25). One with `SPECS` or a
  `LINKER_SCRIPT` of its own can run `satsym embed <program>.elf <program>.bin` before it makes its disc, if it is
  linked with libjanus and with `-Wl,--undefined=_jsym_open`, which brings the symbols' reader: a program without
  symbols doesn't carry it (3.3 KB, #1033), and `satsym embed` refuses one that lacks it.
- **What isn't known is a `?`.** In a function's place, the address is in none of the program's. In a line's, the
  function has none (assembly without debug information). As the last line, the last frame's caller isn't known:
  its function has no unwind data, as `memcpy`, or it is an interrupt handler, which nothing called. Then
  `pr?` says where PR points: for a function that calls no other, that is its caller. `...` means there were more
  than 24.
- **`near`.** A CPU address error is taken one instruction after the access, or two when the access is in a delay
  slot, and by then PC may be in another function (measured on the console, #161). The screen finds the access from
  PC, the code and the registers, and shows its line. When more than one access could be it, or none, the first line
  is `near` PC. So are a stack overflow's, a DMAC's address error's and a slot illegal instruction's, whose PC only
  says where the CPU was going.
- **A NULL pointer doesn't fault**: address 0 is the BIOS's ROM. When GCC sees the dereference, which it looks for in
  a Release build (-O2) and not in a Debug one (-Og), it calls `abort()`, and the first line is the dereference's.
  The others read the ROM, or their write is dropped, and go on.
- **Names are the linker's.** A C++ name is as the linker has it (`sh2eb-elf-c++filt` reads it).
- **A function GCC inlined is a frame of its own** (#398), at the same address, before the one it was inlined into:
  each with its own name and line, the innermost first, and the function it is in at the line of the call. satsym
  reads them from DWARF's `.debug_info` (`DW_TAG_inlined_subroutine`) into the table; `addr2line -f -i` says the
  same.
- **A failure on the slave stops the master too**, with an NMI that the slave asks the SMPC for (NMIREQ, which either
  SH-2 may issue, ST-169-R1, table 2.5, p. 20). It reaches a master that waits for a job, that is in a loop of its own
  or that has its interrupts masked. Nothing times a job, so one that takes long is never taken for a failed one.
  When both CPUs fail, the screen has the master's crash and then the slave's. `exit()` is not a failure, on either
  CPU.
- **A program with an NMI handler of its own** (`cpu_intc_ihr_set(CPU_INTC_INTERRUPT_NMI, ...)`) takes Janus's out of
  the vector. The job system still shows the slave's failure (`cpu_jobs_wait`, `cpu_jobs_job_wait` and
  `cpu_jobs_done` look for it), and so does a master entry of the program's own (`cpu_dual_master_set`), which never
  takes the failed slave's notification for one of the program's (#25); elsewhere only the slave's SCI says it. The
  NMIs that aren't a crash's, the
  reset button's and a clock change's, go to the handler the vector had before Janus's.
- **The screen needs little of the program**: no heap, no dbgio, and none of the program's VDP2 registers. It shows
  over a fade to black, over windows and in any colour RAM mode.

What it costs a program that never fails: 8,036 bytes of hello's binary (94,616 to 102,652, Release, no symbols),
and nothing at run time but setting the vectors at the start.

`crash.py` builds and runs `tests/crash`. It works out what must be shown from the discs' sources, compares the text
it reads out of VDP2 and the picture, dot by dot, and checks the addresses with `addr2line` and `nm`, and the
registers with the emulator's. Its controls are in its header. When both SH-2 fail at once, the slave's NMI may come
while the master is still in its crash's entry, before it says it took the screen: each entry in assembly says so
before its first call to C, and the NMI returns at once when it comes in an entry before that (#411). The
`crash_slave_entry` discs pause the master in copies of the entries (at the start, before the call to C, and in an
assert's) until the slave's NMI comes, and must show both crashes; `crash_slave_entry_out`, the control, has the
master wait as long in its own code, and shows the slave's alone. With `--sdk` of a tree from before #411 with only
the pause in its entries, the three show the slave's alone. `--sdk` with the sdk of a tree from before #25 must
fail. `crash_inline` fails inside a static function inlined twice, in a function inlined
into `main`: its screen lists the three (#398), each checked against `addr2line -i` at its level; with a tree from
before #398 the screen has one. `crash_slave_hold` fails on the slave in a handler that comes while its SMPC hold
waits for its command (#778): the slave gives the lock back once it has asked for the NMI, and the master's screen
sends CDOFF and SSHOFF; with `--sdk` of a tree from before #778 (f090a341) the screen never comes. It takes some ten
minutes.

```
python3 sdk/tests/crash.py build/sdk
python3 tools/tests/satsym_test.py build/tools/satsym ~/.local/x-tools/sh2eb-elf/bin/sh2eb-elf-
```

[`tests/crash_symbols_default.py`](tests/crash_symbols_default.py) checks the default's rule (#25): it configures
Debug without `satsym`, Release, and Ninja Multi-Config, reads what ninja would run for each `.bin`, and builds the
Debug program without `satsym` and then with it. It needs no emulator, and a Ninja reference build. Its control is
`--sdk` on a tree from before 03-12-2026, which asked `CMAKE_BUILD_TYPE`. Under Ninja Multi-Config it also builds
`plain`, on libjanus, and `sgl_plain`, on libsgl, in Debug and in Release (#433): each links its configuration's
`libjanus.a`, `libsgl.a` and start file, which the stage keeps in `janus/lib/<config>/` (the maps say which),
each Debug `.bin` carries its symbols (the anchor `satsym embed` writes, and the table after the program) and
each Release `.bin` is objcopy's, both kept in `<config>/` beside their `.elf`, and `cmake --install --config Release`,
run after Release's whole build (the install takes what the build made, `janus.vsix` among it, which the two programs'
targets don't ask for, #803), puts Release's `libjanus.a` in `sh2eb-elf/lib` and `janus.vsix` in `share/janus/vscode`. With `-G Ninja`
every file stays where it was. The control for #433 is `--sdk` on a tree from before it, whose link finds no
`janus/lib/libjanus.a`:

```
python3 sdk/tests/crash_symbols_default.py build/sdk
```

The make build (#25): Janus installed by make (`sdk/janus/Makefile`, `libjanus-install-release`, with
`LIBYAUL_IP_DIR` when the libyaul submodule isn't beside it) builds `tests/crash/make/Makefile`, crash_address's
case, with its symbols and, with `CRASH_SYMBOLS=0`, without them; its header has the two commands.
`crash.py build/sdk --make <folder>` runs both and checks them as `crash_address` and `crash_nosymbols`.

On a console, the photos of these discs are what #25 and #368 wait for. `crash.py build/sdk --keep <folder>` leaves
them in `<folder>/release`:

| Disc | What the photo must show |
|---|---|
| `crash_address` | `CPU address error`, `On the master SH-2:`, and `level_three`, `level_two`, `level_one` and `main`, each with the line of `main.c` that its `frame` comment marks |
| `crash_undefined` | `Illegal instruction`, with `undefined_three`, `undefined_two`, `undefined_one` and `main` |
| `crash_null` | `abort() called`, with `null_read`, `null_caller` and `main` |
| `crash_registers` | r0 to r14 with their own number in each byte, `mch` 21212121, `mcl` 22222222, `gbr` 23232323, `pr` 24242424, `sr` 00000001 |
| `crash_job_address_all`, `crash_job_assert_job` | the slave's failure: `On the slave SH-2:`, with `job_level_three`, `job_level_two`, `job_run` and `_slave_entry` |
| `crash_slave_masked` | the same with no job and the master's interrupts masked: `slave_fails` and `slave_entry`. If it stays on `the program runs`, the slave's NMIREQ doesn't reach the master there |
| `crash_slave_clock` | the same from 352 dots, on a picture of 320 |
| `crash_slave_own_entry` | the same with the program's own NMI handler and its own master entry (`cpu_dual_master_set`), the master's interrupts on: the crash comes a few tenths of a second later than `crash_slave_masked`'s, after the four NMIs nobody answers. If it shows `the master's entry took a notification`, the slave's notification reached the program's entry (#25) |
| `crash_clock_vector` | no crash: the lines `nmi entry`, `352: ... changed, 11 is` and `320: ... changed, 11 is`, and `control: 11 written 0600FFFF, read 0600FFFF`. Vector 11 must be the `nmi entry` address on all three; a line `352: vector 11 ...` or `320: vector 11 ...` says the boot ROM's clock change wrote it (#25) |
| `crash_stack_address`, `crash_stack_assert` | `crash_address`'s and `crash_assert`'s screens: the stack below `main` is painted before the failure, which only `crash.py` reads |
| `crash_broken` | `crash_address`'s text over a screen faded to black, in windows and with #348's cycle patterns |
| `crash_place_*` | the first line's address is `_place_access`'s in that disc's map. `crash_place_two` says `near` |
| `crash_job_slow_all` | the control: `the program runs`, and five seconds later `the job ended` |
| `crash_inline` | `CPU address error`, and `inline_read`, `inline_sum` and `main` at the same address, each with the line of `inline.c` that its `frame` comment marks |

### clangd

A new project works in any editor that speaks clangd, with nothing to set in the editor: the preset
writes `build/saturn/compile_commands.json`, and the project's `.clangd` tells clangd how to read it.
LLVM has no SuperH target, so clangd parses the code as i386 with a 64-bit long double, the one target
whose sizes and alignments are all the SH-2's, and [`cmake/janus-clangd.h`](cmake/janus-clangd.h) sets
what still differs (the byte order, the `<stdint.h>` types GCC makes `long`, the SH-2's macros). The
measurement is in [`../docs/decisions.md`](../docs/decisions.md). Build once (`cmake --preset saturn`)
before opening the project, so the compile database exists. The check, on a configured project:

```
python3 sdk/tests/clangd_test.py <clangd> <folder> <project>
```

What an editor shows on hover over every public function (#44): clangd's hover, asked as VS Code's clangd extension
asks for it, over each function a package's headers declare (the list is clangd's own, from a file that includes them
all), read for a description, every parameter named in the comment and an example. Its control is a header of its
own with a function with no comment and one with no parameter named and no example, which must be found short of
exactly those. It reads clangd's default comment format and the one `CommentFormat: Doxygen` in `.clangd` gives:

```
python3 sdk/tests/clangd_hover.py <clangd> <package folder> <configured project> [--report <file>]
```

On the 0.1 package built from da3bd122 with clangd 23.1 (17-12-2026): 1562 functions in 180 headers, every one with
its description and its parameters, 792 with no example, so it exits 1 until they have one. Those with no example,
by library: libjanus 517 of 1029, liblayer2d 105 of 111, libsgl 80 of 198, libtask 28 of 31, mic3d 27 of 53,
libbcl 11 of 11, libcodec 10 of 11, libmeter 10 of 12, libgame2d 3 of 68, `sys/init.h` 1 of 1; libfiber, libmenu
and its scroll menu, libtga, `crc.h` and `prng.h` have one everywhere.

The template's `.clangd` sets `CommentFormat: Doxygen` (#867): the hover shows a comment as sections (Brief,
Parameters with their text, Returns, Details), and an example written `### Example` over its code block as a
title, where `@par Example` comes out as "**@par** `Example`". That format drops a `@param` that names two parameters
at once, so each names one (`cpu_divu_64_32_set` and `cpu_divu_fix16_split` were the two). Over the same package with
this tree's headers (clangd 23.1, 18-12-2026), both formats give the same 770 passing and none short of a parameter.

The check that an install builds what the repository builds, and that the project holds the template's agent skill
byte for byte (#52, below):

```
python3 sdk/tests/new_project.py <folder> build/sdk/samples/hello
```

The check that the agent skill's steps for a model (#1051, `reference/models.md`) give a disc that draws it: on three projects of
that Janus, each with a model of the samples copied in and nothing else from outside, one with a decisions file beside it (#1049), it makes the sheet, adds the page's line and
its program, builds, and holds the disc's frame against the sheet's picture. The control holds each against another's:

```
python3 sdk/tests/skill_model.py <folder> --config <emulator.ini>
python3 sdk/tests/skill_model.py <folder> --config <emulator.ini> --control
```

That a `janus new` project passes `janus check`, and that the same project with its first line of text changed
fails it, with every differing pixel in the text's row marked in `diff.png` and counted, and passes again after
`janus check --accept` (#658). Before the changed line, the project's `check/expected.png` is taken away: the check
must still run, write the frame and fail with "no expected frame yet", and `--accept` must write that frame back
equal to the template's, dot for dot (#860). The emulator.ini is `janus check`'s, its paths absolute or from its own folder:

```
python3 sdk/tests/janus_check.py <folder> <emulator.ini>
```

And that an install into the toolchain's own folder overwrites none of the toolchain's files, and that a
program of picolibc alone (`-specs=picolibc.specs`) still starts there with picolibc's `crt0.o`, not Janus's
`janus-crt0.o` (#191). It installs into a copy of the build's toolchain; its control puts Janus's start file
over picolibc's, as every install did before #191, and must fail naming `sh2eb-elf/lib/crt0.o`:

```
python3 sdk/tests/install_collision.py build/sdk
python3 sdk/tests/install_collision.py build/sdk --control crt0
```

And that the stage holds the headers, linker scripts and specs files the `build-files.mk` list and nothing else, also
in a build folder configured again (#801, #815): they are copied into the stage at configure and the install takes the
stage's whole folder, so a file taken out of a list used to stay in the stage and in the install. It configures the sdk
with a copy of `sdk/janus`, adds entries to the copy's lists (three headers of libjanus's, one in a folder of its own,
one two folders down, one in a folder other headers share; a linker script and a specs file of libjanus's; a specs file
and a linker script of libsgl's), configures the same folder again, takes them out and configures once more: the stage
must be the first one's (the same files, the same dates, so no program is built again for them), with the archives and
objects of `lib/` untouched, and an install of it must hold none of them. Before anything is built it installs once
(#816): that install must fail naming the build step to run, and install nothing. The same must happen to an install
of a configuration that wasn't built (#829): after `janus_vsix` alone, and under Ninja Multi-Config, with only
Release built, for `--config Debug` and for a mistyped name. Nothing is compiled (the test writes a stand-in for the
start object the install looks for); it needs a Ninja reference build. Its controls are `--sdk` on dfdfeefc's `sdk/`
(`git archive`), which must fail with the linker scripts and specs files still in the stage and the install, and with
CMake's own message for the install before the build; and on cbd0d756's, which must fail because what wasn't built
installs without its libraries:

```
python3 sdk/tests/stage_headers.py build/sdk
```

And that a project outside `sdk/` that adds it with `add_subdirectory` builds it too, configured as the
repository's build was:

```
python3 sdk/tests/subdir_project.py build/sdk
```

That the toolchain file refuses a CMake made for MSYS or Cygwin, which Git Bash may find before the native one, with a
message that names it (#1098); where there is none, that part is said to be skipped:

```
python3 sdk/tests/host_cmake.py
python3 sdk/tests/host_cmake.py --control
```

And that a program's own `-O` is the one in effect, with nothing of libjanus's after it on its compile
line, while a program that sets none keeps libjanus's:

```
python3 sdk/tests/program_flags.py build/sdk
```

And that a C++ program links with gcc, the specs in libjanus's order and no library g++ adds, beside a C
one as the control:

```
python3 sdk/tests/cxx_link.py build/sdk
```

And that a program is linked again when a file of Janus its link reads changes, and only then: `libjanus.a`,
a start file, a `LIBRARIES` archive, Janus's linker scripts and specs files; a change to `janus.specs` or
`janus-assert.specs`, which the compile reads too, compiles the program again, and one to `ip.specs` or `ip.x`
makes the IP.BIN again. It changes them in a copy of `sdk/` and builds hello and a program with `LIBRARIES tga`
over it. Each control takes a line out of the copy of `saturn.cmake`, and must fail at its own step (its first
FAIL line names it):

```
python3 sdk/tests/relink.py build/sdk
python3 sdk/tests/relink.py build/sdk --control unlinked
python3 sdk/tests/relink.py build/sdk --control startfiles
python3 sdk/tests/relink.py build/sdk --control libraries
python3 sdk/tests/relink.py build/sdk --control scripts
python3 sdk/tests/relink.py build/sdk --control specs
python3 sdk/tests/relink.py build/sdk --control compile
python3 sdk/tests/relink.py build/sdk --control ip
```

And that two clean builds of the same tree give the same libraries and start files, byte for byte (#442): the
sdk is built twice into the same folder of the test's own, without samples and tests, and every file of the stage
is compared. Its control builds a copy of `sdk/` that gives no `-frandom-seed`, and must fail naming the
libraries and `init.o`:

```
python3 sdk/tests/reproducible.py build/sdk
python3 sdk/tests/reproducible.py build/sdk --control seed
```

The check of libjanus's arena and memb allocators, built with the PC's own compiler apart from the
Saturn build: every block they hand out lies inside its buffer, is aligned, and never overlaps another
live one ([`tests/mm/mm_test.c`](tests/mm/mm_test.c)):

```
cmake -S sdk/tests/mm -B build/mm
cmake --build build/mm --config Release
ctest --test-dir build/mm -C Release --output-on-failure
```

The allocator behind `malloc` has a test of its own, its lists and the addresses it gives, and so have libbcl's decoders,
over streams at random and damaged ones ([`tests/tlsf`](tests/tlsf), [`tests/unpack`](tests/unpack), #930, #942).
libbcl's LZ4 decoder is held to `LZ4_decompress_safe()` run beside it, block by block, the same bytes and count or
both refusing (#950):

```
cmake -S sdk/tests/tlsf -B build/tlsf
cmake --build build/tlsf --config Release
ctest --test-dir build/tlsf -C Release --output-on-failure
cmake -S sdk/tests/unpack -B build/unpack
cmake --build build/unpack --config Release
ctest --test-dir build/unpack -C Release --output-on-failure
```

libbcl's packers for the console, the state packer (`state_pack.h`) and `bcl_lz4_compress()` (#1259), are tested on the PC by
[`tests/state_pack`](tests/state_pack): pieces of every shape there and back, every bit of a packed state changed, every
cut and every room, and the LZ4 blocks through LZ4's own decoder. `state_pack.py` runs them on the emulator, on the master and on
the slave, and holds the bytes to the PC's, has the PC unpack the console's, and asks for 128 KB of grids in under 5 s
each way; its `--control` changes a byte of each block. `--install <folder>` builds the disc with an installed Janus:

```
cmake -S sdk/tests/state_pack -B build/state_pack
cmake --build build/state_pack --config Release
ctest --test-dir build/state_pack -C Release --output-on-failure
python3 sdk/tests/state_pack.py build/sdk
python3 sdk/tests/state_pack.py build/sdk --control
```

`input_text_update` has a PC test too ([`tests/input_text`](tests/input_text), #1260): every key number with and without
Shift, Caps Lock and Num Lock, against a table written from the USB HID tables, and the orders a keyboard's reports can
come in.

libmenu has one too ([`tests/libmenu`](tests/libmenu), #1166): a scripted pad over a list longer than its view, and
the rows that the row callback is given at each step, scrolling at the edges and with the lit entry in the middle, with
and without going around the ends; with it, the repeat of held buttons (`input_repeat_update`) and the debug text of a
menu that uses none of this. Its control expects one step's rows wrong and must fail:

```
cmake -S sdk/tests/libmenu -B build/libmenu
cmake --build build/libmenu --config Release
ctest --test-dir build/libmenu -C Release --output-on-failure
```

The LZ4 cases on the SH-2 too, on the native emulator; `--bench` also times the reference beside ours over the
compression test's corpus into high work RAM, VDP1 VRAM and VDP2 VRAM, and `--control` must find the one case it
changes:

```
python3 sdk/tests/unpack.py build/sdk --bench
```

The check of libjanus's SMPC peripheral parser, built the same way: INTBACK results laid out as the
SMPC manual gives them go through the parser's own interrupt handler, and every pad straight on a port
or behind a SEGA Tap or a 6P must be in the peripheral list, empty connectors included
([`tests/smpc/smpc_test.c`](tests/smpc/smpc_test.c)). Then the device getters: a pad with A held
must read A pressed and held, and a port with nothing in it (never plugged, or unplugged while A
was held), a multitap's own entry and an unplugged keyboard, mouse or wheel must read no button
and the stick and wheel at their centre, where libyaul read every button held (#461). `direct_ids` is what each port
has directly on it, which decides who is asked for force (#1071). `SMPC_DIR`
points it at another parser, such as libyaul's, without touching the tree (with
`-DTEST_GETTERS=OFF`, as libyaul's getters read the bytes another way):

```
cmake -S sdk/tests/smpc -B build/smpc
cmake --build build/smpc --config Release
ctest --test-dir build/smpc -C Release --output-on-failure
```

The check of libjanus's RAM cartridge detection, built the same way over a modelled A-bus: a 4 MB cartridge (ID
5CH, what a SAROO answers by default) and a 1 MB one with its DRAM mirrored are found with their size and first byte,
an ID that is neither touches no DRAM and puts the SCU's A-bus settings back, and the settings written for a cartridge
have CS0's external wait on, so a cartridge that holds a read with WAIT, as the SAROO does while its SDRAM is late,
gives its data and not the previous read's (#29; [`tests/dram_cart/dram_cart_test.c`](tests/dram_cart/dram_cart_test.c)).
`DRAM_CART_DIR` points it at another copy of `dram-cart.c`: the control is 904837ad's, which fails the external wait.
The same build has the SAROO's 8 MB (#1062): `saroo_ram_test` finds them over a modelled SAROO and not over any other
cartridge, where nothing may be written, nor over memory that repeats or loses a word (`SAROO_RAM_SOURCE` points it at
another copy, and one without the ID's check or without the read back must fail), and `dram_cart_heap_test` has them in
the cartridge's heap:

```
cmake -S sdk/tests/dram_cart -B build/dram_cart
cmake --build build/dram_cart --config Release
ctest --test-dir build/dram_cart -C Release --output-on-failure
```

Its console side, [`tests/cart_reads`](tests/cart_reads), a disc for a console with a RAM cartridge in the slot (a
SAROO is one by default). It lays the cartridge's heap out as perf_meter_times_console's (one block of 54,321 bytes
taken, the rest free, TLSF's last block at the cartridge's last word) and reads it as tlsf_pool_walk does, each size
word twice with a walker call between, and reads the last size word twice right after a word far away in the free
block. Each of six conditions, three ASR0 settings (CS0's external wait off as 904837ad's, on as Janus's since #29, and
the SAROO firmware's own) with the CD idle and with the slave reading the disc, takes every position once in six reps.
The control is the same reads of a copy in low work RAM, whose answer is known: none wrong; a self-check against a
planted wrong answer must catch every read before the reps start. The screen gives each rep's wrong reads, and the
totals by kind (the walk's first read, its second, the far pairs) with those that gave the previous read's data
(stale), and the first wrong read. Built as a project (its CMakeLists.txt says how); on the native every count is 0,
as it models no cartridge that holds a read, and it ends by frame 4,820 with the US BIOS and the ODE (some 175 later
with the console's drive). On a SAROO (#29, two runs)
the wait off gave wrong reads in every rep, about 30 with the CD idle and 1,650 with it reading, and the other two
settings and the control none; version 0.1.0, the whole cartridge read word after word, found no read wrong.

The check of libjanus's VDP2 scroll screen setters, built the same way: a screen set as cells after
being a bitmap, or after other cells, must be left with the same VDP2 registers as the same screen set
as cells from the start, and a screen set as a bitmap must get its size and colour count in the bits
the VDP2 reads, and the setters must stop with an assert on what they can't set (a screen they don't
list, NBG2 above 256 colours, an NBG1 bit map at 16,770,000, a screen's planes in two map offsets, #122)
and give a page at VRAM 0 map offset 0, and `vdp2_vram_control_set` must keep the VRAM control it is given,
which libyaul's kept as the bytes of the pointer to it (#187), and leave RAMCTL's colour RAM mode and rotation
data bank selects as they are, stopping when the coefficients go to colour RAM outside mode 1 (#389), and the colour
calculation setters must write each field where ST-058-R2 puts it and nothing else, and stop on what the VDP2 has no
bits for (#69), and the register-level calls must change only the bits under their mask, put an even
offset's byte in the word's high byte, write the register named during the call, and put the rotation parameter
tables, the coefficient table and the back colour where they are told, each longword high word first, with BKTAU
and BKTAL the whole address in words (#581), and the field calls must write a field's value at its place and no
bit past it, a priority group's bytes from its first number to its last and none outside, and each scroll screen's
character control field where ST-058-R2 4.5 puts it (#613), and a screen's planes, map offset, pattern name
control and bit map must come from an address's place in VRAM by the VDP2's page sizes and supplement rule, with
the supplement the same as `vdp2_scrn_pnd_set`'s for every character, and a bank given a use must keep or take it
from the other banks as the caller says (#614), and the reduction step must be 2^32 / scale, the rotation parameter
tables, RPTA, a matrix's A to F, Mx and My, KTCTL, KTAOF and KAst where ST-058-R2 6 puts them, and a perspective
coefficient within half a unit of 1/65536 of 128 / n (#615), and `vdp2_cram_mode_set` must write each colour RAM
mode ST-058-R2 3.4 gives in RAMCTL's CRMD and no other bit, `vdp2_cram_mode_get` must read CRMD alone, and a mode
the manual doesn't give must stop with an assert and, past it, still change CRMD alone (#760;
[`tests/vdp2/vdp2_test.c`](tests/vdp2/vdp2_test.c)). `VDP_DIR` points it at another copy of the setters, such
as libyaul's (which has no `vdp2_scrn_cc.c`, no register-level calls and no colour RAM mode names: the test then
skips those checks, and
says so):

```
cmake -S sdk/tests/vdp2 -B build/vdp2
cmake --build build/vdp2 --config Release
ctest --test-dir build/vdp2 -C Release --output-on-failure
py sdk/tests/vdp2/regs_controls.py              (61 controls of the register-level calls and the colour RAM mode, #581, #613 to #615, #760)
py sdk/tests/screen_plane.py                    (gamemath's screen plane against the exact ramp, depth and scales, #615, #947)
py sdk/tests/fix16_sqrt_all.py --cc gcc         (fix16_sqrt for all 2^32 values, and three broken copies, #927)
py sdk/tests/uint64_sqrt_all.py --cc gcc        (uint64_sqrt for every 64-bit value, and four broken copies, #927)
py sdk/tests/access_place.py                    (Janus's cycle pattern placement against access.h's limits, #616)
py sdk/tests/access_banks.py                    (the same with each screen's data in any bank, #1040)
```

On Windows, build it with Visual Studio's generator: MinGW-w64's gcc stops at `tests/mm/host/sys/cdefs.h`'s
`#include_next` under `-pedantic`.

Janus's `vdp2/fields.h` on its own (#542), [`tests/vdp2_fields`](tests/vdp2_fields), on the PC: every function in
the header, and its field macros, against ST-058-R2's tables, each case naming its section and page: the VRAM banks
at each bank's ends, RAMCTL's four RDBS fields with each value, Table 4.8's twelve rows at every plane boundary in
VRAM (each page size, plane size and character size), the map and map offset registers, Figure 4.10's eight
supplement layouts for every character number, each screen's character control fields both ways, BGON's
transparency bits, the color RAM modes, the rotation parameter and back screen table addresses at every place a
table can start, the coefficient sizes, KTAOS and KAst, the reduction step and the perspective coefficient. A
function the header gains with no cases fails the run. `--controls` breaks one rule of each of the 26 functions (and
one field macro) in a copy of `fields.h`: each of the 27 runs must fail in that function, and its object must not be
the original's. The rest of Janus's VDP2 runs over it through `vdp2_test` and libsgl's scroll module through
`sgl_registers.py`:

```
py sdk/tests/vdp2_fields.py --cc gcc
py sdk/tests/vdp2_fields.py --cc gcc --controls
```

The check of gamemath's `abs` in C, built the same way: the macro `gamemath/defs.h` defines after the C
library's `stdlib.h` must give each type's magnitude, which libyaul's gave as 0 for every number not
negative (#187; [`tests/gamemath/gamemath_test.c`](tests/gamemath/gamemath_test.c)). `LIBJANUS` points it
at another copy of libjanus, such as libyaul's:

```
cmake -S sdk/tests/gamemath -B build/gamemath
cmake --build build/gamemath --config Release
ctest --test-dir build/gamemath -C Release --output-on-failure
```

The check of the Action Replay's `arp_function_callback_set`, built the same way: it must clear the whole
callback from its start and no byte after it, where libyaul's started 4 bytes in and cleared 4 past its
end (#187). `_callback` is static, so the test includes `arp.c` itself, and checks the range the clear writes
([`tests/arp/arp_test.c`](tests/arp/arp_test.c)). It also checks the link's handshake (#205): the bus `arp.c`
sees there is a model of the PC's Comms Link card, written from Charles MacDonald's hardware notes, that records
every access, and `arp_busy_status`, `arp_byte_read` and `arp_byte_xchg` must reach only the card's three
registers (`0x22080001` output, `0x22100001` status, `0x22180001` input), with the write to the output as their
one write: it is the acknowledge that clears the card's flag. libyaul's `arp_busy_status` wrote `0x00` to
`0x22000001`, a byte of the cartridge's flash, and fails there. `LIBJANUS` points it at another copy of
libjanus, `ARP_DIR` at another copy of `arp.c`:

```
cmake -S sdk/tests/arp -B build/arp
cmake --build build/arp --config Release
ctest --test-dir build/arp -C Release --output-on-failure
```

The check of the Action Replay's flash ID getters, built the same way: `flash_vendor_get` and `flash_device_get`
must read two different words, 0x1F1F and 0xD5D5, at 0x22000000 and 0x22000002, and leave the chips in normal
reads (#892; [`tests/flash/flash_test.c`](tests/flash/flash_test.c)). The bus `flash.h` sees is a model of the
cartridge's two Atmel AT29C010A, one per byte lane, written from the chip's datasheet (Atmel 0394F: the ID entry
and exit sequences, the manufacturer code at the chip's address 0 and the device code at 1) and Charles
MacDonald's notes (the two chips, 256 Kbyte at 0x22000000), not from `flash.h`'s macros; its own control drives it
by hand where the answer is known. The model also has the datasheet's 10 ms pauses after the ID entry and the exit
(#897): the FRT `flash.h` reads is the test's clock, a 16-bit FRC that starts near its wrap and moves 1 or 7 ticks
a read, and a read sooner than 10 ms after a command fails, at each of the SH-2's four clocks and the FRT's three
divisors; the model's control fails a read one tick early. libyaul's `flash_device_get` read the vendor's word, and
neither getter waited until #897: built against those with `FLASH_DIR` (a folder holding a `flash.h` and its
`flash/map.h`), the cases fail. chevoz has no Action Replay yet (#896), so the getters are not run on the emulator:

```
cmake -S sdk/tests/flash -B build/flash
cmake --build build/flash --config Release
ctest --test-dir build/flash -C Release --output-on-failure
```

The check of the CD file system's primary volume descriptor, built the same way: `cdfs.c`, with `DEBUG` as
libjanus builds it, reads a disc the test serves through its `sector_read` and must stop on its assert when
the identifier is not "CD001", which libyaul's never did (#187). Not a disc image: one with the identifier
altered doesn't start, since the CD block reads the same five bytes and the BIOS stops at its CD player
([`tests/cdfs/cdfs_test.c`](tests/cdfs/cdfs_test.c)). The same test lists a directory of the longest full ISO
9660 names and a whole 8.3 name, each with its own sector and size, and one whose last record ends on the sector's
last byte (#248). `LIBJANUS` points it at another copy of libjanus, `CDFS_DIR` at another copy of `cdfs.c`:

```
cmake -S sdk/tests/cdfs -B build/cdfs
cmake --build build/cdfs --config Release
ctest --test-dir build/cdfs -C Release --output-on-failure
```

The check of the 2D layer's VDP1 VRAM placement (liblayer2d, built with libjanus's memb the same way):
characters, lookup tables and Gouraud tables placed and freed in random order must each start on the 8
bytes their command table field counts in, stay inside their region and lie over no other, a full or
fragmented region must say what was asked and what is free, and the loads must wait in Janus's queue for
VBLANK-IN; its control forces a placement over another, off the 8 bytes and past its region's end, and
each must be caught ([`tests/sprite_vram/sprite_vram_test.c`](tests/sprite_vram/sprite_vram_test.c)).
`LIBLAYER2D` points it at another copy of the layer:

```
cmake -S sdk/tests/sprite_vram -B build/sprite_vram
cmake --build build/sprite_vram --config Release
ctest --test-dir build/sprite_vram -C Release --output-on-failure
```

The check of the 2D layer's texture cache (liblayer2d's `texture_cache`, #904), built alone on the PC: random
workloads of finds, adds, removes and clears over regions of 4 KB to the whole texture partition, 8 to 512 records
and 1 to 3 kept frames, checked after every call against the test's own list of what the cache holds. No texture
may lie over another, off 20H bytes (CMDSRCA's boundary, ST-013-R3 §6.5, p. 103) or past its region's end; a texture
used by one of the kept frames may never be evicted; nothing may be evicted while a gap and a record are free; an
add may fail only when evicting every evictable texture would leave no gap that fits or no record, and then evicts
nothing; and the counts must be the test's. The gap lists must hold just the gaps between the textures, and the
evictions and failures may pass a best fit's on the same workloads by a tenth at most (#968). Its controls build copies
of the cache with one line changed, a texture of the frame before taken as evictable, a gap one unit short taken as
fitting, no eviction for room, what a new texture leaves of its gap put in no list, and each eviction counted twice, and
each must be caught by its own check
([`tests/texture_cache/texture_cache_test.c`](tests/texture_cache/texture_cache_test.c)).

`texture_cache_add_end` (#988) has the same workloads with textures of two kinds, one that stays from the low end and
one that goes by from the high one: each must land at the place nearest its end that no kept texture lies on, by the
test's own search, and evict what lay there and nothing else. By hand it has the case it is for: eight textures of the
two kinds in a full region, where `texture_cache_add` finds no run for a large one and this places it. Its six controls:
the frame before's texture taken as evictable, every texture taken as the end of a run, a texture beside the new one
evicted too, the wrong side of the gap, what is left of the gap put in the wrong list, and the highest texture
forgotten. `LIBLAYER2D` points the test at another copy of the layer:

```
cmake -S sdk/tests/texture_cache -B build/texture_cache
cmake --build build/texture_cache --config Release
ctest --test-dir build/texture_cache -C Release --output-on-failure
```

The check of libmic3d's texture sets (`mic3d/texture_set.h`, #700), built on the PC over that cache: the test's memory
stands for VDP1 VRAM and every load is written at once, the worst the hardware can do to the list being drawn. After each
frame every texture drawn is read from where the list says and must be its own dots, or its own small version, for that
frame's list and for the last one's. On top of it, what is evicted and in what order, the cap a frame, a full DMA queue,
which textures give their places when a frame's don't fit, and that a scene that stays the same stops loading. Its eight
controls change a line of the set each: a frame less kept, no order, no cap, no place given, no margin, a loading frame
left in the order it loaded, a texture no longer needed left in the list, and half the room asked for:

```
cmake -S sdk/tests/texture_set -B build/texture_set
cmake --build build/texture_set --config Release
ctest --test-dir build/texture_set -C Release --output-on-failure
```

What the texture cache costs: `texture_cache_cost.py` builds a disc that times `texture_cache_add` with 100, 400 and
1400 textures held (#968) and `texture_cache_add_end` with 150 and 600 (#988), the records in high and in low work RAM,
and runs it on the native. With a gap that fits, an add at 1400 textures may cost 1.2 times what it costs at 100; so may
one from an end into a gap there, at 600 against 150. One to a gap at the other end walks every texture, and is
reported. The controls are walks: one of every texture must cost at least 8 times more at 1400 than at 100, and what the
far gap costs over the near one at least 3 times more at 600 than at 150.

```
python3 sdk/tests/texture_cache_cost.py build/sdk
```

The check of the 2D layer's VDP2 banks and cycle patterns (liblayer2d's `plane_banks`, #123): for every
set of NBG0-NBG3 a program can display (cells or bit map, each colour count, reduction and vertical cell
scroll the VDP2 manual allows each screen, in normal and in hi-res cycles, and a few sets with fixed banks
or CPU access), `tests/layer2d/plane_banks.py` lists the set, the layer answers with a plan or the screen
and what it lacks, and the same script judges the answer by the manual's rules, written apart from the
layer: every plan must pass them, every refusal must be one the script's own search can't beat and name
what it names. The controls, one read moved where Table 3.4 or Figure 3.5 forbids it, must be refused by
the layer's check and by the script ([`tests/plane_banks/plane_banks_test.c`](tests/plane_banks/plane_banks_test.c)).
A set the layer refuses must also stop `plane_banks_set` with the assert that names the screen (or the CPU
bank) and what it lacks; any other assert of the layer ends the test, and the script makes one fire to see
the test fail by it. The sets also hold the bytes a program keeps at a bank's end
(`plane_banks_screens_t.reserved`, #179: dbgio's last 16 KB of B1, the back screen table's word): one
combination in seven again with dbgio's bytes kept, and sets made for them (data that fills what is left
to the byte and one byte more, a bank kept whole). For every plan, the bytes past one bank's data are kept,
which the layer's check and the script must pass, and then one byte more, which both must refuse. A bit map
starts at its bank's start (Table 4.11, p. 97), so the plan puts one a bank, with other data after it (#214);
for every plan with two bit maps that would fit in one bank by bytes, the second moved into the first's bank
must be refused by both. Pattern names are read from two banks at most, one of A0 and B0 and one of A1 and B1
(p. 33, Figure 3.3; #341): the plan chooses banks that keep this, and a set with fixed banks that don't, or
that fits only without it, is refused, naming the first screen whose reads have no bank left
(`PLANE_BANKS_LACK_READS`). 55 sets made for it, with fixed banks (`cc_ratio` 0.1's, which the console drew
wrong, 0.2.0's, and every two banks) and with free ones, each carry the answer the page gives, which the layer
and the script's search must both give. And for every plan with room for it, one screen's pattern names moved
to the bank another screen's shut out must be refused by the layer, and by the script for that rule alone, so
without the rule the test fails. 52 sets with dbgio started (`plane_banks_screens_t.dbgio`, #345) also carry the
answer read from the manual, and so do 1,079 of the combinations, again, with NBG3 off and dbgio started. For
each of their plans, the one without dbgio's reads must be refused. A timing the CPU has in one half of a VRAM takes
the other half's read, on the console (#1038): 44 sets carry the answer that gives, one combination in 23 is
listed again with the CPU in each choice of banks in turn, and every plan that leaves a CPU bank without access at a
read of the other half, with that timing given to the CPU, must be refused by both for that alone. Sets whose screens
read the same characters (`plane_banks_screen_t.cg_shared`, #1057) are listed too: the shared bytes are counted once, and
each screen's reads are asked for in every bank they go through, so a plan with one of them taken out of the last bank,
or moved to another, must be refused. The same sizes with nothing shared carry the refusal they always had.
For every plan, `plane_banks_set` must stop
and write nothing when the set is wrong about whether dbgio is started. It needs
Python 3; `LIBLAYER2D` points it at another copy of the layer:

```
cmake -S sdk/tests/plane_banks -B build/plane_banks
cmake --build build/plane_banks --config Release
ctest --test-dir build/plane_banks -C Release --output-on-failure
```

## The IP.BIN

libjanus's `ip.sx` pulls in the binaries the BIOS checks byte for byte when it boots a disc: the
security code and the area codes. They come from the libyaul submodule as they are
(`LIBYAUL_IP_DIR`): this repository never copies them, and the implementation side of the clean
room ([`../docs/cleanroom.md`](../docs/cleanroom.md)) never opens them. The install copies them from
there into `share/janus/ip`, as libyaul's own install does, so that a project builds its disc without
the repository.

The disc's region is `saturn_add_disc`'s `IP_AREAS` (#39): the area symbols of the consoles it is for, upper case,
each once, out of `JTUBKAEL`, `JTUBKAEL` by default. J is Japan, U North America and E Europe; T, B, K, A and L are
the other areas the symbols name, unmeasured. A console boots the disc when the areas field holds its symbol and its
area code is among the IP.BIN's first N area codes, N the field's symbols, in any order (measured with the BIOS on
the native emulator, [`../docs/decisions.md`](../docs/decisions.md)). So the build writes one code per symbol, in
the field's order: J, T, U and E have one, B, K, A and L none, and a field with none of the four stops the build,
as does an unknown symbol or one named twice. `make-ip`, on the make route, does the same. The check,
[`tests/region`](tests/region): discs for J, U, E and JUE each boot with the JP, US and European BIOS exactly
where their field says, and the control, the IP.BIN `IP_AREAS U` gave before (field U, the four codes), boots
nowhere. `make_ip.py` checks the field and the codes against libyaul's own `make-ip`.

```
python3 sdk/tests/region.py build/sdk
```

`IP_CODE OWN` makes the disc's IP.BIN with none of those pieces (cheviman/saturn-bios#3): the security code's place is
empty, and each area code and the start-up code are a branch over themselves, of the same size, so the header and every
address stay as they were. The assembler gets no path to libyaul's folder, and the build doesn't need its files. **A
console's own BIOS refuses that disc**: it is for a BIOS that doesn't ask for them,
[saturn-bios](https://github.com/cheviman/saturn-bios). Without it, or with `IP_CODE SEGA`, the IP.BIN is the one above.
`-DSATURN_IP_CODE=OWN` on a project's configure makes it the default of all its discs. The make route has only libyaul's.
The check, which with `--own-bios` starts the discs on both BIOSes too:

```
python3 sdk/tests/ip_code.py build/sdk --own-bios saturn-bios.bin
```

## The assets

The samples' and the tests' pictures, sounds, models, fonts and strings are CC0 (#42), so an example can be copied
into a game with its assets: [`ASSETS.md`](ASSETS.md) lists each one, where it came from and its licence. The check
compares that list with the files git tracks, and its control adds a file nobody listed, which it must report:

```
python3 sdk/tests/assets_cc0.py
python3 sdk/tests/assets_cc0.py --control
```

The Saturn's buttons (#1191) come with Janus for a game to use, CC0 too: `saturn_add_button_art(<program> STYLES fill outline
PAD)` converts them into the program, and [`art/buttons/README.md`](art/buttons/README.md) shows them. Its script draws them
again and compares, with a dot changed as its control, and the sample's frame is checked with nothing held, with buttons held
and with a 3D Control Pad, whose picture is lit in the pad's place (#1216):

```
python3 sdk/art/buttons/make_buttons.py --check
python3 sdk/art/buttons/make_buttons.py --check --control
python3 sdk/tests/framecheck.py build/sdk/samples/buttons/buttons.cue sdk/samples/buttons/check/none.json
python3 sdk/tests/framecheck.py build/sdk/samples/buttons/buttons.cue sdk/samples/buttons/check/held.json --input sdk/samples/buttons/input-held.json
python3 sdk/tests/framecheck.py build/sdk/samples/buttons/buttons.cue sdk/samples/buttons/check/pad3d.json --input sdk/samples/buttons/input-pad3d.json
```

## Credits

Janus starts from [libyaul](https://github.com/yaul-org/libyaul), by Israel Jacquez and its
contributors, under the MIT license, and its toolchain from
[libyaul-build-scripts](https://github.com/yaul-org/libyaul-build-scripts).

libnet carries [lwIP](https://savannah.nongnu.org/projects/lwip/), by Adam Dunkels, the Swedish Institute of Computer Science and
its contributors, under the 3-clause BSD licence ([`janus/libnet/lwip/COPYING`](janus/libnet/lwip/COPYING)).

[sh4zam](https://github.com/gyrovorbis/sh4zam), Falco Girgis's math and memory library for the Dreamcast's SH-4 (MIT
license), is where the search for cycles that began with Janus's `memcpy` (#926) comes from: its benchmarks
([memcpy](https://sh4zam.com/benchmarks/memcpy/)) showed what a path for each alignment and a loop unrolled to the
bus's pace are worth. No code of sh4zam is in Janus, which has another CPU to write for; each file that took an idea
from it says which.
