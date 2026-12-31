/**
 *    Name:         texture_cache.h
 *    Description:  A cache of VDP1 textures of any size in a region of VDP1 VRAM the program gives (#904): each
 *                  texture keyed by three words of the program's, found or placed once a frame, and the oldest
 *                  ones no frame in flight uses evicted to make room. The cache keeps its books in work RAM the
 *                  program gives and never writes VRAM: the program writes each texture where the cache places it.
 *    Version:      0.5.0
 *    Created:      21-12-2026
 *    Modified:     24-12-2026 (0.5.0: texture_cache_peek, a find that marks nothing, #959);
 *                  24-12-2026 (0.4.0: texture_cache_above, the textures by their place, #700);
 *                  23-12-2026 (0.3.0: texture_cache_add_end, an add from one end of the region, #988);
 *                  21-12-2026 (0.2.0: the gaps in lists by size, so an add no longer walks the textures held, #968)
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief A cache of VDP1 textures of any size in a region of VDP1 VRAM the program gives (#904): each texture keyed
 * by three words of the program's, found or placed once a frame, and the oldest ones no frame in flight uses evicted
 * to make room.
 *
 * A game that streams its pictures (from the CD, a compressed file, a decoder) keeps in VDP1 VRAM the ones it drew
 * lately and loads the others when it needs them. Each frame, for every texture its list draws, the program asks
 * texture_cache_find() with the texture's key; a hit gives the address and marks the texture as used by this frame.
 * A miss is followed by texture_cache_add(), which places the texture and gives the address where the program then
 * writes it (by DMA at VBLANK-IN, with sprite_vram_load(), or by CPU while the VDP1 doesn't read there).
 *
 * A texture queued for the DMA isn't there until the next VBLANK-IN, and vdp1_sync_render() doesn't wait for it: a
 * list the VDP1 starts before then draws what was in the place. Such a texture is drawn from the list after it
 * (vdp_dma_sent_count_get(), vdp.h, says when), or the drawing is asked for after that VBLANK-IN.
 *
 * The VDP1 reads a frame's textures while it draws that frame's list, which is while the program builds the next
 * one: so a texture used by one of the last kept_frames frames (the current one included) is kept, and only older
 * ones are evicted. With the usual two (the list being built, and the one the VDP1 draws), a texture whose last use
 * is frame - 2 or older can go.
 *
 * When no gap fits a new texture, the cache evicts the oldest evictable textures one by one, each one's room joining
 * the gaps beside it, until one gap fits. When even evicting every evictable texture would leave no gap that fits,
 * the placement fails at once, is counted, and evicts nothing: the program draws that texture another way or skips
 * it this frame. The kept textures are never moved: the VDP1 may be reading them, and their addresses are in the
 * command tables.
 *
 * An add doesn't walk the textures held to find its place: the gaps between them are kept in lists by size, and the
 * next texture to evict is the first of the list by age. Only an add that fails walks them all, once a frame for a
 * size, and one whose oldest textures are shut in by kept ones may walk some. texture_cache_add() has the costs.
 *
 * ### Textures of two kinds: texture_cache_add_end()
 *
 * texture_cache_add() puts a texture in whatever gap is nearest its size. When a program's textures come in two kinds,
 * some drawn for a long time (a course's scenery) and others for a few frames (a car's turning pictures), the long
 * ones end scattered over the whole region, and between them no run is left that holds a large texture, even with a
 * third of the region free or evictable. Such a program adds each texture with texture_cache_add_end(), the long-lived
 * from one end of the region and the short-lived from the other: each kind stays together on its side, and the room
 * between them stays in one piece. One cache may mix both adds.
 *
 * Nothing here is the master's alone, so either SH-2 can run the cache, one at a time: its books are ordinary work
 * RAM, so a cache handed from one CPU to the other is read through the cache-through addresses or with the reader's
 * cache purged (sdk/README.md, "Each SH-2's cache, and what the other CPU writes").
 *
 * ### Example
 * @code{.c}
 * static texture_cache_entry_t records[512];
 * static texture_cache_t cache;
 *
 * void start(void *region, uint32_t region_size) {
 * 	texture_cache_init(&cache, region, region_size, records, 512, TEXTURE_CACHE_KEPT_FRAMES_DEFAULT);
 * }
 *
 * // the pictures the frame draws, the program's own
 * struct picture { uint32_t place, shape, bytes; };
 * extern struct picture pictures[];
 * extern int pictures_count;
 *
 * void frame(void) {
 * 	texture_cache_frame_next(&cache);
 * 	for (int i = 0; i < pictures_count; i++) {
 * 		const struct picture *picture = &pictures[i];
 * 		texture_cache_entry_t *texture = texture_cache_find(&cache, picture->place, picture->shape, 0);
 * 		if (texture == NULL) {
 * 			texture = texture_cache_add(&cache, picture->place, picture->shape, 0, picture->bytes);
 * 			if (texture == NULL) {
 * 				continue; // the kept textures leave no room: not drawn this frame
 * 			}
 * 			// read the picture into texture->vram
 * 		}
 * 		// draw it from texture->vram
 * 	}
 * }
 * @endcode
 */

