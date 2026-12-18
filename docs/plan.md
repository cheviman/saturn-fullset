# The plan

The direction of the project, by stages. The work itself lives in the issues, by milestone; this
document is the map, and what comes later than the issues.

## Stages

**Now, ahead of every stage: the SDK's core** (Sebas, 24-11-2026: "quiero primero el sdk, los cimientos para
poder trabajar"), in the order stage 3 gives. The other stages, the emulator included, get work only where the
core needs it; anything else found on the way becomes an issue that waits.

1. **The debugging emulator** (milestone Emulator): native, LLE, with htmlsaturn as the reference,
   the MCP inside. It needs no hardware and unblocks everything else.
2. **The link to the real console** (milestone Hardware link): the USB serial cable to the rear port
   and a dev firmware for the SAROO.
3. **The SDK, Janus, on libyaul renamed** (milestone SDK): the middle layer, the high-level API
   (#46), the SGL face from the clean room, and the developer experience. Its core first, in this order
   (Sebas, 24-11-2026), and what turns up on the way becomes an issue that waits: #48 (libc and C++
   runtime), #37 (PAL and NTSC), #38 (text and fonts), #39 (memory zones and disc region), #40 (stable
   API), #13 (the 68k sound driver), #15 (2D middle layer), #34 (file system), #35 (save API).
4. **The manuals** (milestone Manuals), growing with each of the above.
5. **OutRunners on the Saturn** (milestone OutRunners), measured first, then ported.
6. **Recompilation** (saturn-recomp's milestone Recompilation, [`recomp.md`](https://github.com/cheviman/saturn-recomp/blob/main/docs/recomp.md)), static and both ways,
   closing the circle:
   - **into the Saturn, any2saturn** (#61, #62): a generic tool, so porting a game doesn't require decompiling
     it first; OutRunners is the special case, decompiled and ported by hand;
   - **out of the Saturn** (#53–#60): Saturn games to native executables. Its runtime is `emu/`, so
     it starts once the emulator runs games (#8), and the first thing is to measure whether the code
     each game runs can be mapped (#54), before a translator is written.
7. **Engines on top of the SDK** (below).
8. **Godot?** (below).
9. **Our own board** (last): the Wi-Fi cartridge, NetLink modem emulation, the link cable adapter.
   The board comes last, the cartridge doesn't: it is specified first and emulated (#51), so the
   SDK and the games use it from the start, and the board later implements the same specification
   with the emulator as its reference.

## Engines on top of the SDK

The high-level API (#46) is a game engine's runtime. Once it exists, existing editors can target the
Saturn through it. **Godot is the example**:

- **Godot is the editor, our SDK is the engine.** Godot's own runtime doesn't fit: tens of MB of
  executable, about 100 MB of RAM for an empty project, float everywhere (the SH-2 has no FPU), a
  GPU renderer with shaders, and GDScript as a dynamic VM. The Saturn has 2 MB of work RAM and
  1.5 MB of VRAM.
- **From the project, not the executable.** The exporter reads the project's files (`.tscn` scenes
  and `.gd` scripts, both text, and the original assets), never Godot's exported binary or `.pck`,
  which are already processed for a PC.
- **A subset of nodes with an equivalent:** `Sprite2D` and `AnimatedSprite2D` → VDP1 sprites,
  `TileMap` → VDP2 planes, `Camera2D` → scroll, `Label` → text, `AudioStreamPlayer` → SCSP, simple
  `CollisionShape2D` → our fixed-point collision; in 3D, low-poly `MeshInstance3D` (triangles become
  quads) with Gouraud light. Anything else is rejected with a clear error.
- **Scripts:** a restricted, statically typed GDScript subset translated to C (no floats: fixed
  point; no allocations per frame), or the logic written in C against our API. gdtoolkit (Python)
  already has a GDScript parser.
- **An editor plugin** (an addon, not a GDExtension nor an engine module): it registers "Sega
  Saturn" as an export platform (`EditorExportPlatformExtension`, to confirm against the Godot
  version used), shows the machine's budgets in the editor (VRAM, sprites, polygons, VDP2 layers),
  warns about unsupported nodes and runs the game in our emulator. The heavy work (converting
  assets, translating scripts, building, making the disc) is done by the SDK's command-line tools;
  the plugin only calls them.
- **The model to study: GB Studio**, open source, which does exactly this for the Game Boy (an
  editor compiling to a C engine on GBDK).
- **No precedent found** (16-11-2026): no Godot exporter for any retro console and no GDScript to C
  translator. The Godot forum reached the same conclusion: Godot as editor, not engine.
- **First experiment, once #46 exists:** read a `.tscn` with a `Sprite2D` and a `TileMap`, generate
  the C for our API and see it in the emulator.

The same road is open to other editors (Tiled for maps, LDtk, Blender for models) through the same
command-line tools.
