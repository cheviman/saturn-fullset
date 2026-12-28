# The disc maker

A game made of a ROM can't be given with the ROM in it. What is given is the game's Saturn programs and a small program
that finishes the disc on the player's computer, with a ROM of their own. This folder is that program, for any game: a
window (or a command line) that looks for the player's files, tells them what is missing or wrong, writes the disc's files
from theirs and makes the image. A game gives a declaration and the function that turns the ROM into the disc's files.

It is C, one program for each of Windows, macOS and Linux, and nothing it reads or writes leaves the player's computer.
[`sdk/samples/player_disc`](../../sdk/samples/player_disc/README.md) is a whole small game that uses it.

## What a game writes

**The list**, one file for the maker and for your own Saturn build: each file of the disc's root that comes from the
player's, and what writes it.

```
# player_files.txt
TOWER.ROM     copy {rom}
TILES.BIN     tiles {rom}
MAP.BIN       map {rom} levels/first.txt
MUSIC.BIN     music {music}
```

- `{rom}` is the path of an input, by its id. `{work}` is the folder the maker works in.
- `copy` puts a file on the disc as it is. Any other line is given to your `write` function, with the path to write last.
- `packed` before the rest is a file of the build's `COMPRESSED`: it is written as any other and then packed for
  `fs_load()`, with the source `satpack` uses, so the bytes are the build's.
- `track` before the rest is an audio track of the player's (`PLAYER_TRACKS`), named by the file name of its source in
  `AUDIO_TRACKS`: what writes it gives 16-bit stereo samples at 44,100 Hz, little-endian, or a WAV of them. A track left
  out for an input the player doesn't have is 4 seconds of silence, so the others keep their numbers.
- A word with a `/` that is a file of your project goes inside the program: the player needs nothing else.
- A line that names an optional input the player doesn't have is left out of the disc.

**The declaration**, `disc_maker_game` ([disc_maker.h](disc_maker.h) has every field):

```c
#include "disc_maker.h"

static const char *const rom_names[] = { "tower.zip", "tower.rom", NULL };
static const disc_maker_file_t rom_files[] = { { "tower.rom", 1048576, 0x8a1f03c2 } };

static const disc_maker_input_t inputs[] = {
	{ .id = "rom", .label = "Tower's ROM (tower.zip)", .names = rom_names, .files = rom_files, .file_count = 1,
		.advice_missing = "Put tower.zip beside this program, or drop it on this window",
		.advice_wrong = "It has to be the World version" }
};

/* argv: the program, the line's options, the path to write; what it prints last is what the player reads if it fails */
static int write_file(int argc, char **argv);

const disc_maker_game_t disc_maker_game = {
	.title = "Tower Saturn", .about = "The Sega Saturn's disc, made of your own ROM",
	.disc = "Tower", .programs = "saturn",
	.inputs = inputs, .input_count = 1,
	.room_mb = 200, .takes = "a few minutes", .write = write_file
};
```

A file is known by its size and its CRC-32. In a .zip it may have any name, so a set from any collection is recognised, and
one that isn't it is said before any work, by the name of the file that is wrong.

Each file is written by the program started again, several at a time. So `write` may keep its state in globals, as most
converters do, and one that crashes is a message and not a closed window. `prepare`, once before them, is for work they
share: it leaves its files in the work folder, and the lines read them by `{work}`. When that work
has to be done in processes of its own too (effects recorded one by one), `prepare` calls `disc_maker_run()`
(`disc_maker.h`): the program again for each set of options, several at a time, counted in the window, and the failed
run's last line comes back as the message.

**The build**, with an installed Janus and the PC's compiler:

```cmake
cmake_minimum_required(VERSION 3.21)
project(tower_maker LANGUAGES C)
find_package(Janus REQUIRED COMPONENTS disc)
disc_maker_add(tower_maker NAME "Tower Saturn" LIST ../player_files.txt SOURCES maker.c VERSION 1.0)
```

```
cmake -S maker -B build/maker -DJanus_DIR=<Janus>/share/janus/cmake -DDISC_MAKER_FETCH_SDL=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/maker --config Release
```

`DISC_MAKER_FETCH_SDL` downloads SDL 3's source, checks its SHA-256 and builds the window's part of it into the program.
`DISC_MAKER_SDL_SOURCE` takes a source folder you already have. With neither and no SDL 3 installed, the program has no
window and works from its console. For a Windows program that needs nothing installed, add
`-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded`; for a Mac's of both processors,
`"-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"`.

**The same files in the Saturn's build**, so that what you test is what the player gets:

```cmake
saturn_player_files(paths names LIST player_files.txt WRITER "${TOWER_MAKER}" --write INPUTS "rom=${TOWER_ROM}"
	PACKED packed TRACKS tracks track_names)
saturn_add_disc(tower SOURCES main.c FILES ${paths} COMPRESSED ${packed} AUDIO_TRACKS ${tracks}
	PLAYER_FILES ${names} PLAYER_TRACKS ${track_names})
```

`PACKED` and `TRACKS` are needed only by a list that has such lines. A track that isn't the player's is written by hand in
`AUDIO_TRACKS`, in the order the disc numbers them.

`tower_kit` builds what goes in the package, `tower.kit`, and needs no ROM. `tower_disc` builds the disc, with yours.

## What the player gets

```
py pack_disc_maker.py --title "Tower Saturn" --kit build/saturn/tower.kit --readme README.txt --out dist/tower-1.0.zip
	--windows <the .exe> --macos <the program> --linux <the program> --licences licences
```

It makes one .zip with the program for each computer, the folder `saturn` (the kit) and the licences, and stops if the kit
has any file or audio track that comes from the player's, if one of its own is missing or cut, or if it has one that
`image.txt` doesn't list. The kit lists each of its files with its size and CRC-32 (`image.txt`), and the maker checks them all before it starts, so a package half unzipped is named
rather than made into a disc that fails on the console. [README.player.txt](README.player.txt) is a model for the README.txt.
`licences` needs Janus's (MIT), SDL 3's (zlib, `LICENSE.txt` in its source), Kenney Mini's (CC0, the window's letters) and
LZ4's (BSD-2-Clause, `share/janus/pack/LICENSE.lz4`: the program carries its compressor).

The disc is made in `<disc>.making`, beside where it goes, and takes the place of the one before only when it is whole. A
run that fails or is closed in the middle leaves the old disc as it was, and the next run clears what was left.

From a console, every input is an option by its id: `"Tower Saturn" --rom tower.zip --out <folder>`.
`../disc/check_disc.py <cue> <folder>` reads a disc back and compares each file with the folder it was made from.

## Checked

[`tools/tests/disc_maker_test.py`](../tests/disc_maker_test.py) builds a made-up game's maker and its kit, with no Saturn,
and reads the disc back with a reader of its own; a wrong ROM, a set or a kit with a file missing, a run that fails and one
cut in the middle must each leave the old disc and say what happened. With `--sdl` it draws the window's states to pictures.
[`sdk/tests/player_disc.py`](../../sdk/tests/player_disc.py) builds the sample with an installed Janus and compares the
disc the maker makes with the build's, byte for byte.

From OutRunners Saturn's disc maker, by the same author, who gives it here under this repository's MIT licence. The
window's letters are Kenney Mini, from Kenney Fonts (CC0).
