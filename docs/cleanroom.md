# The clean room

How we reimplement SGL and SBL without a single line of Sega's code. **These rules are in force
before the first function is written**: a clean room that gets its rules after the fact is not one.

## Why

SGL and SBL belong to Sega. Jo Engine and SaturnRingLib run on top of SGL, and a large share of the
commercial library links it. An SGL-compatible layer of our own, on top of Janus (libyaul renamed),
makes the homebrew stack open end to end and lets the recompiler replace recognized SGL functions
with ours.

Reimplementing an API for interoperability is the same road taken by the free PC BIOSes and by
libultra replacements on the N64. This document is not legal advice; it is the process that keeps
the two sides apart and leaves a record of it.

## The two sides

| | **Spec side** ("dirty") | **Implementation side** ("clean") |
|---|---|---|
| Reads | Sega's manuals, headers, sample programs and, if needed, disassembly of the libraries | **Only `spec/`**, the hardware manual and Janus (libyaul) |
| Writes | `spec/`: signatures, structures, constants, and the observable effect of each function (what it writes to which chip, in which order, what it returns) | `sdk/` |
| Never | copies code, comments or code structure from Sega into `spec/` | sees any Sega material, not even "just to check", except the hardware manuals for hardware facts (`decisions.md`) |

- **The spec describes behavior, not code.** "Writes a VDP1 command table with these fields, linked
  after the previous one" is behavior. A transcription of Sega's loop is code, and doesn't go in.
- **Sega material never enters the repo.** Manuals, `.a` files, headers, disassembly listings and
  the spec side's notes stay outside, in a local folder that is not versioned.
- **Ambiguity goes back to the spec side as a question,** in writing. The implementation side
  doesn't go and look.

## With AI

- Each side is a **separate session** with its own instructions. The implementation session never
  receives Sega material in its prompt, files or tools.
- The spec session's output is reviewed before it enters `spec/`, to check that it describes
  behavior and does not carry code.
- An open question: what a model saw during training. SGL was never published as source, but it is
  kept in mind, and the review of `spec/` also looks for code that "came out of nowhere".

## The clean room is local

The spec side lives on Sebas's machine, outside this repository: Sega's material, the spec side's
notes, its sessions and its record of who saw what and when. Nothing of it is versioned here. What
crosses into the repo is only the result, `spec/`, already reviewed: behavior, never code.

## The judge

The same test program, linked once with Sega's SGL and once with ours, must give **the same state
hash and the same image, frame by frame**, in the emulator. Running Sega's library inside the
emulator to compare is a test, done on the spec side's machine; the implementation side only sees
the verdict (which frame, which address, which value differ), never Sega's code.
