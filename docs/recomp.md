# Recompilation

Static recompilation, both ways. The work is in the issues of the **Recompilation** milestone; this
document is the idea and the frame.

- **Into the Saturn:** a game from another machine reaches the Saturn **without being decompiled
  first**: any2saturn recompiles its binary to C for the SH-2, and decompiling it becomes optional (#61,
  #62).
- **Out of the Saturn:** Saturn games turned into native executables for Windows, Linux and macOS,
  with the architecture of N64Recomp (#53–#60).

The idea was first written down in htmlsaturn (`saturn-recomp/`, 22-10-2026) and moved here
(17-11-2026), when it joined the circle.

## Into the Saturn: any2saturn

Decompilation is not a prerequisite for porting. The decompilation kit (`arcade-decomp`) already
recompiles: `recompile.py` turns a V70 program into raw C, one C function per game function, and
the decompiler grew from it. That C, built with `sh-elf-gcc`, is the game on the Saturn.

```
source CPU ──frontend──► IR / C ──passes for the Saturn──► C for sh-elf-gcc ──► disc image
(V60, Z80, 68000…)                (endianness, memory, I/O, time)              (checked in emu/)
```

- **The tool is generic and names no game.** Frontends per source CPU come from the kit; the passes
  that look at the Saturn (endianness, memory map, I/O, time) are the same for every game; per game
  there is only data (entry points, code map, memory map).
- **One layer per source board, behind one interface** (#62): it turns the board's video and sound
  into VDP1/VDP2/SCSP by hardware. A recompiled game and a decompiled one write the same board
  registers, so they share it.
- **OutRunners is the special case:** decompiled and ported by hand. For this road it is a control:
  the same game through both roads must give the same game state.
- **What kills the "any":** sources from the triangle era (N64, PS1): quads, no z-buffer, 2 MB of
  RAM. What is hard but bounded, for 2D arcade sources: graphics memory, sound without the FM chip,
  and speed, which is measured before anything is written (does the game's logic fit the SH-2's
  frame?).
- **The trap of our own emulator as the bench:** a port that breaks something `emu/` doesn't model
  (the VDP2's VRAM cycle patterns, for example) works in `emu/` and fails on the console. What isn't
  modeled is a rule the tool checks, and the last check is the real console.

The first notes of this direction are htmlsaturn's `saturn-recomp/ANY2SATURN.md` (22-10-2026).

## Out of the Saturn

## The difference with the N64

On the N64 the base layer is generic because almost every game runs on the same operating system
(libultra) and sends the RSP **display lists with 3D geometry**. Rewriting the OS natively
(ultramodern) and drawing the lists on the GPU (RT64) was enough.

**The Saturn has no common OS.** SGL and SBL exist, but many games talk to the hardware directly. So
**the base layer has to be the circuit itself**, and that is `emu/`: the piece the N64 had to write
from scratch already exists here, ported from htmlsaturn and checked against it.

## The layers

| N64Recomp | what it does | here | where it comes from |
|---|---|---|---|
| N64Recomp | MIPS → C | SH-2 → C, with cycles per block | the existing recompilers (#53), the decompilation kit's IR; #56 |
| ultramodern + librecomp | native OS, overlays, function pointers | **the circuit**: `emu/` with the SH-2 behind an interface | `emu/`; #55 |
| RT64 | display lists → Vulkan/D3D12 | VDP1 commands + VDP2 → GPU | new; the software render is its oracle; #58 |
| audio | | SCSP + 68000 emulated, as in `emu/` | `emu/` |
| menus | | the same: nothing Saturn about them | new; #57 |
| Zelda64Recomp, etc. | per game | per game | #60 |

## The rules, from the project's

- **The emulator is the reference.** It plays the role MAME played for SegaSonic: a recompiled game
  is checked frame by frame (state, image, sound) against `emu/`, and `emu/` against htmlsaturn and
  the hardware. A recompiled game that "works" but gives another hash is different behavior.
- **Translated code takes as long as the SH-2 does.** Cycles per block, from the manual's table.
  Native code without a cycle count breaks the handshakes.
- **Only the SH-2 is translated.** Everything else stays the emulated circuit (LLE). Our models, not
  another emulator's: going back to Yabause, Mednafen or Ymir means getting back the bugs htmlsaturn
  already removed.
- **The fallback interpreter is `emu/`'s SH-2**, the same semantics as the translator: otherwise the
  differences between two models mix with the translator's bugs and can't be told apart.
- **Base layer and per-game layer.** The base layer (runtime, translator, GPU render, menus) never
  names a game. The per-game layer (widescreen, 60 fps, mods, the code map) never corrects the base
  layer: if a game needs the runtime to do something else, the runtime is wrong and the circuit is
  fixed.
- **The render is decoupled.** The GPU, the menus, interpolation and widescreen only compose the
  output and never move the emulation.

## No game in the repository

The translator runs on the user's own disc image, and the BIOS is the user's. The repository holds
the tools, the runtime and the per-game configuration (symbols, the code map, patches), **never the
generated C, the game's code or its data**: they are someone else's work.

The recompilation side reads disassembly of commercial games, and some of it is Sega's. **A session
working on the recompiler never writes in `sdk/` or `spec/`** (`cleanroom.md`).

## What can rule it out: which code exists

A ROM holds all its code. A Saturn game brings it from the CD in pieces and overwrites it live (the
SF Alpha and Sonic 3D cases are in #54). A recompiler needs, per game, the map of which code lives
where and when, and an interpreter for what isn't in it. **Not measured yet**: #54 measures it
before the translator is written.

## Video: what is generic and what is per game

- The VDP1 receives **2D quads already projected**: the projection is done by the SH-2 or the SCU
  DSP. Higher resolution is generic (the same quads at 2× or 4×); widescreen and 60 fps are per
  game, because the clipping and the projection live in the game's code.
- **Except in games that link SGL.** SGL is to the Saturn what the microcode is to the N64: the game
  hands it 3D geometry and matrices. Recognized and replaced by the clean SGL (#18, #59), the runtime
  sees the 3D before the projection, and those improvements become generic for every SGL game. How
  many games link it: not measured.

## License

`recomp/` will be **GPL v2 or later**, like `emu/`: the runtime is `emu/`'s core, which carries the
lineage of EstyJS, Yabause and Mednafen.

## What exists

- **Recompilers:** callumjenkins/saturn-recomp, tmcleroy/satrecomp, sonsegajp/SaturnRecomp
  (`research.md`), read for #53: what is taken and what isn't is in `decisions.md`.
- **Ours:** `recomp/`'s sh2c (#56), whose blocks call `emu/`'s own instruction handlers.
- **Ports by recompilation in progress:** DoDonPachi, Deep Fear, Virtual Hydlide (`research.md`);
  Sonic 3D by Mr. Matt (07-2026, early, no build); Panzer Dragoon Saga by yaz0r (playable up to the
  Arachnoth; no major update in about six months, as of early 2026).
- No general recompilation tool for the Saturn (a comment from 01-2026: there are for the 360, N64,
  GameCube and Wii; the Saturn, Dreamcast and Xbox are missing).

Sources:
- N64Recomp: https://github.com/N64Recomp/N64Recomp — N64ModernRuntime: https://github.com/N64Recomp/N64ModernRuntime
- Sonic 3D: https://www.generationamiga.com/2026/07/15/sonic-3d-saturn-recompilation-brings-sega-classic-to-pc/
- Panzer Dragoon Saga: https://lastminutecontinue.com/news/the-holy-grail-of-saturn-rpgs-is-getting-a-fan-made-pc-port/
- Sonic Retro thread: https://forums.sonicretro.org/goto/post?id=1110366
