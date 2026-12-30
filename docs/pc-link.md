# The PC link: a console and a PC on the serial line, version 1

- **Name:** pc-link.md
- **Description:** what a PC sends to a program on the Saturn that runs Janus's server, what the server answers, and
  what each does when something is lost (#1076, #28).
- **Version:** 0.6.0
- **Created:** 27-12-2026. **Modified:** 29-12-2026
- **Author:** Sebastian Toyos

The server is Janus's `pc_link.h`; a program links it and calls it from its loop. The PC's side is anything that speaks
this: ssshell and every other program over libssusb with its `serial` driver, and `janus reload` for a running
program's assets and its log. Where one of them and this document disagree, this document is right.

Commands 01H, 02H and 06H are those of antime's USB cartridge as libssusb (MIT) sends them: its `drivers/cart_commands.c`
is where the order of the bytes and the check were read. That file is Israel Jacquez's and, in part,
Anders Montonen's (antime), BSD 2-clause. No code of theirs is here. 40H to 45H are ours.

**Nothing here has run on a console**: the emulator's serial port has no noise, and its rate is exactly the SCI's. Which
SH-2's SCI reaches the console's rear connector, and the cable, are #1's and #92's.

Page numbers are the SH7604 hardware manual's.

## 1. The line

Asynchronous, 8 bits, no parity, 1 stop bit, no flow control. The SCI's rate is the CPU's clock over 128 x 4^n x (N + 1)
(13.2.8, p. 349), so the rates it has are few and none is a PC's usual one:

| N + 1 (n = 0) | 320 dots, NTSC (26.8741 MHz) | 352 dots, NTSC (28.6364 MHz) |
|---|---|---|
| 1 | 209,953 | 223,721 |
| 2 | 104,976 | 111,860 |
| 3 | 69,984 | 74,573 |
| 4 | 52,488 | 55,930 |
| 8 | 26,244 | 27,965 |
| 22, 23 | 9,543 (22) | 9,726 (23) |

A receiver of 16 clocks a bit reads a character of 10 bits right while the two sides' clocks differ by less than
(46.875% - margin) / 9.5 (equation 1, p. 382). The manual asks for a margin of 20% to 30%, and 20% leaves 2.82%:
`pc_link_open()` refuses a rate further than that from one it has. 115,200 is 8.9% off at 320 dots and 2.9% at 352, and
57,600 the same, so neither is taken; 9,600 is, at 0.6% and 1.3%. A USB adapter divides a clock of its own, and opens a
port at any of the table's rates: `pc_link_rate_get()` says which one the console has, and the PC opens at that
(`SSUSB_SERIAL_SPEED=52488`). In PAL and in each width the clock is another: a program that changes the resolution
closes the server before and opens it again after.

What the program's side keeps up with, on the native emulator (saturn-chevoz f3ef7547, `sdk/tests/pc_link_disc.py
--rates`: 16 KB up and 16 KB down; `ok` is both right):

| How it receives | N + 1 = 4 and 8 | 3 (69,985 or 74,574) | 2 (104,976 or 111,860) | 1 (209,953 or 223,721) |
|---|---|---|---|---|
| by interrupt, in a program that draws nothing | ok | ok | not taken | not taken |
| by polling (`PC_LINK_RECEIVE_POLL`) | ok | ok | ok | ok |
| by DMA (`PC_LINK_RECEIVE_DMA`), in a program that draws each frame | ok | ok | ok | ok |

**By interrupt `pc_link_open()` takes no rate faster than N + 1 = 3** (`PC_LINK_ERROR_RATE`, with a `log_error()`). A
character waits in one register, so the server has one character's time, 10 bits, to take its interrupt and read it:
95 us at the second rate and 143 us at the third. V-blank-in's handler runs at level 15, the highest the SCI's can
have, so it is not preempted, and what is under way when a character comes is what delays it (measured by tracing
chevoz f3ef7547, 29-12-2026, with `tests/pc_link_guest` with and without bytes added to its code, before and after
#1081):

- **V-blank-in's handler**: up to 2,550 to 2,900 cycles in that program, which draws nothing, and 3,465 to 3,502 in
  `samples/pc_link`; a character at 104,976 is 2,560. Where the code falls changes it, so one binary lost every upload
  and another none. Every late character came while it ran.
- **The receive handler** itself: 68 to 192 cycles (median) from its acceptance to the read of RDR, 375 at most, with
  no fetch miss to speak of in the program that draws nothing and 0.6 a character in the sample.
- **The program's loop**, which here masks no stretch of its own, and V-blank-out's handler and the others, which are
  at lower levels, delayed none.

So 104,976 is not offered by interrupt, and no layout of a program's code makes it safe. At the third rate
V-blank-in's 3,502 cycles leave less than 340 of margin, and a program's own V-blank-in handlers, what the DMA queue
sends in the V blank (5,057 cycles in the one that uploads dbgio's font, #1233), or an interrupt mask held for longer
than a character, lose characters there: then ask for the fourth, 52,488 or 55,930. By polling the server masks every
interrupt from a command's first character to its answer: the program stands still, its V blanks too, for as long as
the transfer lasts, which is right for a program that only waits for the PC. `//?` The console's rates are its own to
say: a real access costs what the emulator says only as far as it was measured.

Even at 52,488 a program can lose one: `tests/pc_link_guest` with a `log_error()` and a `printf()` each frame and its slave
writing to work RAM without a pause loses a character about once in 40 KB, with V-blank-in's handler out of the cache, and
none in 320 KB without the two lines. So what the PC sends is sent again when the status is 1 or 2, as `janus reload` does,
up to four times, and a command that has no status (01H, 40H, 41H, 43H) is asked for again when no answer comes.

**By DMA** (`PC_LINK_RECEIVE_DMA`, with `pc_link_config_t`'s `ring`) the SCI's receive request goes to the master's DMAC
(SH7604 hardware manual, 9.3.2 and table 9.6, pp. 247-249) and no interrupt of the SCI is accepted, so no handler and no
mask of the program's delays a character.

- **Channel 1** (`PC_LINK_DMAC_CHANNEL`). Channel 0 is Janus's own transfers', libmic3d's and libsgl's, and each waits
  for its channel to end. Channel 1 is `cd_read`'s copy, which the CPU makes meanwhile. A channel with a transfer under
  way is refused (`PC_LINK_ERROR_DMAC`), and one another sets while the server is open closes it. The slave has its own
  DMAC and its own SCI.
- **The ring** goes back to its start when `pc_link_poll()` has taken all past its half (the DMAC has no mode that goes
  round by itself), and is read past the cache. It wants twice what comes between two polls: 4 KB for a poll a frame.
- **What is lost is counted** as by interrupt: the SCI's ORER and FER, looked at once the ring is empty. A ring that
  fills stops the channel, and nothing is lost until a second character waits.
- **An answer goes out whole in `pc_link_poll()`**, by polling: an upload holds the program for as long as it takes on
  the line. gdb's 03H is seen there too, and stops with SIGTRAP, as by polling.

On the emulator, receiving 256 KB at 209,953 in a program that draws each frame, `pc_link_poll()` takes 23 % of the
master's time (the protocol, byte by byte; idle, 0.4 %) and the slave does 4 % less of its loop. `//?` The DMAC's own
bus cycles are not in that: the emulator's transfer takes none. By the manual each character is one read of an on-chip
register and one byte written to work RAM, 21,000 times a second.

## 2. A command

One byte of command, an address and a size, each 4 bytes with the high one first, and for 06H and 42H a word more, also
4 bytes. The PC sends the command, its data and the data's check in one go, and then waits for the answer. Nothing goes
from the console to the PC but answers.

The check is a CRC-8: polynomial 07H, the high bit first, from 0, nothing done to the result.

| Command | The PC sends | The console answers |
|---|---|---|
| 01H download | address, size | the bytes, and their check |
| 02H upload | address, size, bytes, their check | a status |
| 06H execute | address, size, 0, bytes, their check | a status, and then it runs the program at that address |
| 40H info | 0, 0 | a status, 8, a version (1 byte, 1), how many assets (3 bytes), the staging's room (4 bytes), the check of those 8 |
| 41H asset info | which one, 0 | a status, how many bytes, the layout (4), the size (4), the name's length (1), the name, their check |
| 42H asset | which one, size, layout, bytes, a check of the command and the bytes | a status |
| 43H log | how far the PC has read, how many bytes at most | a status, the first byte's position (4), how many (4), the bytes, the check of all but the status |
| 44H debug | 1 for a PC that asks for the state, 0 for gdb itself; 0 | a status, 2, the state (0 no stub, 1 running, 2 stopped), the stop's signal, the check of those 2 |
| 45H picture | 1 to hold the program, 0 to let it go; 0 | a status, 5, whether it stands already (1 byte), the address of its copy of the VDP2's registers (4), the check of those 5 |

A status is 0, or why not. libssusb says "corrupted data" for any that isn't 0.

| Status | |
|---|---|
| 1 | the check isn't the one the PC sent |
| 2 | a character was lost, or the rest never came |
| 3 | the address isn't memory the PC may write |
| 4 | more than the staging buffer takes |
| 5 | the program registered no such asset |
| 6 | the asset has another size in the program |
| 7 | the program was built from another version of the asset |
| 8 | the word of 06H isn't 0 |

A download of what can't be read has no answer: the PC is waiting for the bytes, and any would pass for them. `//?` What
the USB cartridge's 03H, 04H and 05H (execute, buffer address, copy and execute) carry isn't written in anything read,
and libssusb never sends them: they are unknown commands here. Nor is what 06H's word means: libssusb sends 0.

**45H holds the program** so that what a PC reads next is one picture (#1090): the VDP2's registers can't be read back, and
Janus keeps a copy of them (`vdp2_regs_get()`), so the PC reads that copy, VRAM and color RAM. Asked with 1, the program
stands in its `pc_link_poll()`, between two of its frames, and serves commands there; the answer says 1 once it does, so the
PC asks again until it does. Asked with 0 it goes on, and so it does after 5 seconds with nothing from the PC. Its
interrupts, the slave and the DMAs go on meanwhile: what one of them changes in the picture may be torn. A program gdb's
stub has stopped (section 8) stands already, so it is asked with 0, and only for the address. A program built before 45H
takes its bytes for noise (section 3).

## 3. In step again

Nothing marks where a command starts. So when a character is lost, or the first byte is no command, the server throws
away all that comes until the line has been quiet for 2 seconds, and then says the status of what was lost, if the PC
is waiting for one. The same 2 seconds end a command whose bytes stop coming. libssusb waits 5 seconds after the last
byte that moved, so it gets the answer.

A command refused for its address or its size is still in step: its data is counted and thrown away, and the answer comes
as soon as the last byte does. Bytes that come while the console answers cut the answer: the PC isn't reading it.

## 4. The program's log

With the server open, the master's log lines and stdout's text wait in memory: 1 KB, or `pc_link_config_t`'s `log`. The PC
asks for them with 43H, between other commands, and nothing of them goes out by itself, so what comes after a command is
always its answer.

- **The position** is a count of the log's bytes that only goes up. The PC sends the one after the last byte it has, 0 when it
  has none, and that is what frees the ones before it: an answer that came damaged is asked for again with the same position.
- The answer starts at that position, or at the oldest byte there is when the console doesn't have it (a PC that has just
  come, or another program that counts from 0). The PC goes on from the position the answer says. `//?` A program that starts
  again and has already logged more than the PC had read looks like the same one: what it logged up to there isn't seen.
- **A line that finds no room is lost whole**, and the next one that goes in has `error: log overflow, lines lost: N` ahead of
  it. A line of stdout is cut where the room ended, and counts as one. While a transfer goes by nothing is asked for, so the
  buffer needs what the program logs meanwhile: 10 bits a byte, 64 KB take 12.5 seconds at 52,488 bits a second.
- **A crash and the program's end** send what is left as text, a kilobyte at most, and a crash its own after it: no server
  answers any more. So does `pc_link_close()`, at the log's own rate.
- The slave's lines go out through its own SCI, as with no server.

`janus reload` prints the log while it watches, and `janus log` does nothing else.

## 5. What may be written

Work RAM, sound memory and both VDPs' VRAM, at their cached or their cache-through address. Never under 06004000H (the
vectors, the BIOS's work area, the stacks), never over the program that runs the server, which is all of high work RAM
past there, its heap in low work RAM, its sections there, its stacks or the staging buffer. A program opens parts of its
own memory with `areas`. No register, and not color RAM, which takes no byte writes (VDP2 manual, ST-058-R2, 1.3).

What may be read is all of work RAM, sound memory and both VRAMs, and, a word at a time, color RAM and the VDP1's frame
buffer the CPU sees, which is the one being drawn. No register: some change when read.

An upload is written as it comes: one that comes damaged has written what came. The PC knows, by the status.

## 6. A program that is run

What lands on the program that runs waits in the staging buffer, and nothing of the running one is touched until all of
it is there and its check is right. After the status has left the pin, the server calls the program's `replaced`, masks
every interrupt, stops the slave SH-2, the SCU's DMA and DSP, the CPU's DMA, the VDP1's drawing, the sound CPU and the
timers, and gives the vectors back to the BIOS. A few instructions at the end of the staging buffer, run past the cache,
copy the program to its place, empty the cache and jump, with SR at F0H and the stack the IP.BIN gave.

The new program finds the VDPs' registers and memories, sound memory and low work RAM as they were. A program built with
Janus sets the chips and clears the VDPs' memories at its start, as from the disc. One with sections in low work RAM
(`LOW_WORK_RAM`) reads them from its disc, so it runs only with its disc in the drive.

## 7. An asset sent again

A program registers the assets it can take again (`pc_link_assets_set()`), each with a **layout**: a CRC-32 of the header
the program was compiled with for that asset, which has its sizes, its counts and where each part is
(`<NAME>_LAYOUT`, which satasset writes there). The PC has the same from the asset converted now. A picture with
other dimensions, or converted into another format, has another layout and is refused (7): a program would read it
wrong.

The data waits in the staging buffer. `pc_link_poll()` puts it in its place, between two of the program's frames, only
when no DMA of the SCU or of this CPU is running and none is queued for the next V blank; then
`pc_link_asset_changed()` says it once, and the program uploads it as it did at its start. The status comes after that.

`janus reload` is the PC's side. `saturn_add_asset(... RELOAD)` and `saturn_asset_file()` leave in the build's
`janus_reload` folder, for each asset, the command that converts it and the files it reads. `janus reload` looks at those
files five times a second, runs the command of what changed into a folder of its own, asks the console what it takes, and
sends it or says why not. It speaks this protocol itself: it has no code of libssusb's.

- `RELOAD` is for pictures and fonts. Their arrays stop being const, so they are in work RAM as any other data, and the
  asset's header has `<name>_reload` for `pc_link_assets_set()`.
- A file `saturn_asset_file()` made (a mesh or a sound too) is registered by the program, which knows where it read it:
  one part, the buffer, with the header's `<NAME>_FILE_SIZE` and `<NAME>_LAYOUT`. A mesh whose bounds move has another
  layout, since the bounds are in its header.
- A tile set with another number of different tiles has another layout too.
- The slave SH-2 has a cache of its own: a program whose slave reads the asset purges it there after
  `pc_link_asset_changed()`.

## 8. gdb on the same line

A program that has the server open can let gdb stop it (`pc_link_gdb_start()`, #91). The stub is `gdbstub.bin`, of
[cheviman/libyaul-gdbstub](https://github.com/cheviman/libyaul-gdbstub) (MIT, Israel Jacquez's; its branch `janus`
builds on an installed Janus), from its version 1.1.0 on. It isn't in Janus: the program brings it, as a built-in asset
or a file of its disc, and gives it to `pc_link_gdb_start()`, which copies it to the 8 KB it is linked at, the last of low
work RAM (202FE000H), and gives it the line.

```
sh2eb-elf-gdb game.elf -ex "set serial baud 52488" -ex "target remote COM3"
```

- **A byte says whose it is.** gdb's packets go from `$` to the two digits after `#`; between them it sends only `+`, `-` and
  03H, its stop, and none is one of section 2's commands. So the server goes on answering, also while the program is
  stopped, when the stub reads the line: a command that comes between two packets is done whole before the stub sees
  another byte.
- **The PC's side has one owner.** gdb opens the port for itself, so `janus reload` and `janus log` can't run beside it. A
  program on the PC that speaks both, as section 9's, needs no other line. The log waits in its buffer while gdb has the
  port.
- **44H is for that one.** With 1, the stop's packet isn't sent, since the PC didn't ask for it and it would come in the
  middle of another answer: the PC asks for the state instead. gdb's first `q` packet ends that.
- 03H stops the program where the receive interrupt finds it: with the interrupts masked, when they aren't any more. With
  `PC_LINK_RECEIVE_POLL` and `PC_LINK_RECEIVE_DMA`, in `pc_link_poll()`, and gdb is told SIGTRAP.
- **What stops is the master**, and its interrupts with it. The slave, the sound CPU, the DMAs and the VDPs go on, so a
  program that waits for the V blank finds the picture some frames later. A breakpoint is a TRAPA written over the
  instruction, so it goes in work RAM only.
- **A breakpoint nobody takes out is taken out** (#1091): at gdb's detach, at its kill (which the stub is given as a
  continue: its own is a loop with no way out), when another gdb connects (its `qSupported`), and at `pc_link_close()`. The
  server notes each `Z0` as it goes by, with the instruction under it, and puts that back only where the TRAPA still is:
  code loaded over one is left as it is. The master's cache line is purged. The slave's can't be from the master: its TRAPA
  32 vector purges it when the slave runs into one that memory no longer has.
- **What can't be known:** that gdb is gone when it says nothing. The SCI has TxD, RxD and SCK, with no carrier or ready
  line (SH7604 hardware manual, table 13.1, p. 334), and no time is given after which a quiet gdb is taken for gone: the breakpoints stay
  until one connects or the program closes the server, and a program that runs into one waits.
- `//?` Not covered: a slave's cached TRAPA in a delay slot (it is the slot's illegal instruction, not vector 32), and one
  asked for by the cache-through name of code that runs by the cached one: it stops, but the stub doesn't know it for its
  own and reports the program past it.
- While the stub is there an exception stops for gdb and doesn't show Janus's screen. `pc_link_close()` gives the vectors
  back. A program that is replaced (06H) starts with no stub.
- A stub with no PC doesn't stop anything: `pc_link_gdb_break()` does, and waits for gdb.

`sdk/tests/pc_link_gdb.py` asks a gdb on the stub and the same gdb on the emulator's own server the same questions, at the
same place of the same program. `//?` On a console nothing of this has run.

## 9. An agent's tools on a console

`janus run --mcp --port COM3 --speed 52488` is an MCP server whose tools have the names and the answers of the emulator's
(`janus run --mcp`), for a real console with a program that has the server open (#900). It speaks this protocol itself,
in `tools/janus/console.c` over the same `link.c` as `janus reload`, and has no code of libssusb's. The port opens at the
first tool that needs it.

A session begins as gdb's does: at the first stop it sees, it sends gdb's `qSupported`, so the breakpoints of a session
that died go (section 8, #1127). Until the program stops they stay planted, and one of them stops it.

| Tool | Over the line |
|---|---|
| `status` | 40H and 44H, and the disc's header in work RAM. `frame` is null: nothing on the line counts them |
| `load` | 06H, with an ELF, a bare binary, or a `.cue`'s ELF: the program goes, and the disc in the drive stays |
| `read_memory`, `memory_map` | 01H, of section 5's memories. `symbol` looks in the ELF, after comparing its code with the console's |
| `write_memory` | 02H; the program's own memory by gdb's `M`, with it stopped |
| `log` | 43H |
| `screenshot` | the frame as a PNG, composed on the PC (below). With `length` or a `.bin` file, the bytes of the VDP1's frame buffer and their hash |
| `pause`, `resume`, `step`, `registers`, `write_register`, `add_breakpoint`, `remove_point`, `list_points` | section 8's stub: a program without it can't be stopped, and the tool says so |

The emulator's other tools answer an error that says why a console has none (`run`, `step_back`, `save_state`, `input`...).

**`screenshot` composes the frame on the PC** (#1090), from the program's copy of the VDP2's registers (45H), VRAM and color
RAM, reading only what the picture uses: `samples/pc_link`'s is 10,528 bytes in 11 reads, 2 seconds at 52488 bit/s, where all
of VRAM is 100. It composes what that sample shows: the back screen, one color or one a line, and NBG3 in cells of 16 colors with
pattern names of 1 word and planes of a page, scrolled, in 320 or 352 dots, not interlaced. Every other screen, any priority
of the sprite layer (then the frame buffer is part of the picture), a window, a mosaic, color calculation, a color offset
and a cycle pattern without NBG3's reads are refused by name: a wrong picture given as good is worse than none. It is what
the program's registers ask for, not the television's picture; the timing of the reads past their being there isn't checked.
`sdk/tests/console_picture.py` holds it against the emulator's frame. `//?` Nothing of this was compared with a console.

**An address comes from an agent and goes to a real machine**, so a read outside section 5's memories is refused before
anything goes on the line, and the answer names what is there: the SCI, whose RDR is this very line; the CD block, whose
data port gives its next word to whoever reads it; the SMPC, the SCSP, the VDPs, the SCU and the on-chip registers.

**A path comes from the same agent**, which may have read hostile text, and `load` sends a file's bytes out over the line. So
the files of `load`, `elf` and `screenshot` are inside the project's folder (the one `janus run` is given, or was started in,
with a `CMakeLists.txt`) or the one `--files` names; a relative path is relative to it. Refused: a path outside, one with
`..`, a link on the way, network and device paths, and the names Windows reads as something else. `load` takes an SH-2's
`.elf` or a bare `.bin`; `screenshot` writes a new `.png`, or `.bin`, and never over a file. `tools/tests/console_files_test.py` is
its test.

`sdk/tests/console_mcp.py` asks both servers the same of the same disc, with the emulator's serial port in the console's
place.
