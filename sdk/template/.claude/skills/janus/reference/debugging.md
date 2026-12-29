<!--
	Name:         debugging.md
	Description:  Debugging a Janus program: the emulator's MCP tools, finding addresses with the toolchain, a worked
	              session with a watchpoint and a breakpoint, sound RAM that changes by itself, gdb, the crash screen
	              and the log (#52)
	Version:      0.1.2
	Created:      17-12-2026
	Modified:     27-12-2026 (0.1.2: when to ask the console, #900); 22-12-2026 (0.1.1: sound RAM written by the DSP, #973);
	              17-12-2026
	Author:       Sebastian Toyos
-->

# Debugging with the emulator

The emulator is LLE: it runs the console's chips, BIOS included, so what a program does in it is what it does on
the console as far as the emulator is right. When it and the console disagree, the console wins, and that is an
emulator issue ([issues.md](issues.md)).

## The MCP tools (`.mcp.json`: `janus run --mcp`, server `saturn`)

The server starts with the BIOS of `emulator.ini` and an empty machine. Addresses are hex strings, SH-2 addresses
(`06000000` is high work RAM; a cached address and its cache-through twin `2xxxxxxx` are the same breakpoint).

| tool | what |
|---|---|
| `load` | power on with a disc, paused before frame 0. `disc`: a `.cue` (absolute path: `<project>/build/saturn-debug/<name>.cue`), or the `.elf` just built. `cart` picks a cartridge |
| `run` | run `frames` frames (60 a second on NTSC) and pause; stops early at a breakpoint or watchpoint and says so in `stop`. `hashes: true` gives each frame's picture hash |
| `step` | `what`: `frame`, `line` (the next display line, H-Blank-IN: not a source line), or one instruction of `master`, `slave`, `m68k` or `scu-dsp` |
| `step_back` | back one frame or one instruction (from the history of states) |
| `resume`, `pause`, `status` | run freely, stop between frames, where it is (frame, fault, last stop) |
| `add_breakpoint` | `cpu` (`master`, `slave`, `m68k`, `scu-dsp`) and `address`: stop **before** that instruction |
| `add_watchpoint` | `address`, `length`, `access` (`write`, `read`, `access`), `cpu` (`master`, `slave`, `both`): stop **after** the instruction whose access touches the range; the stop gives the access's address, size and value |
| `remove_point`, `list_points` | by id; the hits of each |
| `registers`, `write_register` | R0-R15, PC, PR, GBR, VBR, SR, MACH, MACL of `master`/`slave`/`both`; also `m68k` and `scu-dsp` |
| `read_memory`, `write_memory`, `memory_map` | bytes in hex, big-endian as the Saturn stores them; up to 65536 a read; the map lists the regions |
| `input` | a controller on `port` 1 or 2 (`kind` pad, wheel, mouse...; `pressed`: `["right", "a"]`), now or from a `frame` |
| `screenshot` | the frame as the console outputs it (PNG; `file` also writes it, a new `.png` path) |
| `save_state`, `load_state`, `history` | whole-machine states (a new `.state` file) |
| `propose_issue` | write an issue draft with the machine's evidence ([issues.md](issues.md)) |

A write (`write_memory`, `write_register`, `input` now) changes the run: a reproduction is done without them, or
says it used them.

## When to ask the console

The emulator answers first: it repeats a run, goes back, stops anything and reads every register. A real console, over
its serial port, is for what only it can say:

- something looks, sounds or times differently there, or the program doesn't run there at all;
- a load time or a frame time that will be quoted;
- an emulator issue, which needs the console's own answer.

It needs a program with the PC link open (`pc_link_open()`, `<kernel/link/pc_link.h>`), a cable and its port, so ask the
user before the first time: it is their machine, and a write or a stop shows on its screen. The server goes in
`.mcp.json` beside `saturn`, with the same command:

```
"saturn-console": { "command": "<Janus>/bin/janus", "args": ["run", "--mcp", "--port", "COM3", "--speed", "52488"] }
```

The tools have the same names and answers, so the same question goes to both and the difference is the finding. What a
console can't do answers an error that says why. Stopping the program (`pause`, `add_breakpoint`, `registers`, `step`)
needs gdb's stub started by it (`pc_link_gdb_start()`). Registers of the chips aren't read: a read changes some, and the
answer names which. The files you name (`load`, `elf`, `screenshot`'s `file`, a new `.bin`) have to be inside the project's
folder. `screenshot` gives the VDP1's frame buffer as bytes and not the picture: ask the user what the
television shows. `read_memory` goes at 5 KB a second.

## Addresses come from the toolchain

The tools of `<Janus>/bin` read the ELF of the build that made the disc (`build/saturn-debug/<name>.elf` for the
`saturn-debug` preset). The disc and the ELF must come from the same build: rebuild, then `load` again. Run them
from the project's folder, where `main.c:42` and `build/...` resolve.

```
sh2eb-elf-gdb -batch -ex "info line main.c:42" build/saturn-debug/<name>.elf        # a line's first address
sh2eb-elf-gdb -batch -ex "info address <function>" build/saturn-debug/<name>.elf    # a function's
sh2eb-elf-nm build/saturn-debug/<name>.elf                                          # every symbol: _main, _<var>
sh2eb-elf-gdb -batch -ex "ptype <var>" build/saturn-debug/<name>.elf                # a variable's layout
sh2eb-elf-addr2line -f -i -e build/saturn-debug/<name>.elf <address>               # an address's function and line
sh2eb-elf-objdump -d -l --start-address=0x... --stop-address=0x... <elf>          # the code around a stop
```

- A C symbol has a leading underscore in the ELF (`_main`). A `static` variable is there too (`b`/`d` in nm).
- gdb may say a variable is "optimized out" at `-Og` while nm still gives its address: read it with `read_memory`
  at nm's address, with `ptype`'s layout. SH-2 data is big-endian; a struct's members are at their C offsets with
  their alignment.
- The program is linked with LTO: a small `static` function may be inlined, and then it has no address of its own.
  `info line` on its line still gives where the code went; `addr2line -i` lists the inlined frames.

## A session: who writes a variable that goes wrong

The symptom: a variable (here `lives`) takes a value no code you read should give it.

1. Build `saturn-debug`; `sh2eb-elf-nm` gives `_lives`' address, say `060A1230`, and `ptype` its size (4).
2. `load` the `.cue`. `run` 850 frames: the program leaves the BIOS near frame 855, and a watchpoint set now
   doesn't catch the BIOS clearing RAM.
3. `add_watchpoint` `{"address": "060a1230", "length": 4, "access": "write"}`, then `run` 600 frames: it
   stops at the first write, however early. Each stop is one write: `stop` has the PC, the access's address, size and the value written.
4. The store is the instruction **before** the stop's PC (a watchpoint stops after the access; SH-2 instructions are
   2 bytes): `sh2eb-elf-addr2line -f -e <elf> <PC - 2>` gives its function and line. `objdump -d -l` around the PC
   shows the store and which registers held the address and the value.
5. The legitimate writes go by (`run` again); the wrong one is the one whose line, size or value shouldn't be
   writing there.
6. Confirm with a **breakpoint** at that line (`info line file.c:N` → `add_breakpoint`), run to it, and read the
   registers and the memory there: the values the line computes with, and the memory before and after (`step`
   with `what: master` past the store and `read_memory` again).
7. Fix, rebuild, `load` again and show the variable stays right: the same watchpoint now only hits the legitimate
   writes, and a `screenshot` shows the right value on screen.

Say what each step showed (the frame, the PC, the registers, the bytes); a cause without that evidence is a guess.

## Samples right at first, then noise: sound RAM the DSP writes

The symptom: samples and sequences are right in the first 192 KB of sound RAM, and what is loaded from `0x30000` to
`0x3FFFF` turns into noise or silence. It starts only once sound RAM is full enough to reach there (the menus sound
right and the game doesn't), so it looks like a fault of the disc's reads or of the program's own cache. The writer is
neither CPU: it is the effects program the BIOS left in the SCSP's DSP ([hardware.md](hardware.md)). A watchpoint
watches the two SH-2s, so it never stops on it.

1. Compare the block with what was loaded: `read_memory` at `25A00000` plus its address in sound RAM, against the file.
   Wrong bytes that start at `25A30000` exactly, or end at `25A3FFFF`, are the DSP's ring buffer.
2. `read_memory` of `25A30000` twice with a `run` of 60 frames between: it changes with nobody loading anything there.
3. `read_memory` of `25B00800`, 1024 bytes, is the DSP's program (ST-077-R2 p. 32): all zeros when it is stopped.
4. The fix: `scsp_init` (or `scsp_sound_init`, with Janus's driver) before anything goes into sound RAM, or
   `scsp_dsp_stop` right after an SNDOFF of the program's own.

## Other tools

- **gdb**: `janus run --preset saturn-debug --gdb 2345` holds the disc before its first frame; then
  `sh2eb-elf-gdb -ex "target remote 127.0.0.1:2345" build/saturn-debug/<name>.elf` (break by name or line,
  `continue`, `print`). Use the MCP or gdb on a disc, not both at once.
- **The crash screen**: an exception, a failed `assert` or `abort()` on either SH-2 stops the program on a screen
  with the failure, the CPU, its registers and the function and line of each caller (in a Debug build, which
  carries the symbols). A CPU address error is taken one or two instructions after the access, so its first line
  may say `near`. **A NULL pointer doesn't fault**: address 0 is the BIOS ROM; GCC turns a dereference it sees into
  `abort()` at -O2.
- **The log**: `log_error`, `log_warn`, `log_info`, `log_debug`, `log_trace` (`<sys/log.h>`, in `<janus.h>`) go out
  through the SCI of the CPU that calls them; the threshold is the build's (`debug` in Debug, `warn` otherwise,
  `saturn_add_disc(... LOG_LEVEL info)`). A call never waits.
- **On screen**: `dbgio` (libjanus's debug text on VDP2) or libgame2d's `drawText` for a value you want to watch
  frame by frame; the MCP's `screenshot` reads it.
- **Frame time**: libmeter (`LIBRARIES meter`, `perf_meter_init`, `perf_meter_update`), `vdp1_sync_time_get` (`janus/vdp1.h`) for the VDP1 alone without libmeter, and `cpu/perf.h`
  (`cpu_perf_start`, `cpu_perf_stop`, `cpu_perf_us_get`) on either CPU.
