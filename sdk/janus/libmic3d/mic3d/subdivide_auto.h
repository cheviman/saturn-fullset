/**
 *    Name:         mic3d/subdivide_auto.h
 *    Description:  Textured faces near the eye drawn in pieces by themselves (#959): how many, by how far the texture
 *                  would slide on the screen, and the pieces' characters made when a face first needs them.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file mic3d/subdivide_auto.h
 * @brief Textured faces near the eye drawn in as many pieces as they need, with nothing prepared by the program.
 *
 * The VDP1 steps a texture evenly along the sides of the shape it draws, and perspective doesn't: between a near corner
 * and a far one, a dot of the texture lies away from its place. That slide is worst inside the side and grows with the
 * side's length on the screen and with how many times farther one corner is than the other: L (sqrt(r) - 1) /
 * (sqrt(r) + 1) dots for a side of L dots whose far end is r times as far as its near one. render_subdivide_set() with
 * pieces of the program's own (tlist_pieces_make()) lowers it on the textures and at the distance the program picks.
 * With render_subdivide_auto_set() libmic3d picks, face by face:
 *
 * - A face whose texture slides no more than limit dots is drawn whole.
 * - Any other is drawn in 2, 4 or 8 columns, rows or both, the fewest that bring the piece nearest the eye under the
 *   limit, up to columns_max and rows_max.
 * - Rows cost no memory: each piece is some of the texture's own rows. Columns need a copy of the texture, cut, in the
 *   region of VDP1 VRAM the program gives: it is made at the render_end() of the first frame a face asks for it, which
 *   draws the face whole, and its room goes to another once no face has drawn it for kept_frames frames. A face whose
 *   copy has no room is drawn whole.
 *
 * What the program had set stays: a texture with pieces of its own (tlist_pieces_set()) is drawn with those, by
 * render_subdivide_set()'s distance alone, and no face farther than that distance is asked for its slide.
 * RENDER_SUBDIVIDE_ALWAYS leaves it to the slide, and RENDER_SUBDIVIDE_NEVER, the default, draws every face whole.
 *
 * The idea, and 8 dots as the limit, are Jo Engine's (Johannes Fetz, MIT), which cuts a model where its texture would
 * slide more than that; the formula and the code are libmic3d's own.
 *
 * ### What it costs
 *
 * Each piece is a command, and lit or with Gouraud shading a table of light_gst_set()'s pool, so a program leaves room
 * for the pieces of what can be near the eye at once. A mesh with a bound (mesh_bound_make()) that is far enough for
 * its size pays one test, and draws as with nothing set.
 *
 * ### Textures that change
 *
 * A copy is of the dots the texture had. When the program writes others in a place textures are drawn from, it calls
 * subdivide_auto_changed(). A texture set (mic3d/texture_set.h) moves textures all the time: its load function is where
 * to call it. A texture with end codes on (the face's CMDPMOD, end_code_disable at 0) is cut in rows only, since the
 * VDP1 counts them again in each piece.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d.h>
 * #include <mic3d/subdivide_auto.h>
 *
 * #define COPIES 32
 *
 * extern vdp1_vram_t free_vram; // VDP1 VRAM the program has free, on 20H bytes, and its bytes
 * extern uint32_t free_vram_size;
 *
 * static subdivide_auto_t pieces;
 * static texture_cache_entry_t records[COPIES];
 *
 * void start(void) {
 * 	const subdivide_auto_config_t config = {
 * 		.vram = (void *)free_vram, .vram_size = free_vram_size, .records = records, .records_count = COPIES
 * 	};
 * 	subdivide_auto_init(&pieces, &config);
 * 	render_subdivide_auto_set(&pieces);
 * 	render_subdivide_set(RENDER_SUBDIVIDE_ALWAYS);
 * }
 * @endcode
 */

#ifndef _MIC3D_SUBDIVIDE_AUTO_H_
#define _MIC3D_SUBDIVIDE_AUTO_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <mic3d/types.h>
#include <texture_cache.h>

__BEGIN_DECLS

/// The dots a texture may slide when the program gives no limit.
#define SUBDIVIDE_AUTO_LIMIT_DEFAULT 8
/// The most columns and rows when the program gives none: a face of 4 by 4 pieces is 16 commands.
#define SUBDIVIDE_AUTO_PIECES_DEFAULT 4
/// The most columns, and the most rows, there can be.
#define SUBDIVIDE_AUTO_PIECES_MAX 8

/// The copies a frame can ask for: the faces past them ask in the next one.
#define SUBDIVIDE_AUTO_ASKS_COUNT 8

/// What it is made with: the memory is the program's, and stays in use until render_subdivide_auto_set() is given
/// another or NULL. What is 0 takes its default.
typedef struct subdivide_auto_config {
	/// The region of VDP1 VRAM for the textures cut in columns, on TEXTURE_CACHE_UNIT, or NULL to cut in rows only.
	void *vram;
	/// Its bytes. A texture's copy takes as many as the texture, and one for each number of columns.
	uint32_t vram_size;
	/// Memory for the copies' records.
	texture_cache_entry_t *records;
	/// How many: the most copies there are at once.
	uint32_t records_count;
	/// The most bytes copied in a frame, by the CPU, or 0 for no limit. The first copy of a frame is made whatever its
	/// size.
	uint32_t copy_max;
	/// The dots a texture may slide on the screen, or 0 for SUBDIVIDE_AUTO_LIMIT_DEFAULT.
	uint16_t limit;
	/// The most columns, 1, 2, 4 or 8, or 0 for SUBDIVIDE_AUTO_PIECES_DEFAULT.
	uint8_t columns_max;
	/// The most rows, the same.
	uint8_t rows_max;
	/// The frames whose copies are kept, or 0 for TEXTURE_CACHE_KEPT_FRAMES_DEFAULT (texture_cache.h).
	uint8_t kept_frames;
} subdivide_auto_config_t;

