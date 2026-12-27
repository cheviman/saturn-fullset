# Sockets between two consoles

A client sends 16,384 bytes to a server and gets them back, from one Saturn to another over the link cable. `echo.c` is
any system's program for POSIX sockets, and nothing in it is the Saturn's; `main.c` opens the cable and starts it. The
network is libnet.

## On the screen

The same disc goes in both consoles, and the cable says which one is the server. The screen is blue while it waits for
the other console, yellowish while it runs, green with `Every byte came back`, and red with `Failed`.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/net_echo/net_echo.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target net_echo_disc
py sdk/tests/net_disc.py build/sdk
```

`net_disc.py` runs two emulators joined by their serial ports. It wants the Pong's disc too (`net_pong_script_disc`),
and its own (`net_guest_disc`, `net_guest_apart_disc`). It needs an emulator with its serial port on TCP
(saturn-chevoz#348), which the one in `emu/` is not yet: name it with `--emulator`.

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `net_sci_open()` | the serial port the cable is on |
| `net_link_open()` | the network over it |
| `net_link_up()` | whether the other console is there |
| `net_link_end_get()` | which end this one is |
| `net_poll()` | the network's turn, once a frame |
| `net_wait_set()` | what the program does while a socket's call waits |

Start at `main.c`, and then read `echo.c` as a program of a PC.

## On the console

No run on a console yet, and no cable was tried: the emulator's line has no noise.