#ifndef _LAYER2D_TEXTURE_CACHE_H_
#define _LAYER2D_TEXTURE_CACHE_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <sys/cdefs.h>

__BEGIN_DECLS

/// The bytes a texture is placed in multiples of: 20H. CMDSRCA holds a character's address / 8 with its low 2 bits
/// 0, so a character starts on 20H bytes (ST-013-R3 §6.5, p. 103), and so does a lookup table in colour mode 1,
/// through CMDCOLR (§6.4, p. 101); draw_list_sprite_add() asserts both. The region starts on 20H and every size is
/// rounded up to 20H: a gap shorter than that could hold no texture anyway.
/// A US Model 2 reads a character from CMDSRCA * 8 whatever its low 2 bits (#352's sdk/tests/vdp1_srca, 21-12-2026),
/// so 20H is the manual's rule, not that console's: it stays, as one console revision isn't every one.
#define TEXTURE_CACHE_UNIT 0x20

/// The frames whose textures are kept, the current one included, when the program builds one list while the VDP1
/// draws the one before: a texture is kept while its last use is frame or frame - 1.
#define TEXTURE_CACHE_KEPT_FRAMES_DEFAULT 2

/// The most records a cache takes: the cache links its records by 16-bit index and keeps 0xFFFF for "none".
#define TEXTURE_CACHE_RECORDS_MAX 0xFFFF

/// The end of the region texture_cache_add_end() places a texture from.
typedef enum texture_cache_end {
	/// From the region's first byte up.
	TEXTURE_CACHE_END_LOW,
	/// From the region's last byte down.
	TEXTURE_CACHE_END_HIGH
} texture_cache_end_t;

/// The words of a key.
#define TEXTURE_CACHE_KEY_WORDS 3

/// The lists the gaps between the textures are kept in, by size: one for each of 1 to 31 units of
/// TEXTURE_CACHE_UNIT, then sixteen for each doubling (32 and 33 units, 34 and 35, up to 1920 to 1983), so the sizes
/// in one list are at most 1/16 apart, and the last for every gap of 1984 units (62 KB) or more. List 0 is unused.
#define TEXTURE_CACHE_GAP_LISTS 128

/// One texture in the cache: the key, the place and the last frame that used it, read by the program, and the
/// cache's links. The program writes only user. 44 bytes on the SH-2, in the order the cache reads them: a find's
/// words first, then the place and the age, which an add reads of the textures beside a gap, then the lists' links.
typedef struct texture_cache_entry {
	/** The program's key, as texture_cache_add() was given it. */
	uint32_t key[TEXTURE_CACHE_KEY_WORDS];
	/** The cache's: the next record in the same hash bucket, or in the list of free records. */
	uint16_t hash_next;
	/** The cache's: the first record of hash bucket number (this record's index), when it is below the bucket count. */
	uint16_t bucket;
	/** Where the texture is in VDP1 VRAM: the region's base plus a multiple of TEXTURE_CACHE_UNIT. */
	void *vram;
	/** The bytes placed: the size asked, rounded up to TEXTURE_CACHE_UNIT. */
	uint32_t size;
	/** The last frame (texture_cache_frame_get()) that found or added it. */
	uint32_t used_at;
	/** The cache's: the record placed just below in VRAM. */
	uint16_t lower;
	/** The cache's: the record placed just above in VRAM. */
	uint16_t higher;
	/** The program's own word, 0 when the texture is added: a flag for "loaded", an index of its own. */
	uint32_t user;
	/** The cache's: the record used just before. */
	uint16_t older;
	/** The cache's: the record used just after. */
	uint16_t newer;
	/** The cache's: the next record in the list of the gap just above this texture, while there is a gap there. */
	uint16_t gap_next;
	/** The cache's: the record before in that list. */
	uint16_t gap_prev;
} texture_cache_entry_t;

