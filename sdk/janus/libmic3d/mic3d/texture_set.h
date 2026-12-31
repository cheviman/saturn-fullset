/**
 *    Name:         texture_set.h
 *    Description:  A texture list whose textures live in work RAM or the RAM cartridge and are in VDP1 VRAM only while
 *                  they are drawn (#700): each frame the program says which ones its meshes need and how many dots of
 *                  the screen they cover, and the set loads them, the largest on the screen first and up to so many
 *                  bytes a frame, evicts what nothing uses, the oldest and smallest first, and draws what doesn't fit
 *                  with a small version of the same texture that is always there.
 *    Version:      0.1.1
 *    Created:      24-12-2026
 *    Modified:     31-12-2026 (0.1.1: a load in the DMA queue is drawn small until it has been sent, #1264)
 *    Author:       Sebastian Toyos
 *
 *    The places are liblayer2d's texture_cache (#904): a program that uses the set names both libraries, LIBRARIES
 *    mic3d layer2d. mic3d.h doesn't include this header, and a program that doesn't use the set links none of it.
 */

/**
 * @file
 * @brief A texture list whose textures live in work RAM or the RAM cartridge and are in VDP1 VRAM only while they are
 * drawn (#700).
 *
 * With tlist_set() alone, every texture a scene can use is in VDP1 VRAM for the whole scene. A texture set takes that
 * list over: it writes the place of each texture in it (texture_t's vram_index and size), frame by frame, and
 * render_mesh_xform() draws from it as from any other list.
 *
 * A frame is: texture_set_frame_begin(); for every mesh, texture_set_mesh_need(), which says how many dots of the
 * screen each of its textures covers; texture_set_frame_load(); and then the meshes, with render_mesh_xform(). The
 * needs come first because the choice is made over all of them.
 *
 * ### Which textures are in VRAM
 *
 * - The ones the frame needs that are there already stay where they are.
 * - The others are loaded, the one that covers most first, up to upload_max bytes a frame (one texture larger than
 *   that is loaded alone).
 * - Room is made by evicting textures no list in flight uses: the one unused for longest goes first, and of those last
 *   used in the same frame, the one that covered least.
 * - When what the frame needs doesn't fit whole, a texture takes the place of the ones beside one another that cover
 *   least, if it covers over 1.5 times the dots of all of them. The VDP1 may be reading those, so they are drawn small
 *   for kept_frames frames first, and the change is seen then.
 * - What isn't in VRAM is drawn with its small version, TEXTURE_SET_SMALL_BYTES of it: the same faces, commands and
 *   colour mode, with the texture's dots taken 8 across. The set makes them at its start, and they stay in VRAM.
 * - A load left in Janus's DMA queue (vdp_dma_enqueue(), which texture_set_load() uses for high work RAM and the
 *   cartridge) reaches VRAM at the next VBLANK-IN, and vdp1_sync_render() doesn't wait for it: the texture is drawn
 *   small in the frame that loaded it, and whole from the first texture_set_frame_load() after that VBLANK-IN that
 *   needs it. A load made at once, as from low work RAM, is whole in its own frame. A texture that a scene needs only
 *   for one frame is loaded ahead with texture_set_need(set, texture, 0).
 *
 * So no frame waits for a load, stops for want of VRAM, or shows another texture's dots, and texture_set_stats_get()
 * says how many textures were drawn small and why.
 *
 * ### What the program keeps
 *
 * The set moves characters only. A 4-bit texture's lookup table stays where the program put it, and so does a texture
 * that isn't in work RAM (a source with no data): the set leaves its texture_t as it is. That is what a texture drawn
 * in pieces (tlist_pieces_set()) needs, since its pieces are made from where it is.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d.h>
 * #include <mic3d/texture_set.h>
 *
 * #define TEXTURES_COUNT 96
 *
 * extern const texture_source_t sources[TEXTURES_COUNT]; // the program's textures, in work RAM
 * extern texture_t textures[TEXTURES_COUNT]; // their sizes; the set writes their places
 * extern const mesh_t house; // its texture_slot is an index of textures
 * extern fix16_mat43_t house_world;
 *
 * static texture_set_t set;
 * static texture_set_entry_t entries[TEXTURES_COUNT];
 * static texture_cache_entry_t records[TEXTURES_COUNT];
 * static texture_need_t house_needs[8];
 * static uint32_t house_needs_count;
 *
 * void start(void) {
 * 	vdp1_vram_partitions_t partitions;
 * 	vdp1_vram_partitions_get(&partitions);
 * 	const texture_set_config_t config = {
 * 		.vram = partitions.texture_base, .vram_size = partitions.texture_size,
 * 		.textures = textures, .sources = sources, .entries = entries, .records = records, .count = TEXTURES_COUNT,
 * 		.upload_max = 32 * 1024
 * 	};
 * 	texture_set_init(&set, &config);
 * 	tlist_set(textures, TEXTURES_COUNT);
 * 	house_needs_count = texture_needs_make(&house, house_needs, 8);
 * }
 *
 * void frame(void) {
 * 	texture_set_frame_begin(&set);
 * 	const bool seen = texture_set_mesh_need(&set, &house, house_needs, house_needs_count, &house_world);
 * 	texture_set_frame_load(&set);
 * 	if (seen) {
 * 		render_mesh_xform(&house, &house_world);
 * 	}
 * 	render_end();
 * }
 * @endcode
 */

