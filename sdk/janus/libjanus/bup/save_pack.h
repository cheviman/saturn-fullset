/**
 *    Name:         save_pack.h
 *    Description:  A streaming packer for saved games that don't fit in the backup memory (#1226): records are
 *                  packed one by one as the program writes them, and unpacked one by one as it reads them, with
 *                  no buffer for the whole saved game. Only the packed bytes are kept in memory.
 *    Version:      0.1.1
 *    Created:      30-12-2026
 *    Modified:     30-12-2026
 *    Author:       Sebastian Toyos
 *
 *    How it works. A saved game is mostly many records of a few sizes, each much like the last one of its size.
 *    So each byte is told first by whether it is the same as the byte at its place in the last record of its
 *    size, and only if it isn't by itself. Both go through an adaptive binary range coder, the one of LZMA
 *    (Igor Pavlov's LZMA SDK, public domain), whose chances are learnt on the way.
 *
 *    Why not libbcl: bcl.h's compressor and state_pack.h's (#1259) pack on the console, but from the whole saved game
 *    in memory, which is what a program that writes its records one by one doesn't have. For maps, state_pack.h
 *    gives fewer bytes (two thirds, over 74 states of a game), with four times the work memory and more time.
 *
 *    The packed bytes: the range coder's, then SAVE_PACK_CHECK_BYTES of a check of every byte that went in (the
 *    32-bit FNV-1a of Fowler, Noll and Vo, public domain), big-endian. There is no header: the program says how
 *    many records there are and of what sizes, and adds a version of its own if it needs one.
 *
 *    Measured on the emulator (30-12-2026, sdk/tests/save_pack, not on the console): 1,822 records of 30 sizes, 196,533
 *    bytes, pack into 11,093 in 0.80 s and unpack in 0.60 s with the work in work RAM, and in 1.4 to 1.6 s and 1.2 to
 *    1.3 s with it in video memory.
 */

#ifndef _JANUS_SAVE_PACK_H_
#define _JANUS_SAVE_PACK_H_

/// @file
/// @brief A streaming packer for saved games: records in, one by one, packed bytes out, and back.

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

__BEGIN_DECLS

/// @defgroup SAVE_PACK Saved game packer
/// @{

/// @brief The record sizes that are told apart, the first ones that come. A record of a size after them, or one
/// that no longer fits in SAVE_PACK_RECORD_BYTES, is packed as if the last one of its size were all zeros: it
/// is still packed and unpacked right, only less tightly.
#define SAVE_PACK_SIZES		32
/// @brief The room for the last record of each size, all of them together. 8 KB holds the last record of every
/// size of a saved game of some thirty sizes of up to a few hundred bytes each.
#define SAVE_PACK_RECORD_BYTES	0x2000
/// @brief The sets of chances for a byte that differs: by its place in its 4 bytes (4), by the byte before it
/// (0, FFH or another: 3) and by whether the last record had 0 there (2).
#define SAVE_PACK_TREES		24
/// @brief The chances of one tree: one for each node of a byte's 8 bits, node 0 unused.
#define SAVE_PACK_TREE_NODES	256
/// @brief The check at the end of the packed bytes.
#define SAVE_PACK_CHECK_BYTES	4

/// @brief What the packer needs while it packs or unpacks, and nothing after: 53,248 bytes, given by the
/// program. It is written and read 8 and 16 bits at a time, at addresses of those alignments, so it may be any
/// memory that takes them: work RAM high or low, VDP1 VRAM (ST-013-R3, p. 19) or VDP2 VRAM (ST-058-R2 1.2,
/// p. 3), but not color RAM, which takes no byte accesses (same page). It must be aligned to 2 bytes. Video
/// memory is slower than work RAM, and what was in it is lost.
typedef struct save_pack_work {
	/// The last record of each size, one after the other.
	uint8_t last[SAVE_PACK_RECORD_BYTES];
	/// The chances of "the same byte as last time", by place and by whether the byte before differed.
	uint16_t same[SAVE_PACK_RECORD_BYTES][2];
	/// The chances of a byte that differs.
	uint16_t trees[SAVE_PACK_TREES][SAVE_PACK_TREE_NODES];
} save_pack_work_t;

/// @brief A pack or an unpack under way. The program only holds it; every field is the packer's.
typedef struct save_pack {
	save_pack_work_t *work; ///< The program's work memory.
	uint8_t *bytes; ///< The packed bytes.
	// The coder's bytes there is room for when packing, or there are when unpacking, and the next one
	size_t room; ///< How many bytes there is room for.
	size_t at; ///< The next byte.
	// The coder's range; its code when unpacking; its low end and the carry over it when packing
	uint32_t range; ///< The range.
	uint32_t code; ///< The code, when unpacking.
	uint32_t low; ///< The low end, when packing.
	uint32_t carry; ///< The carry over it.
	// The bytes of FFH held back until a carry can no longer reach them, and the byte before them
	uint32_t held; ///< How many are held back.
	uint8_t first_held; ///< The byte before them.
	bool started; ///< There is a byte before them.
	// No room (packing), or too few bytes to hold a check (unpacking)
	bool failed; ///< The pack or the unpack can't go on.
	uint32_t check; ///< The records' check so far.
	uint8_t size_count; ///< The sizes seen.
	uint16_t sizes[SAVE_PACK_SIZES]; ///< Each size.
	uint16_t places[SAVE_PACK_SIZES]; ///< Where each size's last record is.
	uint16_t place_next; ///< Where the next size goes.
} save_pack_t;