/// What the cache did since texture_cache_init(), and what it holds now.
typedef struct texture_cache_stats {
	/** The finds that found their texture. */
	uint32_t hits;
	/** The finds that didn't. */
	uint32_t misses;
	/** The textures evicted to make room or to free a record. */
	uint32_t evictions;
	/** The adds that placed nothing: the kept textures left no gap that fits, or held every record. */
	uint32_t failures;
	/** Of the failures, those where every record held a kept texture. */
	uint32_t record_failures;
	/** The textures held. */
	uint32_t entries;
	/** The bytes the textures held take, each rounded up to TEXTURE_CACHE_UNIT. */
	uint32_t bytes_used;
	/** The bytes of the largest gap between the textures held: the largest texture an add places with no eviction. */
	uint32_t largest_gap;
} texture_cache_stats_t;

/// A cache: its region, its records and its counts. The fields are the cache's; texture_cache_* is how they are read.
typedef struct texture_cache {
	/** The region's first byte in VDP1 VRAM. */
	uint8_t *base;
	/** The region's bytes, a multiple of TEXTURE_CACHE_UNIT. */
	uint32_t size;
	/** The records, in work RAM, as the program gave them. */
	texture_cache_entry_t *records;
	/** How many records there are. */
	uint32_t record_count;
	/** The hash buckets less one: their count is the largest power of two no larger than record_count. */
	uint32_t bucket_mask;
	/** The frames whose textures are kept, the current one included. */
	uint32_t kept_frames;
	/** The current frame. */
	uint32_t frame;
	/** The bytes the textures held take. */
	uint32_t bytes_used;
	/** The textures held. */
	uint32_t entries;
	/** The bytes of the gap at the region's start, below every texture: the one gap no record holds. */
	uint32_t start_gap;
	/** No gap that evicting could leave is larger than this: what the frame's last failed walk found, or size. */
	uint32_t reachable;
	/** The first free record. */
	uint16_t free;
	/** The texture lowest in VRAM. */
	uint16_t lowest;
	/** The texture highest in VRAM. */
	uint16_t highest;
	/** The texture used longest ago. */
	uint16_t oldest;
	/** The texture used last. */
	uint16_t newest;
	/** The finds that found their texture. */
	uint32_t hits;
	/** The finds that didn't. */
	uint32_t misses;
	/** The textures evicted. */
	uint32_t evictions;
	/** The adds that placed nothing. */
	uint32_t failures;
	/** Of the failures, those for want of a record. */
	uint32_t record_failures;
	/** A bit for each of the gap lists, set while the list has a gap. */
	uint32_t gap_map[TEXTURE_CACHE_GAP_LISTS / 32];
	/** Each gap list's first gap, as the record of the texture just below it; read only while the list's bit is set. */
	uint16_t gap_first[TEXTURE_CACHE_GAP_LISTS];
} texture_cache_t;

/// Sets a cache over [base, base + size) of VDP1 VRAM, with record_count records the program gives in work RAM:
/// one record a texture held, so the cache holds at most record_count textures. A tail of the region shorter than
/// TEXTURE_CACHE_UNIT is left out. The cache starts empty at frame 0 with its counts at 0. Nothing is written to the
/// region.
///
/// @param cache The cache to set.
/// @param base The region's start in VDP1 VRAM; a multiple of TEXTURE_CACHE_UNIT.
/// @param size The region's bytes.
/// @param records The records, record_count of them, in work RAM; the cache owns them until it is no longer used.
/// @param record_count How many records: 1 to TEXTURE_CACHE_RECORDS_MAX.
/// @param kept_frames The frames whose textures are kept, the current one included, at least 1:
///        TEXTURE_CACHE_KEPT_FRAMES_DEFAULT when the VDP1 draws one list while the next is built.
/// @return 0, or -1 when base is not on TEXTURE_CACHE_UNIT, the region holds no unit, record_count is 0 or over
///         TEXTURE_CACHE_RECORDS_MAX, or kept_frames is 0.
///
/// ### Example
/// @code{.c}
/// static texture_cache_entry_t records[512];
/// static texture_cache_t cache;
/// vdp1_vram_partitions_t parts;
/// vdp1_vram_partitions_get(&parts);
/// if (texture_cache_init(&cache, parts.texture_base, parts.texture_size, records, 512,
///     TEXTURE_CACHE_KEPT_FRAMES_DEFAULT) != 0) {
/// 	// the base is not on 20H bytes, or the region or the records are empty
/// }
/// @endcode
int texture_cache_init(texture_cache_t *cache, void *base, uint32_t size, texture_cache_entry_t *records,
    uint32_t record_count, uint32_t kept_frames);