#ifndef _MIC3D_TEXTURE_SET_H_
#define _MIC3D_TEXTURE_SET_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <mic3d/types.h>
#include <texture_cache.h>

__BEGIN_DECLS

/// The bytes of a texture's small version: one unit a character starts on (20H, ST-013-R3 §6.5, p. 103), which is 8
/// dots across, the least a character has (§6.6, p. 104), by 2 rows in 16-bit colour, 4 in 8 bits a dot and 8 in 4.
#define TEXTURE_SET_SMALL_BYTES 0x20

/// The classes the textures of a frame are ordered by: 4 for each doubling of the dots they cover, up to
/// TEXTURE_SET_DOTS_MAX. The set chooses between classes, so that ordering a frame's needs is one walk of them.
#define TEXTURE_SET_CLASSES 68
/// The most dots a texture counts for: over a whole screen's without interlace (704 x 256), so more tells nothing
/// apart.
#define TEXTURE_SET_DOTS_MAX 0x3FFFF

/// A texture takes the places of others the frame needs too when it covers more dots than all of them together and this
/// shift of them more, half: with no margin, two that cover about the same would take turns.
#define TEXTURE_SET_TAKE_SHIFT 1

/// A texture in work RAM: its character, as the VDP1 reads it.
typedef struct texture_source {
	/// Its dots, on 4 bytes, in high work RAM or the RAM cartridge, where the SCU's DMA takes them from, or in low work
	/// RAM, where the CPU copies them. NULL for a texture the program places itself, which the set leaves alone.
	const void *data;
	/// Its bytes: width by height by the bits of a dot. The set takes the bits of a dot from it.
	uint32_t size;
} texture_source_t;

/// How much of the screen a texture of a mesh covers, for the mesh's size on it (texture_needs_make()).
typedef struct texture_need {
	/// Its index in the texture list.
	texture_slot_t texture;
	/// The area of the mesh's faces that have it, in 256ths of the square of its sphere's radius.
	uint16_t area;
} texture_need_t;

/// The set's record of a texture: its own, the program only gives the memory.
typedef struct texture_set_entry {
	/// The dots it covers in this frame.
	uint32_t dots;
	/// The next one needed in this frame.
	uint16_t needed_next;
	/// The next one of its class.
	uint16_t class_next;
	/// The texture's own size, as texture_t's.
	uint16_t size;
	/// Its small version's.
	uint16_t small_size;
	/// Its record in the cache, while it is needed and in VRAM.
	uint16_t record;
	/// Whether this frame needs it, and whether it is in VRAM.
	uint8_t state;
	/// The frames it is still drawn small to leave its place to a larger one.
	uint8_t yields;
	/// The frames it waits for the places of the ones it asked to go.
	uint8_t waits;
	/// The class of its dots.
	uint8_t class_index;
} texture_set_entry_t;

