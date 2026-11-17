# Decisions in force and dead hypotheses

The frame of the project. The work itself lives in the repository's GitHub issues.

## Decisions in force

- **MIT license**, same as libyaul and Jo Engine. **Except `emu/`: GPL v2 or later** (Sebas,
  16-11-2026), because it ports htmlsaturn, which carries GPL code from EstyJS, Yabause and
  Mednafen. The emulator is a separate program; the SDK, tools and games stay MIT.
- **English** in the repository; conversation with Sebas in Spanish.
- **The work is tracked in GitHub issues**, by milestone; every commit names its issue.
- **The clean room is local**: only the reviewed `spec/` enters the repo (`cleanroom.md`).
- **libyaul is the base**: what it covers is not redone.
- **The emulator is LLE**, and htmlsaturn (JS) is the reference for the native port.
- **A model may annotate the emulator's events, never touch the emulated state**, and its queries
  stay off the clock path.
- **Windows, Linux and macOS** from day one.
- **C and C++ with GCC.** LLVM has no SuperH backend, so Rust and Zig don't target the Saturn
  directly. Modern C++ is fine, without exceptions or RTTI, **in the code that runs on the
  Saturn** (SDK, games). The emulator is a host program and keeps the exceptions where htmlsaturn
  throws them (the 68000 address/bus error and the double bus fault), so the port stays line for
  line (Sebas, 17-11-2026).
- **The emulator runs the VDPs in line, without htmlsaturn's workers** (Sebas, 17-11-2026): the
  workers only take the VDPs off the browser's page thread, and the reference for the frame and
  state hashes is `headless.mjs`, which runs without them. A native drawing thread, if it is ever
  needed, is designed in C++ and keeps the frames deterministic.
- **The emulator first, up to a milestone; then the library** (Sebas, 17-11-2026: "cerremos con
  algo corriendo, y dps pasamos"). The milestone: the 68000 differential test at 100%; the BIOS
  and Sega Rally, X-Men and Sonic 3D identical to htmlsaturn's headless frame by frame for the
  frames measured; and the native emulator writing the image of a game frame (PNG) that matches
  the JS one. From there the emulator is the library's test bench, and each library milestone is
  also checked on Mednafen and on the console, because the emulator inherits htmlsaturn's bugs.
- **The first port is OutRunners.**
- **The circle closes with static recompilation, both ways** (Sebas, 17-11-2026, `recomp.md`).
  **Into the Saturn**, porting a game doesn't require decompiling it first: a generic tool
  recompiles its binary for the SH-2, and decompiling is the optional layer of improvements;
  OutRunners is the special case, decompiled and ported by hand. **Out of the Saturn**, only the
  SH-2 is translated and the rest of the machine is `emu/`'s core, so `recomp/` is GPL v2 or later
  like `emu/`. The repository never holds a game's code or data: the tools run on the user's own
  ROM or disc image, with the user's BIOS.
- **Designing a board is the last stage** (Sebas, 16-11-2026): our Wi-Fi cartridge, the NetLink
  modem emulation and the link cable adapter wait until the software is done. Until then the
  console is reached with what can be bought or wired: the USB serial cable to the rear port and a
  dev firmware for the SAROO.

## Hardware on the bench

- US Saturn **Model 2** (MK-80000A).
- **SAROO**, firmware 0.9 (bought 11-2026). Before updating its firmware, write down which games
  work: each SAROO firmware is known to break games.

## Dead hypotheses

None yet.