/// Drops every texture, kept ones too, so the whole region is one gap; the frame and the counts stay. For a new
/// level or a new race, once the VDP1 no longer draws a list that reads the region.
///
/// @param cache The cache to empty.
///
/// ### Example
/// @code{.c}
/// extern texture_cache_t cache; // from texture_cache_init
/// texture_cache_clear(&cache); // the next race starts with the region free
/// @endcode
void texture_cache_clear(texture_cache_t *cache);

/// Starts the next frame: the frame number goes up by one, and the textures whose last use falls out of the kept
/// frames become evictable. Called once a frame, before the first find of that frame's list.
///
/// @param cache The cache.
///
/// ### Example
/// @code{.c}
/// extern texture_cache_t cache; // from texture_cache_init
/// texture_cache_frame_next(&cache); // then the frame's finds and adds
/// @endcode
void texture_cache_frame_next(texture_cache_t *cache);

/// The current frame: 0 after texture_cache_init(), one more at each texture_cache_frame_next().
///
/// @param cache The cache.
/// @return The current frame.
///
/// ### Example
/// @code{.c}
/// extern const texture_cache_t cache; // from texture_cache_init
/// uint32_t frame = texture_cache_frame_get(&cache);
/// @endcode
uint32_t texture_cache_frame_get(const texture_cache_t *cache);

/// Finds the texture with this key. A hit marks it as used by the current frame, so it is kept while the frames
/// in flight may read it, and counts a hit; a miss counts a miss. It reads the textures of the key's hash bucket:
/// there are as many buckets as the largest power of two no larger than record_count, so a full cache has at most
/// two textures a bucket on average.
///
/// @param cache The cache.
/// @param key0 The key's first word.
/// @param key1 The key's second word.
/// @param key2 The key's third word: 0 for a key of two words.
/// @return The texture, or NULL when the cache doesn't hold it.
///
/// ### Example
/// @code{.c}
/// extern uint32_t place, shape; // the picture's, as texture_cache_add had them
/// extern texture_cache_t cache; // from texture_cache_init
/// texture_cache_entry_t *texture = texture_cache_find(&cache, place, shape, 0);
/// if (texture != NULL) {
/// 	// draw it from texture->vram
/// }
/// @endcode
texture_cache_entry_t *texture_cache_find(texture_cache_t *cache, uint32_t key0, uint32_t key1, uint32_t key2);

/// Looks for a texture as texture_cache_find() does, and marks nothing as used nor counts a hit or a miss: for a program
/// that asks from the other CPU, whose caches must hold nothing older of the records, and tells the first one, which
/// calls texture_cache_use() for the ones it draws.
///
/// @param cache The cache.
/// @param key0 The key's first word.
/// @param key1 The key's second word.
/// @param key2 The key's third word: 0 for a key of two words.
/// @return The texture, or NULL when the cache doesn't hold it.
///
/// ### Example
/// @code{.c}
/// extern uint32_t place, shape;        // the picture's, as texture_cache_add had them
/// extern const texture_cache_t cache;  // the other CPU's
/// const texture_cache_entry_t *texture = texture_cache_peek(&cache, place, shape, 0);
/// @endcode
const texture_cache_entry_t *texture_cache_peek(const texture_cache_t *cache, uint32_t key0, uint32_t key1,
    uint32_t key2);

/// Marks a texture as used by the current frame, as a hit of texture_cache_find() without its search: for a program that
/// kept the record from the frame before and has checked that its key is still the one it draws. A record whose texture
/// was evicted, and not placed again since, still has its old key: a program that keeps one longer than the kept frames
/// finds the texture again instead.
///
/// @param cache The cache.
/// @param texture The texture's record.
///
/// ### Example
/// @code{.c}
/// extern texture_cache_t cache; // from texture_cache_init
/// extern texture_cache_entry_t *last; // what texture_cache_find gave in the frame before
/// extern uint32_t picture;
/// if (last->key[0] == picture) {
/// 	texture_cache_use(&cache, last);
/// }
/// @endcode
void texture_cache_use(texture_cache_t *cache, texture_cache_entry_t *texture);

