# Compressed files

To pack something on the console, a saved game say, see [packing a saved game](state_pack.md).

libbcl unpacks files the build packed. A packed file takes less of the disc and loads sooner: on a console's own drive
a program of 110,644 bytes took 340 ms packed and 524 ms as it is. The format is LZ4, the fastest of those measured
there.

Name the files under `COMPRESSED`, and the build packs them and links the library:

```
saturn_add_disc(mygame
	SOURCES main.c
	COMPRESSED data/level.bin
)
```

## Loading one

`fs_load` finds the file, reads it, checks it and unpacks it. The CD block has to be started before.

```c
#include <fs_load.h>

static uint8_t level[65536];

bool
level_load(void)
{
	size_t size;

	if (!cd_block_initialized() && (cd_block_init() != 0)) {
		return false;
	}

	const fs_load_status_t status = fs_load("level.bin", level, sizeof level, &size);

	if (status != FS_LOAD_OK) {
		log_error("level.bin: %s", fs_load_status_name(status));
		return false;
	}
	return true;
}
```

It never writes past the size you give. A damaged file is `FS_LOAD_BROKEN`, and a file the build didn't pack is
`FS_LOAD_NOT_PACKED`: it is refused, not copied, so damage can't pass for data.

## When the size isn't known

`fs_load_size` reads the header alone, one sector, and says how much room the file needs.

```c
#include <fs_load.h>
#include <mm/lwram.h>

void *
any_load(const char *path)
{
	size_t size;

	if (fs_load_size(path, &size) != FS_LOAD_OK) {
		return NULL;
	}
	void * const data = lwram_malloc(size);

	if ((data != NULL) && (fs_load(path, data, size, NULL) != FS_LOAD_OK)) {
		lwram_free(data);
		return NULL;
	}
	return data;
}
```

## Data already in memory

A packed file read in the background with `cd_read_start` is unpacked with `fs_unpack`, with the same checks.

```c
#include <fs_load.h>

extern uint8_t packed[];    // the file, whole, as the disc has it
extern size_t packed_bytes;
static uint8_t scenery[65536];

bool
scenery_unpack(void)
{
	return fs_unpack(packed, packed_bytes, scenery, sizeof scenery, NULL) == FS_LOAD_OK;
}
```

## Pictures for VRAM

Unpack to work RAM and copy. The decoder reads back what it wrote, and VRAM is slow to read: into VDP1 VRAM it took
2.7 times what it took into high work RAM.

## Limits and costs

- `fs_load` takes the packed file's size from `malloc` while it works, and gives it back. `FS_LOAD_NO_MEMORY` is that.
- It waits for the drive, as `cd_block_sectors_read` does. A sound that streams from the disc goes on playing.
- `fs_load` reads the one format the build packs with. `bcl.h` has the decoders alone, LZ4 and LZSA2, for data of your
  own.
