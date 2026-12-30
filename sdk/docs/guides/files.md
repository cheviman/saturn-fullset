# Files and saving

A disc's files are read with C's own `fopen`, or by sectors when a large one must come in one run or while the game
goes on. The disc can only be read. What the player keeps is a save, in the console's backup memory or in a cartridge.

Files go on the disc from `CMakeLists.txt`, one by one or a whole folder:

```
saturn_add_disc(mygame
	SOURCES main.c
	FILES data/title.bin
	FOLDERS levels
)
```

## A small file

The path is the one the build put on the disc, with its case: `"title.bin"`, `"levels/one.bin"`. Opening the first
file starts the CD block.

```c
#include <stdio.h>

static uint8_t title[16384];

size_t
title_load(void)
{
	FILE * const file = fopen("title.bin", "rb");

	if (file == NULL) {
		return 0; // not on the disc: errno is ENOENT
	}
	const size_t bytes = fread(title, 1, sizeof title, file);

	fclose(file);
	return bytes;
}
```

Up to 8 files are open at once. Each holds 2,048 bytes of the heap, its sector buffer, from `fopen` or `open` until it
is closed (`fopen` takes its own `FILE` there too): a program that takes the whole heap for itself leaves that much for
its files, or opens them first. With no room for one, `open` gives -1 with `errno`
`ENOMEM`, and `fopen` `NULL`. Like `malloc`, open and close
files from one CPU, outside interrupts.

`fread` waits for the drive. On a console's own drive a read elsewhere on the disc took about 113 ms to start and 7.7
ms a sector, so load between scenes, and in few files read from start to end.

## A large file, in one run

`cdfs_path_find` gives where a file starts and its size. `cd_block_sectors_read` then reads it straight into memory.
It returns 0 when it is all there.

```c
static bool
file_read(const char *path, void *buffer, uint32_t capacity)
{
	cdfs_path_entry_t entry;

	if (!cd_block_initialized() && (cd_block_init() != 0)) {
		return false; // no disc, or the drive's tray is open
	}
	if (cdfs_path_find(path, &entry) != 0) {
		return false; // no such file
	}
	if ((entry.type != CDFS_ENTRY_TYPE_FILE) || (entry.size > capacity)) {
		return false;
	}
	return cd_block_sectors_read(entry.starting_fad, buffer, entry.size) == 0;
}
```

## While the game goes on

`cd_read_start` queues a read and returns at once. The sectors come in between the frames' own work, and
`cd_read_update`, called once a frame, tells which reads ended. Find the file while the game loads: `cdfs_path_find`
waits for the drive. The buffer may be in work RAM, the cartridge, sound RAM, the VDP2's VRAM or colour RAM, or the VDP1's
VRAM (`cd-block/read.h` has the rules of each), and not in the VDP1's frame buffer.

```c
extern cdfs_path_entry_t next_level;     // cdfs_path_find's, from the loading screen
static uint8_t level_data[64 * 2048];    // whole sectors of 2048 bytes
static cd_read_t level_read;

void
next_level_ask(void)
{
	level_read = (cd_read_t){
		.fad = next_level.starting_fad,
		.length = next_level.size,
		.buffer = level_data
	};
	if (cd_read_start(&level_read) != CD_READ_OK) {
		log_error("the next level can't be read now"); // a sound plays from the disc
	}
}

bool
next_level_ready(void)
{
	cd_read_update();
	return level_read.state == CD_READ_STATE_DONE;
}
```

`CD_READ_STATE_FAILED` is the other end, and `cd_read_wait` stops and waits when the game can't go on without the
data. While a read is queued, leave the drive alone: no audio track and no `cd_block_init`.

## Saves

A state too large for the backup memory is packed first, by `save_pack.h` or `state_pack.h`:
[packing a saved game](state_pack.md) says which.

A save is a name, up to 10 characters of comment and the game's bytes. The library needs 24 KB while it works, and
each call says how it ended.

```c
#include <save.h>

typedef struct {
	uint32_t version;
	uint32_t level;
	uint32_t score;
} progress_t;

static save_work_t save_work;

save_status_t
progress_save(const progress_t *progress)
{
	save_init(&save_work);

	save_status_t status = save_write(SAVE_DEVICE_INTERNAL, "MYGAME_01", "PROGRESS", BUP_LANG_ENGLISH,
	    progress, sizeof *progress, true);

	if (status == SAVE_OK) {
		status = save_verify(SAVE_DEVICE_INTERNAL, "MYGAME_01", progress);
	}
	return status;
}

save_status_t
progress_load(progress_t *progress)
{
	size_t bytes = 0;

	save_init(&save_work);

	const save_status_t status = save_read(SAVE_DEVICE_INTERNAL, "MYGAME_01", progress, sizeof *progress, &bytes);

	if ((status == SAVE_OK) && ((bytes != sizeof *progress) || (progress->version != 1))) {
		return SAVE_BROKEN; // another version of the game wrote it
	}
	return status;
}
```

Tell the player what they can do something about:

| status | what to say |
| --- | --- |
| `SAVE_NOT_FOUND` | no saved game: start a new one |
| `SAVE_NO_SPACE` | the memory is full: delete a file in the console's own screen, or use a cartridge |
| `SAVE_NOT_CONNECTED` | no cartridge in the slot |
| `SAVE_UNFORMATTED` | ask before `save_format`: it erases everything on it |
| `SAVE_BROKEN` | the file is damaged |

`save_status_string` gives the others in words. A write takes its date from the console's clock, which arrives with
the pads: call `input_init` first and `input_update` once a frame, or it ends in `SAVE_NO_CLOCK`.

## Limits and costs

- `fopen` only reads: a mode that writes gives `NULL` with `EROFS`. Up to 8 files are open at once.
- A sector is 2,048 bytes. A 2x drive gives 150 a second, 2.5 a frame.
- Reading in the background is refused while a sound streams from the disc, and the reverse.
- A save's name is 1 to 11 characters. The console's own memory is 32 KB for every game together.
- A SAROO reads several times faster than the console's drive. Loading times measured on one aren't a disc's.
