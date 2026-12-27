<!--
	Name:         layers.md
	Description:  Janus's libraries by layer (high, middle, low), when to use each, how a project takes one and where
	              its header is (#52)
	Version:      0.1.3
	Created:      17-12-2026
	Modified:     27-12-2026 (0.1.3: notice.h, #1095); 22-12-2026 (0.1.2: codec/video.h, #50); 21-12-2026 (0.1.1: texture_cache.h, #904); 17-12-2026
	Author:       Sebastian Toyos
-->

# The layers

Janus is a complete set of libraries for the Saturn; it needs none of Sega's. Each layer is built on the one below,
and a program may use several at once: libgame2d's frame can carry liblayer2d's shapes, and any layer can call
libjanus.

A library goes into the program by name: `janus add <name>` writes `LIBRARIES <name>` into `saturn_add_disc` in
`CMakeLists.txt`. libjanus (with gamemath) is always in. Headers are under `<Janus>/sh2eb-elf/include/`, `<Janus>`
being the folder `.mcp.json`'s command is in.

| layer | library | `LIBRARIES` | header | what it is for |
|---|---|---|---|---|
| high | libgame2d | `game2d` | `game2d/game2d.h` | a 2D game in plain calls: `initGame`, `clearBackground`, `drawRectangle`, `drawLine`, `drawTriangle`, `drawQuad`, `drawCircle`, `drawText`, `drawSprite*`, `drawTileMap`, `drawRotationMap`, `endFrame`; `isButtonDown/Pressed/Released`, actions; `loadSound`/`playSound`, `loadMusic`/`playMusic`; animations, cameras, tile maps, collisions, scenes, windows, loading screens |
| middle | liblayer2d | `layer2d` | `layer2d/*.h` | the 2D machinery: the VDP1 command list (`draw_list.h`: sprites, polygons, polylines, lines), sprite formats and VRAM (`sprite_vram.h`, `vram_pool.h`, `texture_cache.h` for textures loaded as they are drawn), scroll planes (`scroll_plane.h`), rotation planes (`rotation_plane.h`), VRAM banks and cycle patterns (`plane_banks.h`), fades, loading screens that move by themselves (`loading.h`), the screens for a missing cartridge, a disc that can't be read or a full backup memory (`notice.h`), windows, line effects, text |
| middle | libmic3d | `mic3d` | `mic3d/mic3d.h` | 3D: camera, meshes and models, lights, depth cueing, Gouraud shading, the VDP1 commands they become, work shared with the slave SH-2 |
| middle | gamemath | (in libjanus) | `janus/gamemath/*.h` | fixed point (`fix16`), vectors, matrices, quaternions, trig tables, colour conversions, on the SH-2's multiplier and divider |
| middle | libtask | `task` | `task/task_list.h` | a frame's list of tasks, each with its own memory, and a pool of work blocks; nothing is malloc'd |
| middle | libcodec | `codec` | `codec/qoa.h`, `codec/qoa_pool.h`, `codec/stream.h`, `codec/video.h`, `codec/video_play.h` | QOA-compressed sound, effects kept as QOA in memory, sound streamed from the disc, the Saturn's own video codec and a video played from the disc |
| middle | libnet | `net` | `net/net.h`, `net/net/rollback.h`, `net/sys/socket.h` | POSIX sockets, two consoles joined by the link cable, PPP over the NetLink's modem, and rollback for a game of two |
| middle | libmeter | `meter` | `meter/perf_meter.h` | where each frame's time goes and how much memory is used, over a running program |
| middle | libtga, libbcl, libfiber, libmenu | `tga`, `bcl`, `fiber`, `menu` | `tga/`, `bcl/bcl.h`, `menu.h`, ... | TGA images; LZ4 and LZSA2 decompression and loading compressed files; fibers; text menus on the debug console (from libyaul, kept) |
| low | libjanus | (always) | `janus.h` and `janus/**` | the system and every chip ([hardware.md](hardware.md)) |
| transition | libsgl | `sgl` | `sgl/sgl.h` | SGL's names over Janus's libraries, so a program written for SGL builds; [porting.md](porting.md) |

## Which one

- **A 2D game: libgame2d first.** Its header says, for every call, what it does, which chip it touches, what it
  costs and what happens past its limits. One that plays sounds also needs `saturn_add_sound_driver(<name>)` in
  `CMakeLists.txt` (it builds Janus's 68000 sound driver).
- **Go down to liblayer2d** for what libgame2d doesn't express: a sprite type, a plane mode, a colour calculation, a
  command list you lay out yourself. libgame2d's frame is a liblayer2d list, so the two mix in one frame.
- **3D: libmic3d** with gamemath; the 2D layers still give planes behind it.
- **Down to libjanus** for a chip's register a layer doesn't set, the CD block, saving (`save.h`), both SH-2s' jobs
  (`cpu/job.h`), memory zones, timing (`cpu/perf.h`).
- **Missing in a layer?** That is an issue even when the layer below has it ([issues.md](issues.md)).

## C and C++

The C library is picolibc (`<stdio.h>`, `<string.h>`, `<stdlib.h>`, `<math.h>`...); libjanus adds `malloc` and its
family (TLSF), `abort`, `assert` (to the crash screen) and stdio through the SCI. A `.cpp` source makes a C++ program,
with libstdc++. The libraries compute in gamemath's fixed point, not in `float`.

## Per-library digests

A digest of each library's header, one line a call: [libgame2d](api/game2d.md), [liblayer2d](api/layer2d.md),
[libmic3d](api/mic3d.md), [gamemath](api/gamemath.md), [libtask, libmeter and libcodec](api/task_meter_codec.md),
[libnet](api/net.md). The header itself is the
reference: the digest is for finding the call, the header for using it.
