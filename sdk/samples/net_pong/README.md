# Pong between two consoles

A Pong for two Saturns joined by the link cable, a player each. Neither waits for the other: each console plays a frame
at once with the other player's buttons guessed, and when they come and are different it goes back and plays those
frames again (rollback). It is written on libgame2d and libnet.

## On the screen

`WAITING FOR THE OTHER CONSOLE` until the cable answers, and then the match, with your points in yellow. Up and Down
move your paddle: the left one or the right one, as the cable says. `THE CABLE IS OUT` and `THE TWO MATCHES CAME APART`
say what they say.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/net_pong/net_pong.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target net_pong_disc
py sdk/tests/net_disc.py build/sdk
```

`net_disc.py` runs two emulators joined by their serial ports, with the target `net_pong_script_disc`, whose buttons are
a script's, and asks for the same match on both. It wants `net_echo_disc`, `net_guest_disc` and `net_guest_apart_disc`
too. It needs an emulator with its serial port on TCP (saturn-chevoz#348), which the one in `emu/` is not yet: name it
with `--emulator`.

It needs the 68000 toolchain, for the sound driver: without it the SDK's build leaves this sample out.

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `net_link_open()` | the network over the cable |
| `rollback_start()` | what to save each frame, how many frames may be guessed, and who this player is |
| `rollback_frame()` | plays a frame with this console's buttons, and again those that were guessed wrong |
| `rollback_receive()` | gives it a packet of the other's |
| `rollback_apart()` | whether the two matches are no longer the same |
| `endFrame()` | shows the frame |

Start at the loop of `main()`, and then at `match.c`, which has the rules and nothing of the console: that is what makes
a frame repeatable.

## On the console

No run on a console yet, and no cable was tried: the emulator's line has no noise.
