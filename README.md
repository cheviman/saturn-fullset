# saturn-fullset

The full circle for the Sega Saturn: games come in (**decompilation or static recompilation →
porting**), run (**emulation → hardware**) and go out again (**recompilation** to native
executables), with an SDK that is open end to end in the middle.

## A letter of intent

The Saturn deserved better.

It was a machine built by people who loved arcades: two processors, two video chips, a sound system
with its own CPU, and the power to bring Sega's coin-op games home. It was also famously hard to
program. The tools were scarce, the manuals were thin, the libraries were closed, and most
developers never got to see what it could really do. It left the market early, and it took with it
the games that were never made.

Thirty years later, the Saturn still has people who love it. What it never had is the toolbox it
deserved.

**We want to bring the Saturn into the 21st century and give it the love it didn't get.**

That means:

- **An SDK that is open from top to bottom**, with no piece that belongs to someone else, that
  installs in minutes on Windows, Linux and macOS, and that feels like the tools people use today.
- **An emulator that tells the truth**, faithful to the circuit and built to explain what the
  console is doing, not only to run games.
- **Debugging that isn't a nightmare**: see every chip, stop at any instruction, go back in time,
  and let a person or an AI ask the console what is happening.
- **A way back to the real machine**: the same tools speaking to the console on the desk, and one
  day, a cartridge of our own.
- **Games, old and new**: ports that bring arcade games to the Saturn, Saturn games carried to
  today's machines, and an easy road for anyone who wants to make their first Saturn game.
- **Knowledge that stays**: every hardware fact written down with how it was verified, so nobody has
  to rediscover it.

We will do it slowly and properly: the hardware is the source of truth, nothing is made up, and
everything is shared.

— Sebastian Toyos, 16-11-2026

