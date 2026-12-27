# The files of the disc, in a menu

Lists the root folder of the disc and reads the file that is picked. It is the CD block, the ISO 9660 reader and libmenu
together, in a file of some 200 lines. Ported from libyaul-examples.

## On the screen

The names of the disc's root on blue, and under them how many entries there are. Up and Down move the cursor, and scroll
the list if they are held. A reads the file under it: its size, and its first characters if it is text. A folder says
that it is one, and a file larger than low work RAM says so and isn't read.

## Building and running

In a tree that is configured ([from nothing to a disc](../../README.md#from-nothing-to-a-disc)), the first line makes
`build/sdk/samples/files/files.cue` and the second checks it on the emulator:

```
cmake --build build/sdk --target files_disc
py sdk/tests/files_sample.py build/sdk
```

`files_sample.py` builds discs with 8 and with 154 files, scrolls them and reads the names on the screen.

To look at it by hand, open the `.cue` in the emulator (`janus run --disc <cue> --window`).

## What to read

| call | what it does here |
| --- | --- |
| `cd_block_init()` | starts the drive, before anything is read |
| `cdfs_filelist_root_read()` | reads the root folder's entries |
| `cd_block_sectors_read()` | reads the picked file from its first sector, and returns an error to look at |
| `scroll_menu_update()` | draws the list and calls the program's function for the pad |
| `scroll_menu_action_call()` | does what the entry says |
| `smpc_peripheral_process()` | the pad of this frame |

Start at `_menu_action()`, which has every case a read can end in.

## On the console

Seen on 08-12-2026, through a SAROO: the discs of 8 and of 154 files list every name in the disc's order, scroll to the
end, and read a file's 13 bytes. It was not run from a CD-R on the console's own drive.