/// @brief Starts a pack into `out`, which has room for `room` bytes; nothing is ever written past them.
/// @param pack The pack's state.
/// @param work The packer's work memory, its own until save_pack_end.
/// @param out Where the packed bytes go.
/// @param room The room there, in bytes: for a save in the console's backup memory, at most the free bytes
/// save_space gives.
///
/// ### Example
/// @code{.c}
/// static save_pack_work_t work;
/// static uint8_t packed[24 * 1024];
/// static uint8_t units[100][64]; // the game's own records
/// save_pack_t pack;
///
/// save_pack_begin(&pack, &work, packed, sizeof(packed));
/// for (uint32_t i = 0; i < 100; i++) {
/// 	save_pack_put(&pack, units[i], sizeof(units[i]));
/// }
/// const size_t bytes = save_pack_end(&pack); // 0: it didn't fit
/// @endcode
void save_pack_begin(save_pack_t *pack, save_pack_work_t *work, void *out, size_t room);

/// @brief Packs one more record. Records may be of any size and come in any order; the unpack must ask for the
/// same sizes in the same order. When the room is over, the calls go on doing their work and write nothing more,
/// and save_pack_end says so.
/// @param pack The pack save_pack_begin started.
/// @param record The record.
/// @param bytes Its size.
///
/// ### Example
/// @code{.c}
/// extern save_pack_t pack;
/// uint32_t score = 12000;
/// save_pack_put(&pack, &score, sizeof(score));
/// @endcode
void save_pack_put(save_pack_t *pack, const void *record, size_t bytes);

/// @brief Ends a pack: writes what the coder still holds and the check. No save_pack_put after it.
/// @param pack The pack save_pack_begin started.
/// @return The packed bytes, or 0 when they didn't fit in the room given (what is in `out` then is of no use).
///
/// ### Example
/// @code{.c}
/// extern save_pack_t pack;
/// extern uint8_t packed[];
/// const size_t bytes = save_pack_end(&pack);
///
/// if (bytes != 0) {
/// 	save_write(SAVE_DEVICE_INTERNAL, "MYGAME", NULL, BUP_LANG_ENGLISH, packed, bytes, true);
/// }
/// @endcode
size_t save_pack_end(save_pack_t *pack);

/// @brief Starts an unpack of the `bytes` bytes at `in`, as save_pack_end counted them.
/// @param pack The unpack's state.
/// @param work The packer's work memory, its own until save_unpack_end; what it held before doesn't matter.
/// @param in The packed bytes; they are only read.
/// @param bytes How many there are (save_read gives it).
///
/// ### Example
/// @code{.c}
/// static save_pack_work_t work;
/// static uint8_t packed[24 * 1024];
/// save_pack_t pack;
/// size_t bytes;
///
/// if (save_read(SAVE_DEVICE_INTERNAL, "MYGAME", packed, sizeof(packed), &bytes) == SAVE_OK) {
/// 	save_unpack_begin(&pack, &work, packed, bytes);
/// }
/// @endcode
void save_unpack_begin(save_pack_t *pack, save_pack_work_t *work, const void *in, size_t bytes);

/// @brief Unpacks the next record: writes exactly `bytes` bytes at `record`, whatever the packed bytes hold.
/// A damaged save gives wrong records, and only save_unpack_end tells: until it has said true, take nothing in
/// them as an index, a count or a pointer without checking it.
/// @param pack The unpack save_unpack_begin started.
/// @param record Where the record goes.
/// @param bytes Its size, the one save_pack_put packed at this place in the order.
///
/// ### Example
/// @code{.c}
/// extern save_pack_t pack;
/// uint32_t score;
/// save_unpack_get(&pack, &score, sizeof(score));
/// @endcode
void save_unpack_get(save_pack_t *pack, void *record, size_t bytes);

/// @brief Ends an unpack, after every record was asked for, and says whether they are the ones that were
/// packed: false when the packed bytes are cut, longer than the records took, or give records whose check
/// doesn't match (a damaged save, or other sizes than were packed). The check is of 32 bits: it is for damage,
/// not for a save someone made on purpose.
/// @param pack The unpack save_unpack_begin started.
/// @return true when the records are right.
///
/// ### Example
/// @code{.c}
/// extern save_pack_t pack;
///
/// if (!save_unpack_end(&pack)) {
/// 	// the save is damaged: start anew
/// }
/// @endcode
bool save_unpack_end(save_pack_t *pack);

/// @}

__END_DECLS

#endif /* !_JANUS_SAVE_PACK_H_ */
