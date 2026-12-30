# Janus: an open SDK for the Sega Saturn

Write a Saturn game in C or C++, see it run in the emulator and boot it on the console, on Windows, Linux or macOS,
with none of Sega's libraries. One download has the compilers, the libraries, the tools and
[chevoz](https://github.com/cheviman/saturn-chevoz), the emulator.

[**Download 0.1.0**](https://github.com/cheviman/saturn-fullset/releases/tag/v0.1.0) ·
[Getting started](sdk/GETTING_STARTED.md) · [The manual](sdk/docs/MANUAL.md) ·
[Changelog](CHANGELOG.md) · [Report a problem](https://github.com/cheviman/saturn-fullset/issues)

| | |
|---|---|
| ![Sonic Rush: a boss on a round platform](docs/img/sonic-rush-boss.png) | ![Sonic Rush: a special stage in 3D](docs/img/sonic-rush-special.png) |
| ![Sonic 2: Sonic and Tails in Chemical Plant](docs/img/sonic2-chemical-plant.png) | ![Sonic 2: the special stage in 3D](docs/img/sonic2-special.png) |
| ![Diablo: a fight in the dungeon](docs/img/diablo-dungeon.png) | ![Diablo: the title screen](docs/img/diablo-title.png) |

*Ports being made with Janus: Sonic Rush, Sonic 2 and Diablo, as chevoz draws them. They run in the emulator, and their
run on the console is still to come. They are not released, and no game's data is in this repository.*

## Start with your AI agent

Paste this into Claude Code, or any agent that can run commands on your computer:

```
Read https://raw.githubusercontent.com/cheviman/saturn-fullset/main/janus-agent.md and follow it to set up Janus on this computer.
```

It downloads the package, checks it, makes a project, builds its disc and shows it to you in the emulator. It asks
before it installs anything. [`janus-agent.md`](janus-agent.md) is everything it is told: read it first if you like.

## Start by hand

You need CMake 3.21 or later, Ninja, and a BIOS: [ours](https://github.com/cheviman/saturn-bios/releases), or an image dumped from
your own console.

1. Download [the package for your system](https://github.com/cheviman/saturn-fullset/releases/tag/v0.1.0), unpack it
   and put its `bin` folder on the PATH.
2. Make a project and build its disc:

   ```
   janus new mygame
   cd mygame
   cmake --preset saturn
   cmake --build --preset saturn
   ```

3. Say where your BIOS is, in a file `emulator.ini` beside `CMakeLists.txt`:

   ```
   [bios]
   default = C:/Users/me/bios/saturn-bios.bin
   ```

4. See it run:

   ```
   janus run --window
   ```

   With our BIOS, leave `--window` out for now: [why](#a-bios-of-our-own).

[Getting started](sdk/GETTING_STARTED.md) has each step for each system, and the console with a SAROO.

## What do you want to make?

| You want | Start here |
|---|---|
| A new 2D game | liblayer2d and libgame2d, and the samples [`tiles`](sdk/samples/tiles) and [`pong`](sdk/samples/pong) |
| A new 3D game | libmic3d, and the sample [`demo3d`](sdk/samples/demo3d) |
| To leave SGL behind | libsgl: SGL's names over our libraries, so your program can move at its own pace |
| To bring a libyaul program | libjanus is libyaul renamed, and grown since |
| To bring an arcade or a console game | [arcade-decomp](https://github.com/cheviman/arcade-decomp) and [console-decomp](https://github.com/cheviman/console-decomp) turn its program into C, checked frame by frame against MAME; Janus is where that C runs |

## What is in the package

| | |
|---|---|
| **Compilers** | GCC 14.3.0 for the SH-2 (C and C++) and for the sound 68000, already built |
| **Libraries** | libjanus (the chips), liblayer2d and libgame2d (2D), libmic3d (3D on both SH-2s), libcodec, libbcl and libtga (sound, compression, pictures), libtask and libfiber, libmenu, libmeter, libsgl |
| **`janus`** | makes a project, runs its disc, checks its picture against the one you expect |
| **chevoz** | the emulator, in a window and without one: see below |
| **Asset and disc tools** | pictures, meshes, sound and maps to the Saturn's formats, and the disc image |
| **Debugging** | gdb with breakpoints in the emulator, VS Code set up in every new project |
| **For AI agents** | every new project carries a skill with the SDK's knowledge, and the emulator's MCP server: the agent builds, runs, pauses, reads memory and looks at the frame |

The [samples](sdk/samples) and [the documentation](sdk/docs/MANUAL.md), with a guide for each library, are in this
repository.

### chevoz, the emulator

[chevoz](https://github.com/cheviman/saturn-chevoz) is how Janus knows that a disc works. It is low-level: it
runs the programs of the two SH-2s, the 68000 and the DSPs instruction by instruction, and it is measured against a
console. `janus run`,
`janus check`, gdb and the MCP server all use it. It comes inside the package: there is nothing else to install.

It is not the console. Where the two are known to differ is in the
[release's notes](https://github.com/cheviman/saturn-fullset/releases/tag/v0.1.0), and the last check is always the
real machine.

## Around Janus

| Project | What it is |
|---|---|
| [saturn-chevoz](https://github.com/cheviman/saturn-chevoz) | the emulator, on its own |
| [saturn-bios](https://github.com/cheviman/saturn-bios) | an open boot ROM, in place of the console's BIOS: [below](#a-bios-of-our-own) |
| [arcade-decomp](https://github.com/cheviman/arcade-decomp) | tools to turn arcade programs into readable C |
| [console-decomp](https://github.com/cheviman/console-decomp) | the same for consoles: the Mega Drive |

### A BIOS of our own

**[saturn-bios](https://github.com/cheviman/saturn-bios)** is an open boot ROM for the Saturn, with none of Sega's code in it:
with it, the emulator needs no BIOS dumped from a console. At power on six cubes fall on the water, and they are its menu:
saves, controllers, a music player and settings, in six languages. It starts discs of every region, the ones Janus makes among them.

| | |
|---|---|
| ![saturn-bios: the menu's cubes](docs/img/saturn-bios-menu.png) | ![saturn-bios: the music player](docs/img/saturn-bios-music.png) |

It runs on chevoz, Ymir, Mednafen and Yabause, and hasn't run on a console yet. To use it, download
[`saturn-bios.bin`](https://github.com/cheviman/saturn-bios/releases) and name it in `emulator.ini`.

**With 0.1.0, not in the window yet:** the chevoz window of Janus 0.1.0 and of chevoz 0.1.0 takes only a BIOS dumped from a
console, and says "Not a Saturn BIOS" of ours. `janus run` without `--window` takes it, and writes the frame it reached as a picture.
The next chevoz takes it in the window too.

## In the works

**In this repository already, for the next release:**

- **Force feedback for wheels:** a library that asks a wheel for a spring, a push or a shake.
- **CDs with a SAROO:** a program started from the SAROO can switch to the console's own drive and play the disc in it.
  On the console, the drive doesn't always answer yet
  ([#909](https://github.com/cheviman/saturn-fullset/issues/909)).
- **Network play:** libnet, with sockets, the NetLink's modem, two consoles joined by a cable, and rollback.
- **Video from the disc** with its sound, in a codec of our own.
- **A 3D model editor** that shows a model beside what the Saturn draws of it.
- **Editors' files:** maps from Tiled and LDtk, sprites from Aseprite.
- **Discs with none of Sega's start-up code**, which start on saturn-bios: `IP_CODE OWN` in `saturn_add_disc`.
- **Japanese text**, code overlays, and gdb on the real console over a serial cable.

**Projects of their own, not public yet:**

- **wheel2saturn:** a Raspberry Pi Pico W that connects a USB wheel to the Saturn's controller port, with force
  feedback ([#1072](https://github.com/cheviman/saturn-fullset/issues/1072)). The board is still to be built.
- **saturn-link:** a USB link between the PC and the console, from common parts.
- **saturn-recomp:** recompiled games, into the Saturn and out of it.
- **saroo-clone:** an open cartridge.

## Made with Janus

Did you make something with Janus? [Tell us](https://github.com/cheviman/saturn-fullset/issues) and it goes here.
You can also put this in your README:

[![Made with Janus](https://img.shields.io/badge/Sega_Saturn-made_with_Janus-2b4c9b)](https://github.com/cheviman/saturn-fullset)
[![Tested on chevoz](https://img.shields.io/badge/tested_on-chevoz-e07a1f)](https://github.com/cheviman/saturn-chevoz)

```
[![Made with Janus](https://img.shields.io/badge/Sega_Saturn-made_with_Janus-2b4c9b)](https://github.com/cheviman/saturn-fullset)
[![Tested on chevoz](https://img.shields.io/badge/tested_on-chevoz-e07a1f)](https://github.com/cheviman/saturn-chevoz)
```

## Where it stands

**0.1.0 is a developer preview**, released on 20-12-2026. It makes discs that run in the emulator and on a real Saturn
through a SAROO. A library's interface may still change before 1.0, and every change is in the
[changelog](CHANGELOG.md). What is known not to work is listed in the
[release's notes](https://github.com/cheviman/saturn-fullset/releases/tag/v0.1.0), and what comes next is in the
[milestones](https://github.com/cheviman/saturn-fullset/milestones).

## Questions

**Does it have any of Sega's code?** No. The libraries are ours or open, and libsgl is written in a
[clean room](docs/cleanroom.md): the side that studies Sega's library writes a specification, and the side that writes
ours reads only that.

**Where do I get a BIOS?** Use [ours](#a-bios-of-our-own), or one dumped from your own console. Janus's package doesn't come with one, and
the emulator needs it.

**Do I need the 4 MB cartridge?** No. A program can use it if it is there.

**How do I run it on my Saturn?** With a SAROO, as [getting started](sdk/GETTING_STARTED.md) shows. The build makes a
`.cue` and an `.iso`.

**Can I sell my game?** Janus is MIT. Some libraries it carries ask for their notice to be kept: see
[License](#license).

## Working on Janus itself

| Folder | What |
|---|---|
| `sdk/` | the libraries, the samples, the project template, the compilers' recipe and the checks |
| `tools/` | the programs that run on the PC: `janus`, discs, assets, the SCU DSP's assembler, compression |
| `emu/` | chevoz, as a submodule: the SDK's checks run on it |
| `spec/` | the clean-room specification of SGL and SBL |
| `docs/` | [the decisions in force](docs/decisions.md), [the research](docs/research.md), [the plan](docs/plan.md) and [the clean room's rules](docs/cleanroom.md) |

[`sdk/README.md`](sdk/README.md) builds the SDK from this repository. The work is in the
[issues, by milestone](https://github.com/cheviman/saturn-fullset/milestones). One rule is above the rest: **the
hardware is the source of truth**. What the real console does wins over any manual or emulator, and what isn't known is
marked, not made up.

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
where it came from in [`sdk/ASSETS.md`](sdk/ASSETS.md). The pictures of games in `docs/img` show their
owners' work and are under none of these licences. libnet carries lwIP, under the 3-clause BSD licence
([`sdk/janus/libnet/lwip/COPYING`](sdk/janus/libnet/lwip/COPYING)): a program built with it gives that notice.
