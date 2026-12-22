# The clean room

How we reimplement SGL and SBL without a single line of Sega's code. **These rules are in force
before the first function is written**: a clean room that gets its rules after the fact is not one.

## Why

SGL and SBL belong to Sega. SaturnRingLib runs on top of SGL (Jo Engine no longer does, #81), and a
large share of the commercial library links it. An SGL-compatible layer of our own, on top of Janus (libyaul renamed),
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

## Data a program shows that is also in Sega's files

Running a program linked with SGL leaves values in the chips that a program can read back: register values,
colours, tables, cells. Some of them are, byte for byte, also in Sega's files, because the library copies them from
its own image. Measuring them is not copying, but writing them down puts the file's bytes in `spec/` all the same,
so the length of a match decides nothing: what decides is what the data is and who needs it.

- **Not the library's doing:** what the BIOS or the boot area leaves before the program runs. It stays out of
  `spec/`, which says only that the library leaves it as it found it.
- **A setting of the hardware:** a register value whose meaning the hardware manual gives. It goes in as the value
  with its meaning, field by field where the manual has fields: an implementation can't behave the same without
  it, and a program sees it.
- **Values a short rule gives:** a ramp of colours, a pattern, a run of increasing addresses. It goes in as the rule
  in our words, checked against every measurement, never as the dump.
- **An opaque block:** drawings, a font, a table no short rule gives. It never goes in: `spec/` gives its place, size
  and hash; the implementation ships its own block; the judge puts the library's in a local copy of the
  candidate's disc and compares that (`spec/README.md`, "Asking for a verdict").
- **The library's own addresses:** pointers into its own code or work area, which a program without its code can't
  work out. They stay out, and the verdict doesn't compare them; it says what that lets through.
- **The program's own addresses:** a word that holds the address of one of the program's variables. It goes in as
  the rule (which variable), checked against each program's own link.

Every change to `spec/` is searched against Sega's files before it is committed, in every way a number can be
written. Each match that stays is named in the commit with its kind from the list above. Whatever doesn't fit one of
the kinds is a question for Sebas before it crosses. What is already published (git history, issue comments) is
not rewritten by this rule: rewriting it is a decision of its own.

Decided by Sebas on 05-12-2026 (#412), option A of the spec side's proposal: by kind, not by the length of a match,
which is what #255, #412's line 100 and its table 3, and the VDP2 register table had already decided case by case.

## The judge

The same test program, linked once with Sega's SGL and once with ours, must give **the same state
hash and the same image, frame by frame**, in the emulator. Running Sega's library inside the
emulator to compare is a test, done on the spec side's machine; the implementation side only sees
the verdict (which frame, which address, which value differ), never Sega's code.