/// What a set did in its last frame, by textures but for the bytes.
typedef struct texture_set_stats {
	/// The textures the frame needs.
	uint32_t needed;
	/// The ones that were in VRAM already, and drawn whole.
	uint32_t resident;
	/// The ones loaded.
	uint32_t loaded;
	/// The bytes loaded.
	uint32_t loaded_bytes;
	/// The ones evicted to make room.
	uint32_t evicted;
	/// The ones drawn small: those left without a place, and those whose load still waits in the DMA queue, loaded in
	/// this frame or before it.
	uint32_t small;
	/// Of them, the ones left for a later frame by upload_max, or because Janus's DMA queue was full.
	uint32_t delayed;
	/// The ones there was no room for.
	uint32_t no_room;
	/// The bytes of VRAM the set's textures have, the small versions aside.
	uint32_t bytes_used;
} texture_set_stats_t;

/// Copies a texture to VDP1 VRAM: false when it can't in this frame, and nothing is copied then. Either the dots are there
/// when it returns, or they are in Janus's DMA queue (vdp_dma_enqueue(), vdp_dma_xfer_enqueue()), which the set sees; a
/// copy still going in any other way would be drawn before it ends.
typedef bool (*texture_set_load_t)(void *dst, const void *src, uint32_t size);

/// What a set is made with: all the memory is the program's, and stays the set's while it is used.
typedef struct texture_set_config {
	/// The region of VDP1 VRAM the set has, on TEXTURE_CACHE_UNIT. The small versions take the first
	/// count * TEXTURE_SET_SMALL_BYTES.
	void *vram;
	/// Its bytes.
	uint32_t vram_size;
	/// The texture list: each one's size filled in, as texture_t has it. The set writes vram_index and size from then
	/// on, so they are filled in again before another texture_set_init() with the same list.
	texture_t *textures;
	/// Where each texture is in work RAM.
	const texture_source_t *sources;
	/// Memory for the set's records, count of them.
	texture_set_entry_t *entries;
	/// Memory for the cache's records, count of them.
	texture_cache_entry_t *records;
	/// The textures in the list.
	uint16_t count;
	/// The frames whose textures are kept, or 0 for TEXTURE_CACHE_KEPT_FRAMES_DEFAULT (texture_cache.h).
	uint8_t kept_frames;
	/// The most bytes loaded in a frame, or 0 for no limit.
	uint32_t upload_max;
	/// What copies a texture to VRAM, or NULL for texture_set_load().
	texture_set_load_t load;
} texture_set_config_t;

/// A set of textures. Its fields are the set's.
typedef struct texture_set {
	/** The cache that places the textures. */
	texture_cache_t cache;
	/** The texture list. */
	texture_t *textures;
	/** Where each texture is in work RAM. */
	const texture_source_t *sources;
	/** The records, one a texture. */
	texture_set_entry_t *entries;
	/** What copies a texture to VRAM. */
	texture_set_load_t load;
	/** The most bytes a frame. */
	uint32_t upload_max;
	/** The cache's evictions up to the last frame. */
	uint32_t evictions;
	/** CMDSRCA of the first small version. */
	uint16_t small_index;
	/** The textures in the list. */
	uint16_t count;
	/** The first texture this frame needs. */
	uint16_t needed;
	/** The frames whose textures are kept. */
	uint8_t kept_frames;
	/** What the last frame did. */
	texture_set_stats_t stats;
} texture_set_t;

/// Makes a set: every texture is out of VRAM, and its small version is written there by the CPU, so it is called while
/// the VDP1 draws nothing from the region.
///
/// @param set The set to make.
/// @param config Its memory and options; not kept.
/// @return 0, or -1 when the region has no room for the small versions and a unit more, or is off its unit.
///
/// ### Example
/// @code{.c}
/// extern const texture_set_config_t config; // the program's own, as the header's example fills it
/// static texture_set_t set;
/// if (texture_set_init(&set, &config) != 0) {
/// 	// the region is too small for that many textures
/// }
/// @endcode
int texture_set_init(texture_set_t *set, const texture_set_config_t *config);

/// Starts a frame: nothing is needed yet, and a texture drawn without being needed is drawn small. After the last
/// frame's render_end().
///
/// @param set The set.
///
/// ### Example
/// @code{.c}
/// extern texture_set_t set; // made before
/// texture_set_frame_begin(&set);
/// @endcode
void texture_set_frame_begin(texture_set_t *set);

