# player_disc: a disc the player finishes

A game that can't be given whole, because part of it is a ROM: what is given is `player_disc.kit`, with nothing of the ROM,
and a program that makes the disc on the player's computer ([the disc maker](../../../tools/maker/README.md), #1099). Here
the ROM is a made-up one that `make_rom.py` writes, so everything can be tried.

| file | what |
| --- | --- |
| `player_files.txt` | the disc's files that come from the player's, and what writes each |
| `maker/maker.c` | what the program asks for, and the code that turns the ROM into those files |
| `CMakeLists.txt`, `main.c` | the Saturn's half: the kit, the whole disc and the game |
| `levels/first.txt` | a file of this project the ROM is mixed with |

## On the screen

On the computer, a window with a row for each file it asks for, and a button that makes the disc.

On the Saturn, the level of `levels/first.txt` drawn with the ROM's cells, on dark blue: a border, platforms and diamonds.
They are orange and purple, the original's colours, or green on a disc made without `tower.pal`. A tune of 4 seconds made
of the ROM plays over and over from an audio track.

## Building and running

It is a project of its own, built with an installed Janus:

```
py make_rom.py rom
cmake -S maker -B build/maker -DJanus_DIR=<Janus>/share/janus/cmake -DDISC_MAKER_FETCH_SDL=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/maker --config Release
cmake -S . -B build/saturn -G Ninja --toolchain <Janus>/share/janus/cmake/sh2eb-elf.cmake -DJanus_DIR=<Janus>/share/janus/cmake
cmake --build build/saturn --target player_disc_kit
```

Put `build/saturn/player_disc.kit` beside the program under the name `saturn`, and `rom/tower.rom` too, and start it: it
leaves the folder `Tower` with the disc. `rom/tower.pal` is optional, and without it the window says what the disc goes
without.

To build the same disc here, with the ROM: `-DTOWER_ROM=rom/tower.rom -DTOWER_COLOURS=rom/tower.pal
-DTOWER_MAKER=<the program>` in the Saturn's configure, and the target `player_disc_disc`.
[`sdk/tests/player_disc.py`](../../tests/player_disc.py) does all of it and compares the two.

## What to read

| call | what it does here |
| --- | --- |
| `cdfs_path_find()` | finds a file on the disc, and says when an optional one isn't there |
| `cd_block_sectors_read()` | reads it whole |
| `fs_load()` | reads a packed file (`packed` in the list) and unpacks it |
| `cd_block_cdda_play()` | plays the audio track (`track` in the list) |
| `plane_layer_set()` | the cells, the map and the colours of the ROM on a VDP2 plane |
| `notice_stop()` | the screen for a disc that can't be read |

Start at `player_files.txt`, then `maker/maker.c`: `disc_maker_game` says what the program asks for, with the ROM's size and
CRC-32. In the two builds, `disc_maker_add` makes the program for the player, and `saturn_player_files` gives the Saturn's
the same list.

## On the console

Not seen on a console yet. On the emulator, the disc the maker makes and the build's are the same bytes.
