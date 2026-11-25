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

**Status:** founding, 16-11-2026. No code yet. What exists out there and the gaps are in
[`docs/research.md`](docs/research.md); the work, in the repository's issues; the map by stages, in
[`docs/plan.md`](docs/plan.md); the decisions in force, in [`docs/decisions.md`](docs/decisions.md).

---

## The key: leave SGL and reimplement it ourselves

SGL and SBL belong to Sega. Jo Engine and SaturnRingLib, the most used homebrew stacks, **run on top
of SGL**, and a large share of the commercial games link it. As long as that holds, nothing is open
for real.

The way out is a **clean-room SGL on top of Janus**, our library, which is libyaul renamed:

```
game / Jo Engine / SRL / recompilation runtime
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

Folders appear when their work starts.

| folder | what |
|---|---|
| `emu/` | the native LLE debugging emulator, with the MCP server inside |
| `sdk/` | the middle layer and the SGL face, on top of Janus, libyaul renamed (clean side only) |
| `spec/` | the clean-room specification of SGL and SBL (spec side only) |
| `manual/` | the hardware manual (every claim with how it was verified) and the SDK manual |
| `tests/hw/` | hardware test programs, run on the console and in the emulator |
| `tools/` | asset tools: images, models, audio, disc |
| `hardware/` | the serial cable, the SAROO dev firmware, the Wi-Fi cartridge |
| `skill/` | the Claude skill |
| `ports/outrunners/` | the Saturn port of OutRunners |
| `any2saturn/` | static recompilation into the Saturn: other machines' games without decompiling them ([`docs/recomp.md`](docs/recomp.md)) |
| `recomp/` | the recompiler: Saturn games to native executables, on the emulator's core ([`docs/recomp.md`](docs/recomp.md)) |

## Platforms

Windows, Linux and macOS from day one: each change is built and tested on all three (Windows x64,
Linux x64, macOS ARM). One left for later never arrives.

## Supporting it

The SDK, the emulator and the tools are free, and stay free. If you want to support bringing the
Saturn into the 21st century, there is [Patreon](https://www.patreon.com/ChevimanPorts), where
supporters also have a say in what comes next, and
[GitHub Sponsors](https://github.com/sponsors/cheviman): entirely optional, nothing is locked behind
either.

## License

MIT. See [`LICENSE`](LICENSE). **Except `emu/`, which is GPL v2 or later** (see
[`emu/README.md`](emu/README.md)): the emulator is a port of htmlsaturn, which carries GPL code from
EstyJS, Yabause and Mednafen. It is a separate program; the SDK, the tools and the games stay MIT.
The SDK's samples' and tests' assets are CC0 ([`LICENSES/CC0-1.0.txt`](LICENSES/CC0-1.0.txt)), each listed with
where it came from in [`sdk/ASSETS.md`](sdk/ASSETS.md).