**Status, 09-12-2026:** the SDK builds discs that run on the emulator and boot on a console through a SAROO.
New to it? [The manual](sdk/docs/MANUAL.md) says what there is to read, and
[getting started](sdk/GETTING_STARTED.md) takes you from the package to your own disc in the emulator and on a SAROO,
in five steps. Building the SDK itself starts at [`sdk/README.md`](sdk/README.md):
[from nothing to a disc](sdk/README.md#from-nothing-to-a-disc) builds the SDK from this repository, and
[a project of your own](sdk/README.md#installing-and-a-project-of-your-own) installs it and makes a project
with `janus new`. The toolchain, GCC for the SH-2 and for the 68000, is built from its sources
([`sdk/toolchain`](sdk/toolchain/README.md)). The SDK's checks run its discs on the native emulator in
[`emu/`](https://github.com/cheviman/saturn-chevoz) (a submodule), headless, and compare each frame with the one
expected. The work is in the repository's
[issues, by milestone](https://github.com/cheviman/saturn-fullset/milestones); what exists out there and the gaps,
in [`docs/research.md`](docs/research.md); the map by stages, in [`docs/plan.md`](docs/plan.md); the decisions in
force, in [`docs/decisions.md`](docs/decisions.md).

**The first release is the SDK 0.1**, a developer preview of the SDK alone
([its milestone](https://github.com/cheviman/saturn-fullset/milestone/9)), not out yet: a prebuilt toolchain for
Windows, Linux and macOS, so nobody compiles GCC ([#19](https://github.com/cheviman/saturn-fullset/issues/19));
one getting started page from a clean machine to a `janus new` project whose disc passes its check in the emulator
and boots on a console through a SAROO ([#474](https://github.com/cheviman/saturn-fullset/issues/474)); and our
libraries in place of SGL's, with libsgl only SGL's names over them
([#484](https://github.com/cheviman/saturn-fullset/issues/484)). The emulator, the BIOS, the SAROO work, the
recompilation and the serial link are projects of their own ([saturn-chevoz](https://github.com/cheviman/saturn-chevoz),
[saturn-bios](https://github.com/cheviman/saturn-bios), [saroo-clone](https://github.com/cheviman/saroo-clone),
[saturn-recomp](https://github.com/cheviman/saturn-recomp), [saturn-link](https://github.com/cheviman/saturn-link)),
and the SDK 0.1 doesn't depend on any of them being released. The emulator stays linked here, as the submodule `emu`,
for development only: the SDK's checks run on it.

---

## The key: leave SGL and reimplement it ourselves

SGL and SBL belong to Sega. SaturnRingLib, one of the most used homebrew stacks, **runs on top of
SGL**, and a large share of the commercial games link it. As long as that holds, nothing built on it
is open for real. Jo Engine ran on SGL too and no longer does: it is MIT and links no Sega library (#81).

The way out is a **clean-room SGL on top of Janus**, our library, which is libyaul renamed:

```
game / SRL / recompilation runtime
        │  (SGL's API: slInitSystem, slPutPolygon, slPushMatrix...)
  clean SGL       ← ours
        │
  Janus (libyaul) ← already exists: the chips, boot, toolchain, disc
        │
  hardware / emulator
```

- **What libyaul already solves is not redone.** Nothing is done twice.
- **The clean room keeps two sides apart** and the record lives in git: [`docs/cleanroom.md`](docs/cleanroom.md).
- **The emulator is the judge:** the same program linked with Sega's SGL and with ours must give the
  same state hash and the same image, frame by frame.
- **Written once, used everywhere:** the SDK (Jo and SRL become fully open), recompilation (SGL
  functions recognized in a game are replaced with ours, as libultra on the N64) and decompilation
  (those functions come out named from the start).

## The tool: skill + emulator + MCP

- **Skill:** the knowledge. The clean-room spec, how each piece of hardware is driven, the known
  traps and the measurement method.
- **Debugging emulator:** the truth. What the skill says is checked by running it. **LLE**: it runs
  the real code of every chip and replaces nothing with a version that "behaves the same", so it
  compares against the hardware and not against an assumption.
- **MCP:** the hands. Build, load, pause, read memory, compare two builds frame by frame and, with
  the cartridge, send it to the real console.

It closes the loop **write → run → look → fix** without a person taking screenshots. Its quality is
the emulator's fidelity: if the emulator is wrong, the tool confirms errors. That is why the final
check is the real console.

## The first victim: OutRunners

The [OutRunners port](../outrunners-port) (Sega Multi 32, 1992), built on its decompilation, goes
to the Saturn on this SDK. It is the real program that tells the SDK what it needs.

## Layout

Folders appear when their work starts; the rest of the map is in [`docs/plan.md`](docs/plan.md).

| folder | what |
|---|---|
| `sdk/` | the SDK: Janus (libyaul renamed) and its libraries, libsgl (SGL's names over ours), the samples, the project template, the toolchain's recipe and the checks (clean side only) |
| `tools/` | the programs the SDK's build runs on the PC: `janus` (new projects, libraries added), the disc (`satdisc`), the assets (`satasset`), the SCU DSP's assembler (`satdsp`), compression (`satpack`) and the crash screen's symbols (`satsym`) |
| `emu/` | the native LLE debugging emulator, with its MCP server: the SDK's checks run on it. A submodule: the emulator is its own project, [saturn-chevoz](https://github.com/cheviman/saturn-chevoz), pinned here at one commit (`git submodule update --init --recursive emu`) |
| `spec/` | the clean-room specification of SGL and SBL (spec side only) |
| `docs/` | the decisions in force, the research, the plan by stages and the clean room's rules (the debugging contract went with the emulator) |

## Platforms

Windows, Linux and macOS, each change built and tested on all three: one left for later never arrives. Today the
changes are built and checked on Windows x64 and Linux x64. macOS hasn't run yet, because the toolchain isn't built
there: the prebuilt toolchains, macOS's one universal binary for Intel and Apple silicon, and the CI on the three
are [#19](https://github.com/cheviman/saturn-fullset/issues/19), part of the SDK 0.1.

## Supporting it

The SDK, the emulator and the tools are free, and stay free. If you want to support bringing the
Saturn into the 21st century, there is [Patreon](https://www.patreon.com/ChevimanPorts), where
supporters also have a say in what comes next, and
[GitHub Sponsors](https://github.com/sponsors/cheviman): entirely optional, nothing is locked behind
either.

## This repository's history

The history was rewritten once, before the repository went public
([#661](https://github.com/cheviman/saturn-fullset/issues/661)): every commit carries the author's GitHub address,
every version of the comments that once quoted the hardware manuals word for word reads in our own words, and every
commit hash cited in the tree names the rewritten commit. A hash quoted before that, in an issue or elsewhere, names
the old history.

## License

MIT. See [`LICENSE`](LICENSE). The emulator in the `emu/` submodule is a project of its own,
[saturn-chevoz](https://github.com/cheviman/saturn-chevoz), under its own licence (GPL v2 or later).
The SDK's samples' and tests' assets are CC0 ([`LICENSES/CC0-1.0.txt`](LICENSES/CC0-1.0.txt)), each listed with
where it came from in [`sdk/ASSETS.md`](sdk/ASSETS.md). libnet carries lwIP, under the 3-clause BSD licence
([`sdk/janus/libnet/lwip/COPYING`](sdk/janus/libnet/lwip/COPYING)): a program built with it gives that notice.
