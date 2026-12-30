# Packing a saved game

The internal backup memory has 32 KB, and a game's state can take five times that. libbcl has two packers that run on the
console, on either SH-2, in memory the program gives them: `state_pack.h`, slow and strong, and `bcl_lz4_compress`, quick.

## Which one

Janus has three. The third, `save_pack.h` of libjanus, takes a saved game record by record:

- **A state made of records of a few sizes, or one that is never whole in memory: `save_pack`.** It tells each byte against
  the last record of the same size, in 53,248 bytes of work that may be video memory. 196,533 bytes of records take 0.80 s
  to pack and 0.60 to unpack on the emulator.
- **Maps: `state_pack`.** It sees the row above and the other maps at the same cell. The 128 KB below take 11,315 bytes with
  it and 21,624 with `save_pack`, each row a record.
- **If `save_pack` fits, it is the one to use**: it takes a quarter of the memory, and less time for each byte in what was
  measured (its own records, not these maps).

The two of libbcl:

Measured on the emulator, not on a console, on the 128 KB map of the test (eight grids of 128x128 bytes), in high work
RAM:

| | bytes | to pack | to unpack | memory it works in |
| --- | --- | --- | --- | --- |
| as it is | 131,072 | | | |
| `bcl_lz4_compress` | 45,306 | 0.19 s | 0.06 s | 8 KB, none to unpack |
| `state_pack` | 11,315 | 4.22 s | 4.03 s | 216 KB, both ways |

And on 74 real states of a game, 168 KB each, in grids and tables of records:

| | mean | largest |
| --- | --- | --- |
| `bcl_lz4_compress` | 49,980 | 77,666 |
| `save_pack`, each row a record | 32,072 | 48,792 |
| `state_pack` | 22,008 | 34,382 |
| `save_pack`, without five grids that the game works out again | 27,665 | 42,613 |
| `state_pack`, without those five | 18,039 | 28,695 |

- **`state_pack` for what has to fit in the backup memory.** Its time goes by what it can't foretell: a map with long
  equal stretches takes less than those 4 seconds for 128 KB, and bytes at random, the worst there is, take 16.5 and come
  out 405 bytes larger. Show that the game is saving.
- **`bcl_lz4_compress` for what has to be quick**, or stays in memory: a level left behind, a rewind, a cartridge's
  backup memory.
- **What the game can work out again needn't be saved at all.** In that game it was a fifth of the packed size.

## A state

Describe the state once, in one function, and call it to pack and to unpack.

```c
#include <state_pack.h>

typedef struct {
	uint16_t x, y, health, owner;
} unit_t;

static uint8_t terrain[128 * 128];
static uint8_t building[128 * 128];
static uint8_t traffic[64 * 64];
static unit_t units[150];

static const state_pack_grid_t terrain_grid = { .cells = terrain, .width = 128, .height = 128 };
static const state_pack_grid_t building_grid = {
	.cells = building, .width = 128, .height = 128,
	.others = { &terrain_grid }                     // what is built depends on the ground
};
static const state_pack_grid_t traffic_grid = {
	.cells = traffic, .width = 64, .height = 64,
	.type = STATE_PACK_CELLS_AMOUNTS,               // quantities, not names of things
	.others = { &building_grid }                    // a grid may be finer than the one it helps
};

static void
state_code(state_pack_t *pack)
{
	state_pack_grid_code(pack, &terrain_grid);
	state_pack_grid_code(pack, &building_grid);
	state_pack_grid_code(pack, &traffic_grid);
	state_pack_records_code(pack, units, sizeof units, sizeof(unit_t), sizeof(uint16_t));
}

static uint8_t work[STATE_PACK_WORK_SIZE];

size_t
state_save(uint8_t *packed, size_t room)
{
	state_pack_t * const pack = state_pack_write_start(work, packed, room);

	state_code(pack);
	return state_pack_end(pack);                    // 0: it doesn't fit in room
}

bool
state_load(const uint8_t *packed, size_t size)
{
	state_pack_t * const pack = state_pack_read_start(work, packed, size);

	if (pack == NULL) {
		return false;                           // damaged: the state is as it was
	}
	state_code(pack);
	return state_pack_end(pack) != 0;
}
```

The packed bytes go to the backup memory with `save_write` ([files](files.md#saves)).

What makes it smaller:

- **`others`**: the grids that tell something of this one, the one that tells most first. They must have been given before.
- **One grid for each thing.** Bytes that alternate between two things pack better as two grids: `cell_step` is 2 for
  the upper bytes of 16-bit cells, and `cells` starts at one or the other.
- **`type`**: try both on your data where you doubt.
- **`record_size`**: a field is foretold from the same one in the record before.

## While the game goes on

Nothing in it touches the machine, so it can be a job of the slave, with the master drawing. The state must not change
until it ends.

```c
#include <janus.h>
#include <state_pack.h>

typedef struct {
	uint8_t packed[28 * 1024];
	size_t size;
} saving_t;

extern void state_code(state_pack_t *pack);
static uint8_t work[STATE_PACK_WORK_SIZE];
static saving_t saving;

static void
saving_run(void *arg)
{
	saving_t * const to = arg;

	cpu_cache_purge();                              // the slave sees what the master wrote
	state_pack_t * const pack = state_pack_write_start(work, to->packed, sizeof to->packed);

	state_code(pack);
	to->size = state_pack_end(pack);
}

cpu_job_id_t
saving_start(void)
{
	const cpu_job_t job = {
		.run = saving_run, .arg = &saving, .out = &saving, .out_size = sizeof saving, .where = CPU_JOB_SLAVE
	};

	return cpu_jobs_post(&job);                     // cpu_jobs_done() says when; cpu_jobs_init() was called
}
```

Unpacking on the slave is the same, with the state itself in the master's old cache: call `cpu_cache_purge()` on the
master after it.

## LZ4

```c
#include <bcl.h>

static uint16_t lz4_work[BCL_LZ4_COMPRESS_WORK_SIZE / 2];
static uint8_t room_left[16 * 1024];                    // the room the player just left
static uint8_t packed[BCL_LZ4_COMPRESS_BOUND(sizeof room_left)];
static int32_t packed_size;

void
room_keep(void)
{
	packed_size = bcl_lz4_compress(room_left, packed, sizeof room_left, sizeof packed, lz4_work);
}

bool
room_back(void)
{
	return bcl_lz4_decompress(packed, room_left, (uint32_t)packed_size, sizeof room_left) == (int32_t)sizeof room_left;
}
```

The block has no size and no sum in it: the program keeps its size, and adds a sum where it can be damaged.

## Limits

- `state_pack_read_start` checks a CRC-32 of the whole before it writes anything, so a damaged save is refused with the
  state untouched. Neither packer reads or writes past the sizes it is given.
- A save is read by the description that packed it. One with another grid, another size or another order gives 0 at
  `state_pack_end`, and the state is then no state at all: keep a version of your own beside the save if the description
  may change.
- A PC packs the same bytes and reads the console's. For that, `value_size` says how long the numbers of a record are.
