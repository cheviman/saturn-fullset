# The PC link: a console and a PC on the serial line, version 1

- **Name:** pc-link.md
- **Description:** what a PC sends to a program on the Saturn that runs Janus's server, what the server answers, and
  what each does when something is lost (#1076, #28).
- **Version:** 0.1.0
- **Created:** 27-12-2026. **Modified:** 27-12-2026
- **Author:** Sebastian Toyos

The server is Janus's `pc_link.h`; a program links it and calls it from its loop. The PC's side is anything that speaks
this: ssshell and every other program over libssusb with its `serial` driver, and `janus reload` for a running
program's assets. Where one of them and this document disagree, this document is right.

Commands 01H, 02H and 06H are those of antime's USB cartridge as libssusb (MIT) sends them: its `drivers/cart_commands.c`
is where the order of the bytes and the check were read. That file is Israel Jacquez's and, in part,
Anders Montonen's (antime), BSD 2-clause. No code of theirs is here. 40H to 42H are ours.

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

What the program's side keeps up with, on the native emulator (saturn-chevoz 1f2684f5, `sdk/tests/pc_link_disc.py
--rates`: 16 KB up and 16 KB down, once at each rate; `ok` is both right):

| How it receives | N + 1 = 3, 4 and 8 | 2 (104,976 or 111,860) | 1 (209,953 or 223,721) |
|---|---|---|---|
| by interrupt, in a program that draws nothing | ok | ok | characters lost |
| by interrupt, in `samples/pc_link`, which writes its screen each frame | ok at 52,488, the others not run | characters lost | not run |
| by polling (`PC_LINK_RECEIVE_POLL`) | ok | ok | ok |

A character waits in one register, so the server has one character's time, 10 bits, to read it: 95 us at the second rate
and 190 us at the fourth. V-blank's handlers run at the highest level, as the server's does, and the sample's take longer
than 95. **So by interrupt the rate to ask for is the fourth, 52,488 or 55,930**, and less when a program's own handlers
are longer than 190 us: an overrun is counted (`pc_link_counts_get()`) and said to the PC, and never passes for data. By
polling the server masks every interrupt from a command's first character to its answer: the program stands still, its
V blanks too, for as long as the transfer lasts, which is right for a program that only waits for the PC. `//?` The
console's rates are its own to say: a real access costs what the emulator says only as far as it was measured.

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

## 3. In step again

Nothing marks where a command starts. So when a character is lost, or the first byte is no command, the server throws
away all that comes until the line has been quiet for 2 seconds, and then says the status of what was lost, if the PC
is waiting for one. The same 2 seconds end a command whose bytes stop coming. libssusb waits 5 seconds after the last
byte that moved, so it gets the answer.

A command refused for its address or its size is still in step: its data is counted and thrown away, and the answer comes
as soon as the last byte does. Bytes that come while the console answers cut the answer: the PC isn't reading it.

## 4. What may be written

Work RAM, sound memory and both VDPs' VRAM, at their cached or their cache-through address. Never under 06004000H (the
vectors, the BIOS's work area, the stacks), never over the program that runs the server, which is all of high work RAM
past there, its heap in low work RAM, its sections there, its stacks or the staging buffer. A program opens parts of its
own memory with `areas`. No register, and not color RAM, which takes no byte writes (VDP2 manual, ST-058-R2, 1.3).

An upload is written as it comes: one that comes damaged has written what came. The PC knows, by the status.

## 5. A program that is run

What lands on the program that runs waits in the staging buffer, and nothing of the running one is touched until all of
it is there and its check is right. After the status has left the pin, the server calls the program's `replaced`, masks
every interrupt, stops the slave SH-2, the SCU's DMA and DSP, the CPU's DMA, the VDP1's drawing, the sound CPU and the
timers, and gives the vectors back to the BIOS. A few instructions at the end of the staging buffer, run past the cache,
copy the program to its place, empty the cache and jump, with SR at F0H and the stack the IP.BIN gave.

The new program finds the VDPs' registers and memories, sound memory and low work RAM as they were. A program built with
Janus sets the chips and clears the VDPs' memories at its start, as from the disc. One with sections in low work RAM
(`LOW_WORK_RAM`) reads them from its disc, so it runs only with its disc in the drive.

## 6. An asset sent again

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