/// Places a texture of size bytes, rounded up to TEXTURE_CACHE_UNIT, under this key, marked as used by the current
/// frame. A gap that fits takes it, at the gap's start: one of the smallest sizes that fit (TEXTURE_CACHE_GAP_LISTS),
/// not always the smallest. When none fits, the oldest evictable textures (last used before the kept frames) are
/// evicted one by one until the room one leaves, with the gaps beside it, fits. When every record holds a texture, the
/// oldest evictable one is evicted for its record. The add fails, and is counted, only when evicting every evictable
/// texture would leave no gap that fits or no record: then nothing is evicted. The cache writes nothing to VRAM: the
/// program writes the texture at vram.
///
/// Its cost, by what it has to do (#968):
/// - A gap fits: the same whatever the cache holds. The list to take from is read off a bitmap, and at most two gaps
///   of the size's own list are tried before a larger one is taken.
/// - No gap fits, and it evicts: the same work again for each texture evicted, after two looks. One is at every gap
///   of the size's own list, all shorter than it by less than 1/16: none for a size under 32 units (1 KB), and the
///   only part that more textures held can make longer. The other is at the textures beside the oldest one, as many as
///   it takes to see that evicting makes the room; when kept textures shut the oldest one in on both sides, it goes
///   on along the region to the first run of evictable textures and gaps that is large enough.
/// - It fails: that second look, over every texture held, once. Until the next frame or texture_cache_remove(), the
///   adds of a size known not to fit fail at once; so does every add while every texture is kept.
///
/// Measured on the emulator, not on the console (sdk/tests/texture_cache_cost.py, 23-12-2026, chevoz fb2acf6d with the
/// console's memory costs, the SH-2's cache purged before each call, 320 dots on NTSC): microseconds an add with 1400
/// textures held, the records in high work RAM: 54 with a gap that fits, 113 evicting, 2204 for a frame's first
/// failure; in low work RAM: 73, 150 and 6714. Before #968 an add walked every texture held: 1.4 to 4.3 ms each on
/// the native with 1400 records in low work RAM (OutRunners' port). //? The console hasn't run it.
///
/// The key must not be in the cache already (find it first): a debug build asserts it.
///
/// @param cache The cache.
/// @param key0 The key's first word.
/// @param key1 The key's second word.
/// @param key2 The key's third word: 0 for a key of two words.
/// @param size The texture's bytes; 0 places nothing and counts nothing.
/// @return The texture, its user word 0, or NULL when it can't be placed.
///
/// ### Example
/// @code{.c}
/// extern uint32_t place, shape, width, height; // the picture's
/// extern texture_cache_t cache; // from texture_cache_init
/// texture_cache_entry_t *texture = texture_cache_add(&cache, place, shape, 0, width * height / 2);
/// if (texture != NULL) {
/// 	// write the 4-bit picture at texture->vram before the VDP1 draws it
/// }
/// @endcode
texture_cache_entry_t *texture_cache_add(texture_cache_t *cache, uint32_t key0, uint32_t key1, uint32_t key2,
    uint32_t size);

