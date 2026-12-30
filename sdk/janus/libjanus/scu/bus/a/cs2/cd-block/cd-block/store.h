/**
 *    Name:         store.h
 *    Description:  A file's chunks kept in the memories the program gives (low work RAM, a RAM cartridge) and the others
 *                  read from the CD while the program runs, with cd-block/read.h (#1222): the chunk asked for longest
 *                  ago goes to make room, never one given in the last pictures, and chunks can be read ahead into the
 *                  places nothing is in.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief A store of a file's chunks in work RAM and the RAM cartridge, read from the CD as the program needs them.
 *
 * A game whose pictures don't fit in memory cuts its files in chunks of one size, each good by itself, keeps the ones
 * it uses in memory and reads the others while it plays. texture_cache.h does that for the VDP1's memory; this is the
 * same one step back, between the disc and the RAM, over cd-block/read.h.
 *
 * The program gives everything: the memories the chunks go to (cd_store_memory_add()), a record for each place
 * (cd_store_place_t), the ranges to read ahead (cd_store_range_t) and, for each file, a map of 2 bytes a chunk
 * (cd_store_file_set()). The store takes nothing of its own but its cd_store_t.
 *
 * Each picture, in this order:
 *  - cd_read_update(), as for any background read (the store doesn't call it: the program may have reads of its own).
 *  - cd_store_update(), once: it takes what has arrived and starts the next reads.
 *  - cd_store_get() for each chunk the picture needs. Its address, or NULL: then it is read before anything that can
 *    wait, if it is asked for in each picture until it comes. A chunk asked for and not started by the next
 *    cd_store_update() is forgotten, so a view that moved on leaves nothing behind it.
 *  - cd_read_idle(), when the picture's work is handed over.
 * A chunk given stays in its place for as many pictures as the program asked (kept_pictures): at 2, the picture it was
 * given in and the next.
 *
 * The reads are of HIGH priority for what is asked for and LOW for what is read ahead, one read ahead at a time and
 * only while no read at all is under way or wanted. The program sets how many sectors a picture may take
 * (cd_read_config_set(): 6 at 30 pictures a second is a 2x drive's).
 *
 * Only the master calls these functions, outside every interrupt handler. A slave that reads a chunk purges its
 * cache's lines of it first (cpu_cache_area_purge()), as after anything the master writes.
 *
 * With a place in the RAM cartridge, no SCU DMA between the A-bus and the B-bus while the store reads: the processors
 * may not touch either bus during one (SCU bulletin No. 08) and the reads take the CD block's sectors from the A-bus.
 * Copy from the cartridge to the VDPs' memories with the CPU or an SH-2's DMAC, or call cd_store_rest() and wait until
 * cd_read_busy() is false first.
 *
 * ### Example
 * @code{.c}
 * #define CHUNK 0x2000                                  // 8 KB: four sectors
 * extern cdfs_path_entry_t entry;                       // cdfs_path_find("PICTURES.BIN") while the game loaded
 * extern void draw(const void *picture);                // the program's own
 * static cd_store_t store;
 * static cd_store_place_t places[608];                  // one for each place at most
 * static cd_store_range_t ranges[64];
 * static uint16_t map[2048];                            // one for each chunk of the file
 *
 * void load(void) {
 * 	const cd_store_config_t config = {
 * 		.chunk_size = CHUNK, .places = places, .place_count = 608, .ranges = ranges, .range_count = 64,
 * 		.kept_pictures = CD_STORE_KEPT_PICTURES_DEFAULT
 * 	};
 * 	(void)cd_store_init(&store, &config);
 * 	(void)cd_store_memory_add(&store, (void *)LWRAM(0x40000), 0xC0000);	// what the program leaves of it
 * 	dram_cart_init();
 * 	(void)cd_store_memory_add(&store, dram_cart_area_get(), dram_cart_size_get());	// 0 with no cartridge
 * 	(void)cd_store_file_set(&store, 0, entry.starting_fad, entry.size / CHUNK, map);
 * 	(void)cd_store_ahead(&store, 0, 0, 256);          // what the first scene draws
 * 	(void)cd_store_wait(&store, true, 0);             // the loading screen
 * }
 *
 * void picture(uint32_t chunk) {
 * 	cd_read_update();
 * 	cd_store_update(&store);
 * 	const void *picture = cd_store_get(&store, 0, chunk);
 * 	if (picture != NULL) {
 * 		draw(picture);
 * 	}
 * 	cd_read_idle();
 * }
 * @endcode
 */

#ifndef _JANUS_CD_BLOCK_STORE_H_
#define _JANUS_CD_BLOCK_STORE_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <cd-block/read.h>

__BEGIN_DECLS