/// What the last render_end() did with the copies.
typedef struct subdivide_auto_stats {
	/// The copies the frame's faces asked for that weren't there.
	uint32_t asked;
	/// The ones made.
	uint32_t copied;
	/// The bytes copied.
	uint32_t copied_bytes;
	/// The ones there was no room for: their faces are drawn whole.
	uint32_t no_room;
	/// The ones left for another frame, by copy_max or because their texture was being written.
	uint32_t delayed;
	/// The bytes of the region the copies have.
	uint32_t bytes_used;
} subdivide_auto_stats_t;

/// A copy a face asked for. Its own.
typedef struct subdivide_auto_ask {
	/// The texture, as texture_t's two words.
	uint32_t texture;
	/// The columns, over the colour mode.
	uint32_t shape;
} subdivide_auto_ask_t;

/// The pieces libmic3d picks. Its fields are its own.
typedef struct subdivide_auto {
	/** The copies. */
	texture_cache_t cache;
	/** The copies this frame's faces ask for. */
	subdivide_auto_ask_t asks[SUBDIVIDE_AUTO_ASKS_COUNT];
	/** How many. */
	uint32_t asks_count;
	/** The VDP1 VRAM subdivide_auto_changed() was given in this frame, from its first byte to past its last. */
	uint32_t changed_first;
	/** Past its last. */
	uint32_t changed_end;
	/** The most bytes copied in a frame. */
	uint32_t copy_max;
	/** The depth of the near plane in sort lists, in 16ths, for the mesh being drawn. */
	uint32_t near_lists;
	/** The dots a texture may slide. */
	uint16_t limit;
	/** The most columns. */
	uint8_t columns_max;
	/** The most rows. */
	uint8_t rows_max;
	/** What the last render_end did. */
	subdivide_auto_stats_t stats;
} subdivide_auto_t;

/// Makes it, with no copies yet.
///
/// @param pieces What to make.
/// @param config Its memory and options; not kept.
/// @return 0, or -1 when the region or the records are none or off their unit, or an option is out of its range.
///
/// ### Example
/// @code{.c}
/// extern const subdivide_auto_config_t config; // the program's own, as the header's example fills it
/// static subdivide_auto_t pieces;
/// if (subdivide_auto_init(&pieces, &config) != 0) {
/// 	// the region isn't on 20H bytes
/// }
/// @endcode
int subdivide_auto_init(subdivide_auto_t *pieces, const subdivide_auto_config_t *config);

/// Has the faces near the eye drawn in pieces by how far their texture would slide, from the next mesh on, while
/// render_subdivide_set()'s distance isn't RENDER_SUBDIVIDE_NEVER. Not between a mesh and its frame's render_end().
///
/// @param pieces What subdivide_auto_init() made, or NULL for none, as mic3d_init() leaves it.
///
/// ### Example
/// @code{.c}
/// #include <mic3d.h>
///
/// extern subdivide_auto_t pieces; // from subdivide_auto_init
/// render_subdivide_auto_set(&pieces);
/// render_subdivide_set(FIX16(40.0)); // no face past 40 units is asked
/// @endcode
void render_subdivide_auto_set(subdivide_auto_t *pieces);

/// The dots of some of VDP1 VRAM are being changed: the copies of the textures in it are made again when a face asks
/// for them, two frames after this one or later: a DMA of Janus's queue has put the new dots there, and no list being
/// drawn reads the old copy. Meanwhile those faces are drawn whole, and so is always one whose texture changes every
/// frame. Before the frame's meshes, so that they are.
///
/// @param pieces What subdivide_auto_init() made.
/// @param vram The first byte.
/// @param size The bytes.
///
/// ### Example
/// @code{.c}
/// #include <mic3d/texture_set.h>
///
/// extern subdivide_auto_t pieces; // from subdivide_auto_init
///
/// // a texture set's load function (texture_set_config_t)
/// bool load(void *dst, const void *src, uint32_t size) {
/// 	subdivide_auto_changed(&pieces, dst, size);
/// 	return texture_set_load(dst, src, size);
/// }
/// @endcode
void subdivide_auto_changed(subdivide_auto_t *pieces, const void *vram, uint32_t size);

/// What the last render_end() did with the copies.
///
/// @param pieces What subdivide_auto_init() made.
/// @return Its counts; they stay its own.
///
/// ### Example
/// @code{.c}
/// #include <stdio.h>
///
/// extern const subdivide_auto_t pieces; // from subdivide_auto_init
/// const subdivide_auto_stats_t *stats = subdivide_auto_stats_get(&pieces);
/// printf("%lu copies made, %lu with no room\n", (unsigned long)stats->copied, (unsigned long)stats->no_room);
/// @endcode
const subdivide_auto_stats_t *subdivide_auto_stats_get(const subdivide_auto_t *pieces);

__END_DECLS

#endif /* !_MIC3D_SUBDIVIDE_AUTO_H_ */
