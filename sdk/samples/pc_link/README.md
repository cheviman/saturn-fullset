# A PC on the serial line

A program that does nothing but wait for a PC on the serial line. The PC reads and writes its memory and runs programs
on it, with ssshell or anything else over libssusb. It uses libjanus alone; [the protocol](../../../docs/pc-link.md) has
a page of its own.

## On the screen

On blue, `PC LINK`, the rate to open the port at (52488 bit/s), and what has come: the commands done, refused and
damaged, and the characters lost. If the port can't be opened, `not open:` and the reason's number.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/pc_link/pc_link.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target pc_link_disc
py sdk/tests/pc_link_disc.py build/sdk
```

`pc_link_disc.py` is the PC's side against the emulator, whose serial port it reaches by TCP. It sends the target
`pc_link_guest_disc`, a program that says it ran. It needs an emulator with its serial port on TCP (saturn-chevoz#348),
which the one in `emu/` is not yet: name it with `--emulator`.

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `pc_link_open()` | opens the serial port at a rate the chip has, with the memory a program waits in |
| `pc_link_poll()` | once a frame: does what the PC asked |
| `pc_link_rate_get()` | the rate the port has, which the PC opens at |
| `pc_link_counts_get()` | what has come, and what was lost |

Start at `config` in `main()`: `STAGING_SIZE` says how large a program the PC may send.

## On the console

No run on a console yet: the cable is [#92](https://github.com/cheviman/saturn-fullset/issues/92)'s.