/// @brief The memories a store takes at most: low work RAM, a RAM cartridge, and two more of the program's.
#define CD_STORE_MEMORIES_MAX			4
/// @brief The files a store has at once.
#define CD_STORE_FILES_MAX			8
/// @brief The reads the store has queued or under way at once: more would hold back what is asked for next.
#define CD_STORE_READS				3
/// @brief The chunks asked for and absent that wait for a read in one picture: the rest wait to be asked for again.
#define CD_STORE_WANTS_MAX			64
/// @brief The most places of a store: the records link by 16-bit index and two values are taken.
#define CD_STORE_PLACES_MAX			0xFFFE
/// @brief The most chunks of a file.
#define CD_STORE_CHUNKS_MAX			0xFFFF
/// @brief A chunk given is good in the picture it is given in and the next.
#define CD_STORE_KEPT_PICTURES_DEFAULT		2
/// @brief The sectors of one read ahead at most, by default: a chunk asked for meanwhile waits for the range under way,
/// 32 sectors are 0.21 s of a 2x drive.
#define CD_STORE_AHEAD_SECTORS_DEFAULT		32

/// @brief A place's record: the store's own. 12 bytes.
typedef struct cd_store_place {
	uint32_t used; ///< The picture its chunk was asked for in last.
	uint16_t older; ///< The place used just before, among the full ones.
	uint16_t newer; ///< The one used just after.
	uint16_t chunk; ///< Its chunk.
	uint8_t file; ///< Its file.
	uint8_t state; ///< Empty, being read or full.
} cd_store_place_t;

/// @brief A range that waits to be read ahead: the store's own.
typedef struct cd_store_range {
	uint16_t first; ///< Its next chunk.
	uint16_t count; ///< The chunks left.
	uint8_t file; ///< Its file.
} cd_store_range_t;

/// @brief What cd_store_init() takes.
typedef struct cd_store_config {
	/// Every place's size in bytes: whole sectors (2048), the same for every file.
	uint32_t chunk_size;
	/// The places' records, place_count of them: the store's own until it is no longer used.
	cd_store_place_t *places;
	/// How many places at most, 1 to CD_STORE_PLACES_MAX.
	uint32_t place_count;
	/// Room for the ranges that wait to be read ahead, or NULL with range_count 0.
	cd_store_range_t *ranges;
	/// How many ranges.
	uint32_t range_count;
	/// The pictures a chunk given is kept for, the one it is given in included: at least 1.
	uint32_t kept_pictures;
	/// The sectors of one read ahead at most; 0 is CD_STORE_AHEAD_SECTORS_DEFAULT. A chunk longer than this is read
	/// alone.
	uint32_t ahead_sectors;
	/// The reads of what is asked for cut a read under way (cd_read_t's cut): sooner, at the cost of the drive's seeks.
	bool cut;
} cd_store_config_t;

/// @brief What a store holds and has done.
typedef struct cd_store_stats {
	uint32_t places; ///< The places it has.
	uint32_t taken; ///< Those with a chunk, or with one on its way.
	uint32_t read; ///< Chunks that have arrived.
	uint32_t dropped; ///< Chunks that made room for others.
	uint32_t missed; ///< Chunks asked for and absent in the picture before the last cd_store_update().
	uint32_t left; ///< Chunks that wait to be read ahead, or are being.
	uint32_t failed; ///< Chunks whose read failed or was refused: they are asked for again.
	int32_t error; ///< The last failure: cd_read_t's error, or what cd_read_start() returned; 0 with none.
} cd_store_stats_t;

/// @brief A store: the program's to keep, the fields the store's own.
typedef struct cd_store {
	uint32_t chunk_size; ///< A place's bytes.
	cd_store_place_t *places; ///< The records.
	uint32_t place_max; ///< How many records there are.
	cd_store_range_t *ranges; ///< The ranges to read ahead, a ring.
	uint32_t range_max; ///< How many fit.
	uint32_t range_first; ///< The ring's first.
	uint32_t range_count; ///< The ranges in it.
	uint32_t kept_pictures; ///< cd_store_config_t's.
	uint32_t ahead_chunks; ///< The chunks of one read ahead at most.
	bool cut; ///< cd_store_config_t's.
	/// The memories and the places each has.
	struct {
		uint8_t *base; ///< Its start.
		uint32_t first; ///< Its first place.
		uint32_t count; ///< Its places.
	} memories[CD_STORE_MEMORIES_MAX]; ///< Each memory.
	uint32_t memory_count; ///< The memories added.
	/// The files and the place of each of their chunks.
	struct {
		fad_t fad; ///< The first sector.
		uint32_t chunks; ///< How many chunks; 0 for an empty slot.
		uint16_t *map; ///< The program's: each chunk's place, or none, or wanted.
	} files[CD_STORE_FILES_MAX]; ///< Each file.
	/// The reads and the places they fill, one after another.
	struct {
		cd_read_t read; ///< Janus's read.
		uint32_t place; ///< The first place.
		uint32_t count; ///< How many.
		bool on; ///< It is under way or not looked at yet.
	} reads[CD_STORE_READS]; ///< Each read.
	/// The chunks asked for and absent since the last cd_store_update().
	struct {
		uint16_t chunk; ///< The chunk.
		uint8_t file; ///< Its file.
	} wants[CD_STORE_WANTS_MAX]; ///< Each chunk.
	uint32_t want_count; ///< How many.
	uint32_t picture; ///< The current picture's number.
	uint32_t empty_from; ///< No place before this one is empty.
	uint16_t oldest; ///< The full place asked for longest ago.
	uint16_t newest; ///< The one asked for last.
	uint32_t arrivals; ///< Counts the reads ended.
	uint32_t missing; ///< This picture's cd_store_stats_t missed.
	cd_store_stats_t stats; ///< The figures.
} cd_store_t;

