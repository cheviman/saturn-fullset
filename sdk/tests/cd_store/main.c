/**
 *    Name:         main.c
 *    Description:  A store of a file's chunks (cd-block/store.h, #1222) read while the program runs. CHUNKS.BIN is
 *                  CHUNKS chunks of 8 KB, each longword saying its chunk and its place in it, and the store has PLACES
 *                  places, fewer. Built once for each memory the places are in (CDST_MEMORY) and once for each control
 *                  (CDST_NEWEST, CDST_COMING: the store's source changed at configure time, CMakeLists.txt).
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    What is checked, each a line "case <name> <good> <bad>" on the master's SCI (and the screen):
 *      walk     pictures at 30 a second over a view that moves and jumps: every chunk given holds what it says, and
 *               what was given in a picture is still there at the end of the next
 *      ahead    chunks read ahead fill the empty places and drop nothing
 *      wait     chunks waited for are there; more than there are places are not all
 *      files    two files at once, and one that takes another's place while it is read
 *      refused  a file past the disc's end fails, is counted and doesn't stop the wait
 *      rest     the drive is let go and the chunks kept are whole
 *    and "late <late> <pictures>": the pictures of the walk that took more than two fields.
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define MEMORY_LOW		1
#define MEMORY_CART		2
#define MEMORY_BOTH		3

#define CHUNK			0x2000U		// four sectors
#define CHUNK_LONGS		(CHUNK / 4)
#define CHUNKS			128U		// of CHUNKS.BIN, cd_store.py's
#define PLACES			24U
#define SECTORS_A_CHUNK		(CHUNK / CDFS_SECTOR_SIZE)
// Low work RAM from 256 KB on: the program's and Janus's own are below.
#define LOW_AT			LWRAM(0x40000)
// The longwords of a chunk that are looked at: its first, one every STEP and its last.
#define STEP			127U

#define WALK_PICTURES		600U
#define VIEW			8U		// chunks in view
#define ADVANCE			8U		// pictures a chunk the view moves on
#define JUMP			150U		// pictures between jumps
#define SETTLE			90U		// pictures a view that stopped has to arrive
#define GIVEN_MAX		48U

typedef struct given {
	const uint32_t *at;
	uint32_t chunk;			// of CHUNKS.BIN
} given_t;

static cd_store_t _store;
static cd_store_place_t _places[PLACES];
static cd_store_range_t _ranges[16];
static uint16_t _maps[3][CHUNKS];
static given_t _given[2][GIVEN_MAX];		// this picture's and the one before
static uint32_t _given_count[2];
static uint32_t _now;				// which of the two is this picture's
static uint32_t _base[3];			// the chunk of CHUNKS.BIN each slot's chunk 0 is
static uint32_t _good, _bad;
static uint32_t _kept_bad;
static volatile uint32_t _fields;

static void
_vblank_in(void *work __unused)
{
	_fields++;
}

static void
_print(const char *line)
{
	printf("%s", line);
	dbgio_puts(line);
	dbgio_flush();
}

static bool
_whole(const uint32_t *at, uint32_t chunk)
{
	for (uint32_t i = 0; i < CHUNK_LONGS; i += STEP) {
		if (at[i] != ((chunk << 16) | i)) {
			return false;
		}
	}
	return at[CHUNK_LONGS - 1] == ((chunk << 16) | (CHUNK_LONGS - 1));
}

#define _check(good)	_check_at((good), __LINE__)

static void
_check_at(bool good, int line)
{
	if (good) {
		_good++;
	} else {
		// The first of a case say where.
		if (++_bad <= 3) {
			char text[32];

			snprintf(text, sizeof(text), "bad line %d\n", line);
			_print(text);
		}
	}
}

static void
_case(const char *name)
{
	char line[64];

	snprintf(line, sizeof(line), "case %s %lu %lu\n", name, (unsigned long)_good, (unsigned long)_bad);
	_print(line);
	_good = 0;
	_bad = 0;
}

// Asks for a slot's chunk; one that is there must be the one asked for, and is remembered.
static bool
_get(uint32_t file, uint32_t chunk)
{
	const uint32_t * const at = cd_store_get(&_store, file, chunk);

	if (at == NULL) {
		return false;
	}
	_check(_whole(at, _base[file] + chunk));
	if (_given_count[_now] < GIVEN_MAX) {
		_given[_now][_given_count[_now]++] = (given_t){ .at = at, .chunk = _base[file] + chunk };
	}
	return true;
}

// What was given in this picture and the one before is where it was.
static void
_kept_check(void)
{
	for (uint32_t list = 0; list < 2; list++) {
		for (uint32_t i = 0; i < _given_count[list]; i++) {
			if (!_whole(_given[list][i].at, _given[list][i].chunk)) {
				_kept_bad++;
			}
		}
	}
}

static void
_given_forget(void)
{
	_given_count[0] = 0;
	_given_count[1] = 0;
}

static uint32_t _picture_from;

static void
_picture_begin(void)
{
	cd_read_update();
	cd_store_update(&_store);
	_now ^= 1;
	_given_count[_now] = 0;
}

// The picture's work is done: the reads have what is left of its two fields. Returns whether it was late.
static bool
_picture_end(void)
{
	_kept_check();
	cd_read_idle();

	const bool late = (_fields - _picture_from) >= 2;

	while ((_fields - _picture_from) < 2) {
	}
	_picture_from = _fields;
	return late;
}

static void
_pictures(uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		_picture_begin();
		(void)_picture_end();
	}
}

static void
_file(uint32_t slot, const cdfs_path_entry_t *entry, uint32_t base, uint32_t chunks)
{
	_base[slot] = base;
	_given_forget();
	_check(cd_store_file_set(&_store, slot, entry->starting_fad + (base * SECTORS_A_CHUNK), chunks,
	    _maps[slot]) == 0);
}

static void
_walk(void)
{
	uint32_t at = 0;
	uint32_t late = 0;
	uint32_t whole_views = 0;
	uint32_t seed = 12345;

	_picture_from = _fields;
	for (uint32_t picture = 0; picture < WALK_PICTURES; picture++) {
		_picture_begin();
		if ((picture % JUMP) == (JUMP - 1)) {
			seed = (seed * 1103515245U) + 12345U;
			at = (seed >> 16) % (CHUNKS - VIEW);
		} else if ((picture % ADVANCE) == (ADVANCE - 1)) {
			at = (at + 1) % (CHUNKS - VIEW);
		}

		uint32_t there = 0;

		for (uint32_t i = 0; i < VIEW; i++) {
			there += _get(0, at + i) ? 1 : 0;
		}
		whole_views += (there == VIEW) ? 1 : 0;
		late += _picture_end() ? 1 : 0;
	}

	// The view stops: all of it arrives.
	for (uint32_t picture = 0; picture < SETTLE; picture++) {
		_picture_begin();

		uint32_t there = 0;

		for (uint32_t i = 0; i < VIEW; i++) {
			there += _get(0, at + i) ? 1 : 0;
		}
		_check((picture < (SETTLE - 1)) || (there == VIEW));
		(void)_picture_end();
	}

	// How long one chunk far from the drive takes, in pictures.
	uint32_t alone = 0;

	for (; alone < SETTLE; alone++) {
		_picture_begin();

		const bool there = _get(0, (at + 60) % CHUNKS);

		(void)_picture_end();
		if (there) {
			break;
		}
	}
	_check(alone < SETTLE);

	cd_store_stats_t stats;

	cd_store_stats_get(&_store, &stats);
	// Chunks have made room for others.
	_check(stats.dropped > 0);
	_check(_kept_bad == 0);
	_case("walk");

	char line[128];

	snprintf(line, sizeof(line), "late %lu %u\n", (unsigned long)late, WALK_PICTURES);
	_print(line);
	snprintf(line, sizeof(line), "figures %lu %lu %lu %lu %lu %lu views %lu alone %lu\n", (unsigned long)stats.places,
	    (unsigned long)stats.taken, (unsigned long)stats.read, (unsigned long)stats.dropped,
	    (unsigned long)stats.missed, (unsigned long)stats.failed, (unsigned long)whole_views,
	    (unsigned long)alone);
	_print(line);
}

static void
_ahead(const cdfs_path_entry_t *entry)
{
	cd_store_stats_t before, after;

	cd_store_rest(&_store);
	_file(0, entry, 0, CHUNKS);
	for (uint32_t i = 0; i < VIEW; i++) {
		(void)_get(0, 100 + i);
	}
	_check(cd_store_wait(&_store, false, 0));
	cd_store_stats_get(&_store, &before);
	_check(before.taken == VIEW);
	// More than there are places: the empty ones are filled and no more.
	_check(cd_store_ahead(&_store, 0, 0, 64));
	_check(!cd_store_ahead(&_store, 0, CHUNKS - 1, 2));
	_pictures(200);
	cd_store_stats_get(&_store, &after);
	_check(after.taken == PLACES);
	_check(after.dropped == before.dropped);
	_check(after.left == (64 - (PLACES - VIEW)));
	for (uint32_t i = 0; i < VIEW; i++) {
		_check(cd_store_look(&_store, 0, 100 + i) != NULL);
	}
	for (uint32_t i = 0; i < (PLACES - VIEW); i++) {
		const uint32_t * const at = cd_store_look(&_store, 0, i);

		_check(at != NULL && _whole(at, i));
	}
	cd_store_ahead_clear(&_store);
	// And with the waiting call: it ends with no empty place left to fill.
	_file(0, entry, 0, CHUNKS);
	_check(cd_store_ahead(&_store, 0, 0, 64));
	_check(cd_store_wait(&_store, true, 0));
	cd_store_stats_get(&_store, &after);
	_check(after.taken == PLACES);
	_check(after.left == (64 - PLACES));
	cd_store_ahead_clear(&_store);
	_case("ahead");
}

static void
_wait(const cdfs_path_entry_t *entry)
{
	_file(0, entry, 0, CHUNKS);
	for (uint32_t i = 0; i < 20; i++) {
		(void)_get(0, i * 3);
	}
	_check(cd_store_wait(&_store, false, 0));
	for (uint32_t i = 0; i < 20; i++) {
		_check(_get(0, i * 3));
	}
	// More than there are places, with no picture between: not all can be there, and none of those there is dropped.
	_file(0, entry, 0, CHUNKS);
	for (uint32_t i = 0; i < (PLACES + 6); i++) {
		(void)_get(0, i);
	}
	_check(!cd_store_wait(&_store, false, 0));
	for (uint32_t i = 0; i < PLACES; i++) {
		_check(_get(0, i));
	}
	_kept_check();
	_check(_kept_bad == 0);
	_case("wait");
}

static void
_files(const cdfs_path_entry_t *entry)
{
	_file(0, entry, 0, 48);
	_file(1, entry, 48, 32);
	for (uint32_t picture = 0; picture < 240; picture++) {
		_picture_begin();
		(void)_get(0, (picture / 12) % 48);
		(void)_get(1, (picture / 8) % 32);
		(void)_get(1, 31 - ((picture / 16) % 32));
		(void)_picture_end();
	}
	// The second slot's file goes while some of its chunks are being read: what comes after is the new one's.
	_given_forget();
	for (uint32_t i = 20; i < 26; i++) {
		(void)_get(1, i);
	}
	_picture_begin();
	_file(1, entry, 80, 48);
	for (uint32_t picture = 0; picture < 120; picture++) {
		_picture_begin();
		(void)_get(1, 20 + ((picture / 30) % 6));
		(void)_picture_end();
	}
	(void)cd_store_wait(&_store, false, 0);
	_check(_get(1, 20));
	_check(_kept_bad == 0);
	_case("files");
}

static void
_refused(const cdfs_path_entry_t *entry)
{
	cd_store_stats_t before, after;

	_given_forget();
	_base[2] = 0;
	cd_store_stats_get(&_store, &before);
	// The first sector is past any disc's end.
	_check(cd_store_file_set(&_store, 2, 0x00F00000, 4, _maps[2]) == 0);
	_check(cd_store_get(&_store, 2, 0) == NULL);
	_check(!cd_store_wait(&_store, false, 0));
	cd_store_stats_get(&_store, &after);
	_check(after.failed == (before.failed + 1));
	_check(after.error == CD_READ_ERROR_RANGE);
	_check(cd_store_get(&_store, 2, 0) == NULL);
	// Read ahead, the range goes, and the others are read.
	_file(0, entry, 0, CHUNKS);
	_check(cd_store_ahead(&_store, 2, 1, 3));
	_check(cd_store_ahead(&_store, 0, 0, 2));
	// The wait says that something failed, and the other range was read.
	_check(!cd_store_wait(&_store, true, 0));
	cd_store_stats_get(&_store, &after);
	// The wait's chunk asked for again after it failed, and the range's three.
	_check(after.failed == (before.failed + 5));
	_check(cd_store_look(&_store, 0, 1) != NULL);
	_check(cd_store_file_set(&_store, 2, 0, 0, NULL) == 0);
	_case("refused");
}

static void
_rest(const cdfs_path_entry_t *entry)
{
	_file(0, entry, 0, CHUNKS);
	_file(1, entry, 0, 0);
	for (uint32_t i = 0; i < 12; i++) {
		(void)_get(0, i);
	}
	(void)cd_store_wait(&_store, false, 0);
	_check(cd_store_ahead(&_store, 0, 40, 12));
	_pictures(3);
	cd_store_rest(&_store);
	for (uint32_t i = 0; (i < 60) && cd_read_busy(); i++) {
		cd_read_update();
		(void)_picture_end();
	}
	_check(!cd_read_busy());
	for (uint32_t i = 0; i < 12; i++) {
		_check(_get(0, i));
	}
	// The ranges stayed: the next pictures finish them.
	_pictures(90);
	for (uint32_t i = 40; i < 52; i++) {
		const uint32_t * const at = cd_store_look(&_store, 0, i);

		_check(at != NULL && _whole(at, i));
	}
	_check(_kept_bad == 0);
	_case("rest");
}

int
main(void)
{
	char line[64];
	cdfs_path_entry_t entry;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	vdp_sync_vblank_in_set(_vblank_in, NULL);
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();

	_print("cd_store 0.1.0 (#1222)\n");

	if (cd_block_init() != 0 || cdfs_path_find("CHUNKS.BIN", &entry) != 0 ||
	    entry.size != (CHUNKS * CHUNK)) {
		_print("no file\ndone\n");
		while (true) {
		}
	}

	cd_read_config_t read_config = CD_READ_CONFIG_DEFAULT;

	read_config.sectors_per_update = 6;	// 30 pictures a second of a 2x drive
	(void)cd_read_config_set(&read_config);

	const cd_store_config_t config = {
		.chunk_size = CHUNK, .places = _places, .place_count = PLACES, .ranges = _ranges, .range_count = 16,
		.kept_pictures = CD_STORE_KEPT_PICTURES_DEFAULT
	};

	_check(cd_store_init(&_store, &config) == 0);

	uint32_t places = 0;

#if (CDST_MEMORY == MEMORY_LOW)
	places += cd_store_memory_add(&_store, (void *)LOW_AT, PLACES * CHUNK);
#else
	dram_cart_init();

	uint8_t * const cart = dram_cart_area_get();
	const uint32_t cart_size = dram_cart_size_get();

	if (cart == NULL || cart_size < (PLACES * CHUNK)) {
		_print("no cartridge\ndone\n");
		while (true) {
		}
	}
#if (CDST_MEMORY == MEMORY_CART)
	places += cd_store_memory_add(&_store, cart, PLACES * CHUNK);
#else
	// Half and half, and the second's size not whole places.
	places += cd_store_memory_add(&_store, (void *)LOW_AT, (PLACES / 2) * CHUNK);
	places += cd_store_memory_add(&_store, cart, cart_size);
#endif
#endif
	_check(places == PLACES);
	_check(cd_store_memory_add(&_store, (void *)LOW_AT, CHUNK) == 0);	// no record left

	_file(0, &entry, 0, CHUNKS);
	_case("set");
	_walk();
	_ahead(&entry);
	_wait(&entry);
	_files(&entry);
	_refused(&entry);
	_rest(&entry);

	cd_store_stats_t stats;

	cd_store_stats_get(&_store, &stats);
	snprintf(line, sizeof(line), "read %lu dropped %lu\n", (unsigned long)stats.read, (unsigned long)stats.dropped);
	_print(line);
	_print("done\n");

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 3, 7));
}