/// Places a texture of size bytes, rounded up to TEXTURE_CACHE_UNIT, under this key, from one end of the region, marked
/// as used by the current frame. Counting from that end, it takes the first run of gaps and evictable textures together
/// (last used before the kept frames, whatever their age) that holds the texture, evicts those of the run that lie
/// where the texture goes and no others, and places it against that end's side of the run: in other words, at the place
/// nearest that end that no kept texture lies on. The kept textures are never moved or evicted. The add fails, and is
/// counted, only when no run holds the texture, or when every record holds a kept texture: then nothing is evicted.
/// The cache writes nothing to VRAM: the program writes the texture at vram.
///
/// When every record holds a texture and this one's place needed no eviction, the oldest evictable texture is evicted
/// for its record, as in texture_cache_add().
///
/// When to use it: when the program knows how long its textures last. Those it draws for long go to one end and those
/// it draws for a few frames to the other, always the same end for the same kind. In a model of OutRunners' port's
/// region (484 KB, some 150 textures of 32 bytes to 32 KB), played over its races, 5.9 % of the frames had a texture
/// missing in the races its lists of textures had never seen, against 7.4 % with texture_cache_add() and 9 % with a
/// region for each kind (#988). With textures of one kind, or when nothing is known of them, texture_cache_add() is the
/// one to use: it walks no textures to place one, and it evicts the oldest, while this evicts what is in the way, which
/// may have been drawn a few frames ago and be asked for again.
///
/// Its cost: a walk of the textures held, by address, from that end to the run it takes, one record read for each; then
/// the work of an eviction for each texture evicted, and the placing, which don't grow with the textures held. An add
/// that fails walks them all, once: until the next frame or texture_cache_remove(), the adds of either function of a
/// size known not to fit fail at once.
///
/// Measured on the emulator, not on the console, as texture_cache_add()'s: microseconds an add with 150 and with 600
/// textures held, the records in high work RAM: 51 and 50 into a gap at its own end, 88 and 88 evicting what lies
/// there, 306 and 1078 into a gap at the other end, behind every texture; in low work RAM: 67 and 64, 109 and 109, 803
/// and 3038. The walk is some 46 cycles a texture in high work RAM and 132 in low. //? The console hasn't run it.
///
/// The key must not be in the cache already (find it first): a debug build asserts it.
///
/// @param cache The cache.
/// @param key0 The key's first word.
/// @param key1 The key's second word.
/// @param key2 The key's third word: 0 for a key of two words.
/// @param size The texture's bytes; 0 places nothing and counts nothing.
/// @param end The end of the region it is placed from.
/// @return The texture, its user word 0, or NULL when it can't be placed.
///
/// ### Example
/// @code{.c}
/// extern uint32_t place, shape, bytes; // the picture's
/// extern bool scenery;                 // the course's, drawn for long, or the car's, for a few frames
/// extern texture_cache_t cache;        // from texture_cache_init
/// texture_cache_entry_t *texture = texture_cache_add_end(&cache, place, shape, 0, bytes,
///     scenery ? TEXTURE_CACHE_END_LOW : TEXTURE_CACHE_END_HIGH);
/// if (texture != NULL) {
/// 	// write the picture at texture->vram before the VDP1 draws it
/// }
/// @endcode
texture_cache_entry_t *texture_cache_add_end(texture_cache_t *cache, uint32_t key0, uint32_t key1, uint32_t key2,
    uint32_t size, texture_cache_end_t end);

/// Takes a texture out of the cache, kept or not, without counting an eviction: for a texture whose load failed,
/// or that the program knows it won't draw again.
///
/// @param cache The cache.
/// @param texture A texture texture_cache_find(), texture_cache_add() or texture_cache_add_end() gave, still in the
///        cache.
///
/// ### Example
/// @code{.c}
/// extern uint32_t place, shape, bytes; // the picture's
/// extern bool read_picture(uint32_t place, void *vram); // the program's own
/// extern texture_cache_t cache; // from texture_cache_init
/// texture_cache_entry_t *texture = texture_cache_add(&cache, place, shape, 0, bytes);
/// if ((texture != NULL) && !read_picture(place, texture->vram)) {
/// 	texture_cache_remove(&cache, texture);
/// }
/// @endcode
void texture_cache_remove(texture_cache_t *cache, texture_cache_entry_t *texture);

/// The texture just above another in VRAM, for a program that walks them by place. Marks nothing as used.
///
/// @param cache The cache.
/// @param texture One of its textures, or NULL to start.
/// @return The one above it, or the lowest one with NULL; NULL when there is none.
///
/// ### Example
/// @code{.c}
/// extern texture_cache_t cache; // made before
/// uint32_t bytes = 0;
/// for (texture_cache_entry_t *t = texture_cache_above(&cache, NULL); t != NULL; t = texture_cache_above(&cache, t)) {
/// 	bytes += t->size; // as stats' bytes_used
/// }
/// @endcode
texture_cache_entry_t *texture_cache_above(const texture_cache_t *cache, const texture_cache_entry_t *texture);

/// The counts and what the cache holds now. The largest gap is found by walking the textures held, one step each.
///
/// @param cache The cache.
/// @param stats Where the counts are written.
///
/// ### Example
/// @code{.c}
/// extern const texture_cache_t cache; // from texture_cache_init
/// texture_cache_stats_t stats;
/// texture_cache_stats_get(&cache, &stats);
/// // stats.misses - last.misses textures were loaded this frame
/// @endcode
void texture_cache_stats_get(const texture_cache_t *cache, texture_cache_stats_t *stats);

__END_DECLS

#endif /* !_LAYER2D_TEXTURE_CACHE_H_ */