/// @brief Sets a store up, with no memory and no file.
///
/// @returns 0, or -1 for a chunk_size that is 0 or not whole sectors, no places or more than CD_STORE_PLACES_MAX,
/// ranges NULL with range_count not 0, or kept_pictures 0.
///
/// @param store The store.
/// @param config What it is made of.
///
/// ### Example
/// @code{.c}
/// static cd_store_t store;
/// static cd_store_place_t places[96];
/// const cd_store_config_t config = { .chunk_size = 0x2000, .places = places, .place_count = 96, .kept_pictures = 2 };
/// (void)cd_store_init(&store, &config);
/// @endcode
int cd_store_init(cd_store_t *store, const cd_store_config_t *config);

/// @brief Gives the store memory for as many places as fit whole, and records are left for. In the order added, the
/// first memory's places are filled first. Before the first cd_store_get() or cd_store_ahead().
///
/// @returns The places added: 0 for no memory, no records left, or CD_STORE_MEMORIES_MAX memories already.
///
/// @param store The store.
/// @param memory Its start, on 4 bytes: low work RAM, the RAM cartridge, or high work RAM. NULL adds nothing.
/// @param size Its bytes. 0 adds nothing.
///
/// ### Example
/// @code{.c}
/// extern cd_store_t store; // from cd_store_init
/// (void)cd_store_memory_add(&store, (void *)LWRAM(0), 0x100000);
/// @endcode
uint32_t cd_store_memory_add(cd_store_t *store, void *memory, uint32_t size);

/// @brief Gives a slot a file, in the place of the one it had: its chunks are forgotten, the reads for it are taken back
/// and what was to be read ahead of it too. Their places are empty when it returns.
///
/// @returns 0, or -1 for a slot past CD_STORE_FILES_MAX, more than CD_STORE_CHUNKS_MAX chunks, or chunks with no map.
///
/// @param store The store.
/// @param file The slot, from 0.
/// @param fad The file's first sector (cdfs_path_entry_t's starting_fad): chunk n is chunk_size bytes from
/// n * chunk_size. The file is whole chunks on the disc: a last one that runs past it reads what is after it, and past
/// the disc's lead-out is refused.
/// @param chunks Its chunks; 0 empties the slot.
/// @param map chunks uint16_t of the program's, the store's until the slot has another file.
///
/// ### Example
/// @code{.c}
/// extern cd_store_t store; // from cd_store_init
/// extern cdfs_path_entry_t next_level;
/// static uint16_t map[1024];
/// (void)cd_store_file_set(&store, 0, next_level.starting_fad, next_level.size / 0x2000, map);
/// @endcode
int cd_store_file_set(cd_store_t *store, uint32_t file, fad_t fad, uint32_t chunks, uint16_t *map);

/// @brief A chunk's address, if it is there: it is then kept for the pictures of kept_pictures. If it isn't, NULL, and
/// it is read before anything that can wait, from the next cd_store_update() or cd_store_wait() on.
///
/// @returns The chunk, chunk_size bytes, or NULL.
///
/// @param store The store.
/// @param file The file's slot.
/// @param chunk The chunk, within the file (a debug build asserts it).
///
/// ### Example
/// @code{.c}
/// extern cd_store_t store; // from cd_store_init
/// const void *tiles = cd_store_get(&store, 1, 37);
/// @endcode
const void *cd_store_get(cd_store_t *store, uint32_t file, uint32_t chunk);

