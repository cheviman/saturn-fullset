# Decisions in force and dead hypotheses

The frame of the project. The work itself lives in the repository's GitHub issues.

## Decisions in force

- **MIT license**, same as libyaul and Jo Engine.
- **English** in the repository; conversation with Sebas in Spanish.
- **The work is tracked in GitHub issues**, by milestone; every commit names its issue.
- **The clean room is local**: only the reviewed `spec/` enters the repo (`cleanroom.md`).
- **libyaul is the base**: what it covers is not redone.
- **The emulator is LLE**, and htmlsaturn (JS) is the reference for the native port.
- **A model may annotate the emulator's events, never touch the emulated state**, and its queries
  stay off the clock path.
- **Windows, Linux and macOS** from day one.
- **C and C++ with GCC.** LLVM has no SuperH backend, so Rust and Zig don't target the Saturn
  directly. Modern C++ is fine, without exceptions or RTTI.
- **The first port is OutRunners.**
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
