# From a project to its release disc

`janus release` is the last command of a project. It builds the project, checks its disc against what a Saturn asks of
one, runs it in the emulator to the project's own check, and writes the disc's image and the folder a SAROO reads. If
a step fails it stops there and writes nothing.

## Before the first time

The project's check has to exist, because the release is only written when it passes:

```
janus check
janus check --accept
```

The first one leaves the program's frame in `build/check/frame.png`. Look at it, and `--accept` makes it the expected
one ([step 4 of Getting started](../../GETTING_STARTED.md)). Choose a frame that says something about the program: the
template's is a still text, and a game's title screen is a better one.

Then put your own values in the project's `saturn_add_disc`. These are the ones a player or another program sees:

```
saturn_add_disc(mygame
	SOURCES main.c
	IP_TITLE "MY GAME"
	IP_VERSION "V1.000"
	IP_PRODUCT_ID "MYGAME-1"
)
```

## The command

In the project's folder:

```
janus release
```

| step | what it does | when it stops |
| --- | --- | --- |
| 1 | builds the `saturn` preset, configuring it first when `build/saturn` isn't there | the build fails |
| 2 | checks `build/saturn`'s disc against the requirements below, one line each | a line says `FAIL` |
| 3 | runs `janus check` | the frame isn't the expected one |
| 4 | writes `release/<name>/` | the folder has files that aren't a release's |

```
release/mygame/
	disc/              the image: burn it, or give it to an emulator
	saroo/ISO/mygame/  copy it into the ISO folder of the SAROO's SD card
	janus-release.txt  each file's SHA-256, and what the disc was checked against
```

The options:

| option | what |
| --- | --- |
| `--out <folder>` | writes the release there. An earlier release in it is replaced; a folder with other files named `disc` or `saroo` is left as it is |
| `--saroo <name>` | the SAROO folder's name. Without it, the disc's |
| `--config <emulator.ini>` | the BIOS and the emulator of the check, as in `janus check` |
| `--no-build` | takes the disc that is already in `build/saturn` |
| `--disc <cue>` | only step 2, on any disc, and writes nothing |
| `--list` | prints the requirements and their sources |

It exits with 0 when the release was written, 1 when the project or its disc has to change, and 2 when it could not be
asked: no BIOS, no disc, an option it doesn't know.

On a SAROO, give the folder a name whose first letters no other folder of the card has. We saw the SAROO start the
first of several folders that begin the same, whichever one was chosen.

## The requirements

Each one has a source: a page of a hardware manual, or a measurement written in `docs/decisions.md`. The command's
table and this one are compared by a test, and each requirement has a disc that breaks it alone.

| requirement | what it asks | source |
| --- | --- | --- |
| `cue` | the cue's data is track 1, and it names files that are there, by paths relative to it | docs/decisions.md, #178 and #177; a SAROO read such a cue, sdk/README.md, "The sound on a console" |
| `volume` | sector 16 is an ISO 9660 primary volume and every file it names is whole in the image | docs/decisions.md, #440 and #248 |
| `hardware-id` | the IP.BIN starts with "SEGA SEGASATURN " | docs/decisions.md, #440 |
| `security` | the IP.BIN holds the security code | docs/decisions.md, 17-11-2026 and #440 |
| `area` | the areas field names a console, and each one's code is among the first codes, as many as symbols | docs/decisions.md, #39 |
| `ip-size` | the IP.BIN's size is at most 8000H, the disc's 16 first sectors | docs/decisions.md, #440 |
| `first-file` | the root's first entry is the program | docs/decisions.md, #440 and #195 |
| `load-address` | the program fits in high work RAM from 06004000H | docs/decisions.md, #194 and #502; SCU User's Manual, figure 1.3, p. 4 |
| `file-names` | names are A-Z, 0-9 and _, with one '.', up to 31 characters | docs/decisions.md, #248 |
| `audio-tracks` | an audio track is whole sectors of 2352 bytes | docs/decisions.md, #177 |

What isn't there isn't checked, on purpose:

- **The maker, the version, the date, the title, the product ID and the peripherals.** The console's ROM starts a disc
  with any of them blank or wrong (measured, below). They are for people and for programs that list discs.
- **The two stacks and the size to read.** The ROM starts the program whole with any value in them, the stacks at 0 and
  a size of 800H included. Your program's stack is set by its own start code, not by the disc.
- **How the program behaves.** That is the project's check, and yours on a console.
- **A CD-R.** An unmodified console doesn't start a burned disc. The ring that says a disc is an original is pressed,
  and no image has it.

## When a line fails

A disc from `saturn_add_disc` keeps all of them, so a line that fails is usually one of these:

- `load-address`: the program is larger than high work RAM. The message says by how many bytes. Move data to low work
  RAM with `LOW_WORK_RAM`, or parts of the program to overlays.
- `area`: an IP.BIN from somewhere else, or areas changed in the image after the build.
- `audio-tracks` and `cue`: a cue edited by hand.
- `first-file`: a disc made with another program, whose first file by name isn't the one to start.

A line with `-` wasn't asked: it needs one that failed above it.

## What was measured

The BIOS is the console's own program, and in the emulator it is what decides whether a disc starts. A sample's disc was
changed in one place at a time and started with the American BIOS (1.01a) on 26-12-2026. "Starts" is the program's
picture, dot for dot, 1,200 frames after the power.

| changed | it starts |
| --- | --- |
| the first or the last character of "SEGA SEGASATURN " | no |
| one bit of the security code, at its start, its middle or its end | no |
| no area; Japan's alone on an American console; the areas in lower case | no |
| one bit of America's area code, or of Europe's, in a disc that names both | no |
| the IP.BIN's size: 0, FFFH, 1000H, 8000H | yes |
| the IP.BIN's size: 8001H, 10000H | no |
| the address the program goes to: 0, 00200000H, 06003000H, 06010000H, for one linked at 06004000H | no |
| the size to read: 800H, half the program, all of it, more than it | yes |
| a stack at 0, in no memory, at an odd address | yes |
| another file in the first one's place | no |
| the program with another name | yes |
| no volume in sector 16 | no |
| the volume's size at 1 sector, its path tables' places at 0 | yes |
| the maker, the product, the version, the date, the device, the peripherals, the title | yes |

What starts with any value isn't a requirement. This is one BIOS in an emulator. //? The Japanese and European ones, and a
console, were asked about the areas only ([the IP.BIN](../../README.md#the-ipbin)) or not at all.

`sdk/tests/release.py --boot` runs the main cases again on the disc `janus release` writes.
