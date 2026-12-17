<!--
	Name:         issues.md
	Description:  What to do when a function, a library, a tool or an emulator feature is missing or fails: the issue
	              draft, its form, the MCP's propose_issue, and the workaround that names it (#52)
	Version:      0.1.0
	Created:      17-12-2026
	Modified:     17-12-2026
	Author:       Sebastian Toyos
-->

# When something is missing, it becomes an issue

Janus means to give a program everything it needs. A gap found while working is information the SDK needs, so it is
written down, not hidden under a private workaround.

## First, is it really missing?

Before calling something missing, look where it would be:

1. The header of the layer you are in (`<Janus>/sh2eb-elf/include/game2d/game2d.h` for libgame2d, `layer2d/` for
   liblayer2d, `janus/` for libjanus...), searched by what it does, not only by the name you expected (the
   chip's own word for it too: the VDP1's commands draw sprites, polygons, polylines and lines, VDP1 User's
   Manual ST-013-R3 7.6 to 7.8, pp. 124-128, as liblayer2d's `sprite_command.h` cites it).
2. The layer below it ([layers.md](layers.md)): what libgame2d lacks may be one call in liblayer2d, and what
   liblayer2d lacks may be a libjanus register setter.
3. The C library (picolibc: `<stdio.h>`, `<string.h>`, `<stdlib.h>`, `<math.h>`).

If the layer below has it, using it is fine **and** the gap in the higher layer is still an issue when a program of
that layer would reasonably expect it (libgame2d is meant to be enough for a 2D game on its own).

## The draft

An issue draft has these parts, each specific enough that someone who never saw this project can act on it:

```markdown
# <library or tool>: <what is missing, one line>

Milestone: SDK | Emulator | Tools

## What was needed
What the program had to do, and the call or feature that would do it (its signature, as the library's other
calls are written: same naming, same types, same units). What exists instead and why it falls short.

## Where it came up
The file and line in this project, and the task (a port, a sample, a feature).

## Done when
An observable result: "<function> exists in <header> with its doc (what it does, which chip it touches, its cost,
what happens past its limits), and a test draws/does <X>, checked against <reference>". Not "it works".

## Workaround meanwhile
What the project does until then, or "none: the work waits".
```

**How to write it:**

- **With the emulator's MCP** (preferred when the emulator has evidence to add): the `propose_issue` tool, with
  `title` (the draft's first line), `milestone`, `needed` ("What was needed", with the workaround's line at its
  end), `where` ("Where it came up") and `done_when` ("Done when"); `dump` adds memory ranges (`[{"address": "060a1230",
  "length": 48}]`). It writes a folder under `proposals/` in the project with `body.md`, both SH-2s' registers and
  last PCs and a screenshot. Never pass `file: true` unless the user asks: filing is theirs.
- **Without it** (nothing loaded, or a build-time gap): write the draft as `proposals/<short-name>.md` in the
  project, in the form above.

Then tell the user: the draft's path and its title. Don't file it on GitHub or anywhere else yourself.

## A failure is not a gap

When a Janus function exists but does the wrong thing, the issue comes after the cause is known: debug it with the
emulator ([debugging.md](debugging.md)) until a breakpoint, a watchpoint or a memory read shows what goes wrong, and
put that evidence in the draft (the MCP's `propose_issue` attaches it). A guess about the cause is said as a guess.

## The workaround

Only if the work must go on, and only after the draft exists:

```c
//? proposals/<draft>.md: <library> has no <function>; <what this code does instead, with which call>.
```

The comment is at the workaround, names the draft, and says what the workaround does. It uses the SDK's own lower
layer, never a copy of SDK code or a hand-rolled register write the SDK already wraps.
