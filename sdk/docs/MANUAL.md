# The Janus manual

This is the table of contents. Every page is a file of the repository, and the documentation site has them all, with the
reference of every function. To build the site for reading without a network: `python3 sdk/docs/build.py`, then open
`build/docs/html/index.html`.

## Where to start

| you want to | read |
| --- | --- |
| see something on the screen today | [Getting started](../GETTING_STARTED.md) |
| know which library to take | [The libraries, and which one to take](../template/.claude/skills/janus/reference/layers.md) |
| bring a game you have | [Porting a game to Janus](../template/.claude/skills/janus/reference/porting.md), and [from SGL, step by step](guides/porting.md) |
| find why it fails | [Debugging with the emulator and its MCP](../template/.claude/skills/janus/reference/debugging.md) |
| give it to someone | [Making a release disc](guides/release.md) |
| know what a word means | [Glossary](guides/glossary.md) |

## Making a game

1. [Getting started](../GETTING_STARTED.md): install, `janus new`, the first program, a picture, the pad, a disc.
2. [A project of your own](../README.md#installing-and-a-project-of-your-own): the build, updating, the editor, and
   [the assets it converts](../README.md#the-assets).
3. [How a Saturn game is laid out](../template/.claude/skills/janus/reference/game-structure.md): a small first program, a
   screen before the first long read, loading by level.
4. [The hardware, piece by piece](../template/.claude/skills/janus/reference/hardware.md): what each chip does and where
   its manual says so.
5. [Traps, and how to measure](../template/.claude/skills/janus/reference/traps.md): what works in the emulator and not on
   the console.
6. [Making a release disc](guides/release.md): `janus release` builds the disc, checks it against what the console asks,
   runs it and leaves the folder to hand over.

## The modules

The guide is the page to read first. The sample is a whole program in `sdk/samples`, and the test is what proves the
module in `sdk/tests`. Each header has its functions in the site's reference, with an example each.

### For the game

| module | guide | header | sample | test |
| --- | --- | --- | --- | --- |
| libgame2d, a 2D game in plain calls | [guide](guides/game2d.md) | `game2d.h` | `pong`, `primitives`, `ember_tide`, `editors` | `game2d/features.py`, `game2d/primitives.py` |
| liblayer2d, sprites, planes, text and fades | [guide](guides/layer2d.md) | `draw_list.h`, `scroll_plane.h`, `sprite_vram.h`, `fade.h` | `fade`, `tiles`, `hires`, `japanese` | `draw_list_work.py`, `plane_jump.py` |
| libmic3d, 3D models | [guide](guides/mic3d.md) | `mic3d.h` | `viewer`, `demo3d` | `mic3d_model.py`, `mic3d_clip.py` |
| libnet, sockets, the link cable and rollback | [guide](../janus/libnet/README.md) | `net.h`, `net/rollback.h` | `net_echo`, `net_pong` | `net_disc.py`, `tests/net`, `tests/rollback` |
| libtask, a frame's list of tasks | [guide](guides/task.md) | `task_list.h` | | `task_list.py` |
| libcodec, sound and video from the disc | [guide](../README.md#sound-and-video-codecs) | `codec/stream.h`, `codec/video_play.h` | `music`, `video` | `audio_stream.py`, `video_play.py` |
| libmenu, a text menu | [guide](../janus/libmenu/README.md) | `menu.h`, `scroll_menu.h` | `menu`, `files` | `framecheck.py` |
| libmeter, a frame's time on the screen | [guide](../README.md#the-performance-meter) | `perf_meter.h`, `loading.h` | `demo3d` | `perf_meter.py`, `loading.py` |
| libfiber, threads that take turns | [guide](../janus/libfiber/README.md) | `fiber.h` | `fiber` | `fiber_sr.py` |
| libbcl, packed files | [guide](guides/bcl.md) | `fs_load.h` | | `fs_load.py`, `compress.py` |
| libtga, TGA pictures | [guide](../janus/libtga/README.md) | `tga.h` | `tga` | `tga_cmap.py` |

### The console: libjanus

| module | guide | header | sample | test |
| --- | --- | --- | --- | --- |
| the start, memory, the pads, the clock | [guide](guides/system.md) | `janus.h`, `input.h` | `hello`, `input` | `start_options.py`, `stack.py` |
| the VDP1 and the VDP2 | [guide](guides/video.md) | `vdp.h` | `timing`, `blend`, `palette`, `tiles` | `vdp_sync.py`, `placement.py` |
| both SH-2, caches, jobs and time | [guide](guides/cpus.md) | `cpu.h` | `timing` | `jobs.py`, `sh2_cache.py`, `frt_perf.py` |
| files, saves and the CD block | [guide](guides/files.md) | `cd-block.h`, `cdfs.h`, `save.h` | `files` | `file_reads.py`, `save.py`, `cd_read.py` |
| sound | [guide](guides/sound.md) | `scsp.h` | `pcm`, `stream`, `music` | `song.py`, `sound_pcm.py`, `cdda.py` |
| gamemath, fixed-point math | [guide](guides/gamemath.md) | `gamemath/fix16.h`, `gamemath/angle.h` | | `fix16_trig_trunc.py`, `fix16_vec3.py` |

### Coming from somewhere else

| module | guide | test |
| --- | --- | --- |
| libsgl, SGL's names over Janus | [the port, step by step](guides/porting.md), [what is there](../janus/libsgl/README.md) | `sgl_list.py`, `srl_link.py` |
| other libraries | [Libraries from outside: cJSON, libGimbal, sh4zam](../README.md) | `cjson.py`, `libgimbal.py`, `sh4zam.py` |

## Finding what is wrong

- [Debugging with the emulator and its MCP](../template/.claude/skills/janus/reference/debugging.md): breakpoints,
  watchpoints, a worked session, gdb.
- [The log, the profiler and the crash screen](../README.md#the-log).
- [What the console answered](../README.md#the-console-probes): the probes run on a real Saturn.
- [When something is missing or fails](../template/.claude/skills/janus/reference/issues.md): how to write it down so that
  it gets fixed.

## Working on Janus itself

- [Building it from the repository, and its checks](../README.md#from-nothing-to-a-disc).
- [The tools](../../tools/README.md): satasset, satdisc, janus and the rest.
- [How this documentation is made](README.md).