/// Says the frame needs a texture, and how many dots of the screen it covers, for a program that knows it by itself;
/// texture_set_mesh_need() says it of a mesh. Said again, the dots add up. With 0 dots it is loaded after every other
/// one and takes no place from any: a texture the next frames will need, loaded ahead.
///
/// @param set The set.
/// @param texture Its index in the list.
/// @param dots The dots it covers.
///
/// ### Example
/// @code{.c}
/// extern texture_set_t set; // made before
/// texture_set_need(&set, 3, 64 * 64); // a sign 64 dots by 64 on the screen
/// texture_set_need(&set, 4, 0); // the next street's
/// @endcode
void texture_set_need(texture_set_t *set, texture_slot_t texture, uint32_t dots);

/// Chooses what of the frame's needs is in VRAM, loads what is missing and writes the texture list. After the needs,
/// and before the meshes are drawn.
///
/// @param set The set.
///
/// ### Example
/// @code{.c}
/// extern texture_set_t set; // made before
/// texture_set_frame_load(&set);
/// @endcode
void texture_set_frame_load(texture_set_t *set);

/// What the last texture_set_frame_load() did.
///
/// @param set The set.
/// @return Its figures, good until the next one.
///
/// ### Example
/// @code{.c}
/// extern texture_set_t set; // made before
/// const texture_set_stats_t *stats = texture_set_stats_get(&set);
/// if (stats->no_room > 0) {
/// 	// the frame needs more textures than the region holds
/// }
/// @endcode
const texture_set_stats_t *texture_set_stats_get(const texture_set_t *set);

/// Works out which textures a mesh has and how much of it each covers, once, when the mesh is loaded.
///
/// @param mesh The mesh; it must have a sphere (satasset's have, or mesh_bound_make()).
/// @param needs The memory for them: a need a texture.
/// @param needs_max How many fit.
/// @return How many there are.
///
/// ### Example
/// @code{.c}
/// extern const mesh_t house; // the program's own
/// static texture_need_t needs[8];
/// uint32_t needs_count = texture_needs_make(&house, needs, 8);
/// @endcode
uint32_t texture_needs_make(const mesh_t *mesh, texture_need_t *needs, uint32_t needs_max);

/// Says the frame needs a mesh's textures, by how large the mesh is on the screen: its sphere's radius in dots at its
/// distance, and of it what each texture's faces are. A mesh render_cull_set()'s tests leave out needs none.
///
/// Divides with the DIVU: not from an interrupt handler (cpu/divu.h).
///
/// @param set The set.
/// @param mesh The mesh.
/// @param needs Its textures, as texture_needs_make() gave them.
/// @param needs_count How many.
/// @param world_matrix The mesh's world transformation matrix.
/// @return Whether anything of the mesh can be seen: when not, it needn't be drawn.
///
/// ### Example
/// @code{.c}
/// extern texture_set_t set; // made before
/// extern const mesh_t house;
/// extern const texture_need_t house_needs[];
/// extern uint32_t house_needs_count;
/// extern fix16_mat43_t house_world;
/// bool seen = texture_set_mesh_need(&set, &house, house_needs, house_needs_count, &house_world);
/// @endcode
bool texture_set_mesh_need(texture_set_t *set, const mesh_t *mesh, const texture_need_t *needs, uint32_t needs_count,
    const fix16_mat43_t *world_matrix);

/// Copies a texture to VDP1 VRAM, as a set does unless it is told otherwise: from high work RAM or the cartridge by the
/// SCU's DMA at the next VBLANK-IN, through Janus's queue, and from low work RAM, which the SCU doesn't reach
/// (scu/dma.h), by the CPU at once.
///
/// @param dst Where, in VDP1 VRAM.
/// @param src The dots, on 4 bytes, which must stay as they are until that VBLANK-IN has passed.
/// @param size Their bytes.
/// @return false when Janus's queue has no room in this frame, and nothing is copied then.
///
/// ### Example
/// @code{.c}
/// extern void *place; // in VDP1 VRAM, the program's own
/// extern const uint32_t dots[2048];
/// if (!texture_set_load(place, dots, sizeof(dots))) {
/// 	// the queue is full: the next frame
/// }
/// @endcode
bool texture_set_load(void *dst, const void *src, uint32_t size);

__END_DECLS

#endif /* !_MIC3D_TEXTURE_SET_H_ */