/// @brief As cd_store_get(), without asking for it: a chunk that isn't there isn't read for this. One that is there is
/// given, so it is kept as one of cd_store_get().
///
/// @returns The chunk or NULL.
///
/// @param store The store.
/// @param file The file's slot.
/// @param chunk The chunk.
///
/// ### Example
/// @code{.c}
/// extern cd_store_t store; // from cd_store_init
/// const void *fine = cd_store_look(&store, 0, 5); // else draw the coarse one
/// @endcode
const void *cd_store_look(cd_store_t *store, uint32_t file, uint32_t chunk);

/// @brief Chunks to read when nothing else is, as long as there are places with nothing in them: a guess never drops
/// what is there. Those that follow each other on the disc and in memory go in one read. A chunk already there is
/// skipped. The ranges are read in the order they were given, and wait while there is no empty place.
///
/// @returns False when the range leaves the file or there is no room for another range.
///
/// @param store The store.
/// @param file The file's slot.
/// @param first The first chunk.
/// @param count How many.
///
/// ### Example
/// @code{.c}
/// extern cd_store_t store; // from cd_store_init
/// (void)cd_store_ahead(&store, 0, 128, 64); // the next stretch of the course
/// @endcode
bool cd_store_ahead(cd_store_t *store, uint32_t file, uint32_t first, uint32_t count);

/// @brief Forgets the ranges that wait to be read ahead; a read under way ends as it would.
///
/// @param store The store.
///
/// ### Example
/// @code{.c}
/// extern cd_store_t store; // from cd_store_init
/// cd_store_ahead_clear(&store); // the race took the other road
/// @endcode
void cd_store_ahead_clear(cd_store_t *store);

/// @brief Once each picture, after cd_read_update() and before the first cd_store_get() of the picture: takes what has
/// arrived, starts reads for what was asked for in the picture before and, if nothing was and no read is under way, one
/// read ahead.
///
/// @param store The store.
///
/// ### Example
/// @code{.c}
/// extern cd_store_t store; // from cd_store_init
/// cd_read_update();
/// cd_store_update(&store);
/// @endcode
void cd_store_update(cd_store_t *store);

/// @brief Waits until what has been asked for since the last cd_store_update() is there, and what is being read; with
/// ahead, also until what waits to be read ahead is, or no place is empty. For when there is no picture to keep. No
/// picture goes by: the chunks that arrive are kept as ones given now, so it can't bring in more than there are places.
///
/// @returns False if something asked for isn't there: a read failed (cd_store_stats_t's failed and error), one took
/// longer than fields, or every place is kept.
///
/// @param store The store.
/// @param ahead Also what was given to cd_store_ahead().
/// @param fields The fields to wait for one read at most (cd_read_wait()'s); 0, as long as it takes.
///
/// ### Example
/// @code{.c}
/// extern cd_store_t store; // from cd_store_init
/// for (uint32_t i = 0; i < 16; i++) {
/// 	(void)cd_store_get(&store, 0, i);
/// }
/// (void)cd_store_wait(&store, false, 0);
/// @endcode
bool cd_store_wait(cd_store_t *store, bool ahead, uint32_t fields);

/// @brief Lets go of the drive: the store's reads are taken back and nothing of its memory is written from here on. The
/// chunks that had come whole are kept, what was asked for is forgotten, and the ranges to read ahead stay for the next
/// cd_store_update(): don't call that for as long as the drive is wanted for something else. cd_read_busy() is false
/// once the drive is let go, after a cd_read_update().
///
/// @param store The store.
///
/// ### Example
/// @code{.c}
/// extern cd_store_t store; // from cd_store_init
/// cd_store_rest(&store); // a tune plays from the disc next
/// while (cd_read_busy()) {
/// 	vdp2_sync();
/// 	vdp2_sync_wait();
/// 	cd_read_update();
/// }
/// @endcode
void cd_store_rest(cd_store_t *store);

/// @brief A count that changes when a read of the store has ended: for a program that tries again what a chunk kept it
/// from doing.
///
/// @returns The count.
///
/// @param store The store.
///
/// ### Example
/// @code{.c}
/// extern cd_store_t store; // from cd_store_init
/// static uint32_t seen;
/// if (seen != cd_store_arrivals(&store)) {
/// 	seen = cd_store_arrivals(&store); // the cells that wait are tried again
/// }
/// @endcode
uint32_t cd_store_arrivals(const cd_store_t *store);

/// @brief Copies the store's figures.
///
/// @param store The store.
/// @param stats Where to.
///
/// ### Example
/// @code{.c}
/// extern cd_store_t store; // from cd_store_init
/// cd_store_stats_t stats;
/// cd_store_stats_get(&store, &stats);
/// @endcode
void cd_store_stats_get(const cd_store_t *store, cd_store_stats_t *stats);

__END_DECLS

#endif /* !_JANUS_CD_BLOCK_STORE_H_ */
