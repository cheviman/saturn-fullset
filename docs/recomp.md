# Recompilation

Static recompilation, both ways. The work is in the issues of the **Recompilation** milestone; this
document is the idea and the frame.

- **Into the Saturn:** a game from another machine reaches the Saturn **without being decompiled
  first**: any2saturn recompiles its binary to C for the SH-2, and decompiling it becomes optional (#61,
  #62).
- **Out of the Saturn:** Saturn games turned into native executables for Windows, Linux and macOS by a
  pseudo-automatic recompiler, for fast ports (#53–#60, #528–#530).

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
  into VDP1/VDP2/SCSP by hardware. For the video, a recompiled game and a decompiled one write the
  same board registers, so they share it. The sound reaches it as events, never as the chips'
  registers: a decompiled game calls it, a recompiled one goes through a decoder of its chips'
  registers ("Sound: a layer of events, never the chips", below).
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

## Out of the Saturn: a pseudo-automatic recompiler

**For fast ports** (Sebas, 07-12-2026; `decisions.md`). The tool translates a game and ports what it can
alone; what it can't is done per game, by measurement, and the per-game work a port took (its lines, its
time) is what "fast" is measured by. The model is ctrnative's for the 3DS (`research.md`): the code
translated ahead of time, a native runtime, the graphics library recognized and replaced natively, and
what is still emulated counted.

Until 07-12-2026 the port was to run on `emu/`'s machine with only the SH-2 translated (#55, closed). It
doesn't: the port has its own runtime, and chevoz is one of the references it can be measured against.

## The difference with the 3DS and the N64

On the N64 almost every game runs on libultra and sends the RSP display lists; on the 3DS every game talks
to a kernel and its services through IPC. Rewriting that layer natively (ultramodern, ctrnative's kernel)
was enough for most games.

**The Saturn has no common OS.** SGL and SBL exist, but many games talk to the hardware directly, and the
two SH-2s wait on each other. So the automatic part goes as far as two things reach: **SGL replaced**
(#59), which covers the games that link it, and **the runtime answering the hardware** the game still
touches (#528). The rest is the per-game layer, found by the counters and written by the skill's method.

## The layers

| ctrnative / N64Recomp | what it does | here | issue |
|---|---|---|---|
| 3dsrecomp / N64Recomp | CPU → C | SH-2 → C of the translator's own | #56 |
| ctrnative's kernel and services / ultramodern | native OS | the native runtime: memory, both SH-2s, the hardware answered | #528 |
| ctrnative's 28 natives / RT64 | the graphics library natively | SGL recognized and replaced | #59 |
| picanative / RT64 | GPU commands → GPU | VDP1 commands + VDP2 → GPU | #58 |
| `PN_REG_STATS`, `ab_natives.py`, `CTRN_NO_NATIVES` | measure what is still emulated | the recompiler's MCP: counters, A/B, switches | #529 |
| ctrnative's plan / per-game overrides | per game | the porting skill and the per-game layer | #530, #60 |
| the menu | the shell | the user's discs translated in the background | #57 |

## The rules

- **What isn't native is counted, never hidden.** The runtime counts the code that falls back to its
  interpreter and the hardware writes the game's own code makes, by register and by caller. A game is done
  when, along its scenarios, nothing of the game's own is left.
- **The reference is the user's choice, and it is named.** chevoz through its MCP, the console (a SAROO
  disc and a capture), or none (the port is played). A port compared only with its own earlier frames
  keeps its bugs: every stored reference says what produced it.
- **chevoz is a separate program**, never linked into the port. Its interpreter is still the reference of
  every translator test (#56).
- **Base layer and per-game layer.** The base layer (runtime, translator, SGL replacement, render, menus)
  never names a game. The per-game layer (the code map, overrides, widescreen, 60 fps) never corrects the
  base layer: if a game needs the runtime to do something else, that is the runtime's issue.
- **Per game, data first:** the code map, the signatures found, the scenarios. An override is code only
  where data can't say it, with the counter that asked for it.
- **The improvements are options, off by default:** without them the port looks and runs as the console.

## No game in the repository

The translator runs on the user's own disc image, on the user's machine, and the BIOS is the user's. The
repository holds the tools, the runtime and the per-game configuration (the code map, signatures,
overrides), **never the generated C, the game's code or its data**: they are someone else's work.

The recompilation side reads disassembly of commercial games, and some of it is Sega's. **A session
working on the recompiler never writes in `sdk/` or `spec/`** (`cleanroom.md`).

## What can rule it out: which code exists

A ROM holds all its code. A Saturn game brings it from the CD in pieces and overwrites it live (the
SF Alpha and Sonic 3D cases are in #54). The translator needs, per game, the map of which code lives
where and when; what it misses runs through the runtime's fallback interpreter and is counted. **Not
measured yet**: #54 measures it before the translator is rewritten.

## Video: what is generic and what is per game

- The VDP1 receives **2D quads already projected**: the projection is done by the SH-2 or the SCU
  DSP. Higher resolution is generic (the same quads at 2× or 4×); widescreen and 60 fps are per
  game, because the clipping and the projection live in the game's code.
- **Except in games that link SGL.** SGL is to the Saturn what the microcode is to the N64: the game
  hands it 3D geometry and matrices. Recognized and replaced by the clean SGL (#18, #59), the runtime
  sees the 3D before the projection, and those improvements become generic for every SGL game. How
  many games link it: not measured.

## Sound: a layer of events, never the chips

The rule for every game, decompiled or recompiled (Sebas, 10-12-2026; [`decisions.md`](decisions.md), "Sound in a
decompiled or recompiled game"):

- **Events, not registers.** The game's sound reaches the platform as events: a voice, note and bend, level, pan,
  patch, sample, modulation, key on and key off, each with its tick. The tempo is the layer's tick, not a source
  chip's timer. Patches and samples are assets.
- **Two ways in, one layer.** A decompiled game calls the layer from its sound program; a recompiled one is not
  changed, and a decoder of its source chips' registers gives the same events. Both share the back-ends.
- **The chips' emulation is only a back-end**: the one that lowers the events back to registers, so the comparison
  with the reference stays identical. A sound that is still the game writing registers to an emulated chip is a
  pseudo-emulation, counted as what isn't native ("The rules", above).
- **On the Saturn the back-end is the SCSP's**: the source's PCM voices become SCSP slots, and its FM becomes the
  SCSP's FM or samples, decided per game by measurement (voices at once, sound RAM). The CD is not the music's
  when the game reads from it while it plays.

## Open

- How the two SH-2s are scheduled with no cycle count while their handshakes still hold (#528).
- Sound: the 68000 driver translated, or the SCSP and its 68000 emulated (#528).
- The BIOS calls answered without running the BIOS (#528).
- The compiler the user's machine needs (#57).
- Whether an SGL signature may enter the repository (#59, `cleanroom.md`).

## License

`recomp/` is **GPL v2 or later** today, like `emu/`: sh2c's blocks call chevoz's own handlers. Once #56
emits C of its own, nothing of chevoz is in the port, and the license is Sebas's call.

## What exists

- **Recompilers:** callumjenkins/saturn-recomp, tmcleroy/satrecomp, sonsegajp/SaturnRecomp
  (`research.md`), read for #53: what is taken and what isn't is in `decisions.md`.
- **Ours:** `recomp/`'s sh2c (#56), whose blocks call `emu/`'s own instruction handlers until #56 rewrites it.
- **ctrnative** (3DS): the model of this recompiler (`research.md`).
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
