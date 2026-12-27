# Glossary

The words the manual uses, one line each, with the page that goes on from there.

## The console

| word | what it is |
| --- | --- |
| master, slave | the two SH-2 processors. Your program starts on the master; the slave takes [jobs](cpus.md) |
| SH-2 | the Saturn's CPU, an SH7604. It has no unit for floating point, so games use [fixed point](gamemath.md) |
| cache-through | a second address of the same memory, `0x20000000` higher, that skips the CPU's cache. It is how one CPU sees what the other just wrote ([both SH-2](cpus.md)) |
| high work RAM | the 1 MB at `0x06000000`. The program is in it from `0x06004000` up, with its variables and `malloc`'s memory |
| low work RAM | the other 1 MB, at `0x00200000`. The SCU's DMA can't read or write it ([start and memory](system.md)) |
| SCU | the chip between the CPUs and everything else: it copies memory by itself (DMA), has a processor of its own (the DSP) and gives the CPUs their interrupts |
| VDP1 | the chip that draws sprites and polygons, from a list of commands, into a frame buffer ([the screen by hand](video.md)) |
| VDP2 | the chip that makes the picture: its own planes, the VDP1's frame buffer and the colours, in order of priority |
| NBG0 to NBG3, RBG0, RBG1 | the VDP2's planes: four that scroll, and two that also turn |
| CRAM | colour RAM, 4 KB in the VDP2: the palettes |
| VRAM | video memory: 512 KB for each VDP. Pictures have to be in it before they show |
| SCSP | the sound chip, with 32 voices and 512 KB of memory of its own ([sound](sound.md)) |
| the 68000 | the processor beside the SCSP. It runs the sound driver, so music goes on whatever the SH-2s do |
| SMPC | the chip that reads the pads and the clock, and turns the other processors on and off |
| CD block | the drive and its own computer: 200 buffers of a sector each, asked with commands ([files](files.md)) |
| V-blank | the time between one picture and the next, when the VDPs' memory can be changed without it showing |
| field | one picture sent to the TV: 60 a second in America and Japan, 50 in Europe |
| BIOS | the program in the console's ROM. It shows the logo, checks the disc and starts your program |

## The disc

| word | what it is |
| --- | --- |
| IP.BIN | the disc's first 32 KB: its title, its areas, and where the program goes. The build writes it ([its fields](../../README.md#the-ipbin)) |
| area | the part of the world a console is from: J, T, U or E. A disc names the ones it is for ([release](release.md)) |
| cue | a text file that lists a disc's tracks and the files they are in. It is what an emulator, a burner or a SAROO opens |
| track | a piece of a disc: the first has the files, the others are sound the drive plays by itself ([sound](sound.md)) |
| SAROO | a cartridge that gives the console discs from an SD card ([getting started](../../GETTING_STARTED.md)) |
| RAM cartridge | 1 or 4 MB more memory, in the cartridge slot ([start and memory](system.md)) |

## Janus

| word | what it is |
| --- | --- |
| Janus | this SDK: the libraries, the tools and the build |
| libjanus | the library under the others: the console's chips, one header each |
| libsgl | SGL's names over Janus's libraries, for a game that was started with SGL ([the port](porting.md)) |
| SGL | Sega's own library of the time. Janus has nothing of it |
| chevoz | the emulator the SDK uses. It runs the console's chips one by one, with the console's own BIOS |
| the native | chevoz again, in the measurements: what runs on your computer's processor and not in a browser |
| headless | chevoz with no window: `janus run` and `janus check` use it, and it writes the picture to a file |
| the expected frame | the picture `janus check` compares your program's with, `check/expected.png` in a project |
| MCP | how an assistant program speaks to the emulator: breakpoints, memory, pictures ([debugging](../../template/.claude/skills/janus/reference/debugging.md)) |
| crash screen | what the console shows when a program fails: where it was and who called it ([debugging](../../template/.claude/skills/janus/reference/debugging.md)) |
| asset | a picture, a map, a model or a sound of yours, that the build turns into what the console reads ([the assets](../../README.md#the-assets)) |
| `fix16_t` | a number with 16 bits before the point and 16 after ([gamemath](gamemath.md)) |
| LTO | the linker's last pass over the whole program, which joins and drops functions |
| probe | a small program that asks the console one question, whose answer we write down ([what it said](../../README.md#the-console-probes)) |
