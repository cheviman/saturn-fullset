/**
 *    Name:         usage.h
 *    Description:  What is used of VDP2 VRAM and colour RAM (#388): the ranges a program and liblayer2d's layers
 *                  add, dbgio's own and the colour RAM the libraries' palettes told dbgio, and what is left.
 *    Version:      0.1.1
 *    Created:      02-12-2026
 *    Modified:     18-12-2026 (0.1.1: an example for every function, #44);
 *                  02-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_VDP2_USAGE_H_
#define _JANUS_VDP2_USAGE_H_

/// @file
/// @brief Declares vdp2_usage: which VDP2 VRAM and colour RAM ranges a program and the libraries have
/// claimed, and what is left.

#include <sys/cdefs.h>

#include <stdbool.h>
#include <stdint.h>

__BEGIN_DECLS

/// @defgroup VDP2_USAGE What is used of VDP2 VRAM and colour RAM
/// @{

// The VDP2 has no record of what is placed in its memories: whoever writes there knows. So what is used is what is
// said, from four places, counted once where they overlap:
// - the ranges added with vdp2_usage_add: the program's own (a back screen's table, a bit map placed by address),
//   and a layer's, which plane_layer_usage_add and rotation_layer_usage_add (liblayer2d) add from where its pieces
//   went;
// - dbgio's while it is started with its default parameters: DBGIO_VDP2_DEFAULT_BANK's last dbgio_vdp2_default_size()
//   bytes, and its 16 colours (dbgio.h);
// - the colour RAM the libraries' palettes take: what liblayer2d's planes, rotation screens and sprite formats told
//   dbgio_vdp2_cram_claim, which they do whatever the program asks;
// - nothing else. What isn't said is free here, whatever the VDP2 reads there.
//
// Ranges are added by those who place things, so this is a query and not a watch over the memory: the placements
// happen as the program runs (plane_layer_set works out its plan then), and a build step doesn't know them. A
// program that never calls these functions links none of it (#388's Done when).
//
// Offsets are bytes from the memory's start: VDP2_VRAM_ADDR(0, 0) and VDP2_CRAM_ADDR(0). Colour RAM's size is the
// mode's in force (vdp2/cram.h): in mode 0 the VDP2 writes each entry in both halves (ST-058-R2 Figure 3.10, p.
// 44), so it is VDP2_CRAM_MODE_0_SIZE, and a range in the second half counts as the first's.

/// @brief Which VDP2 memory a usage query or range refers to.
typedef enum vdp2_usage_memory {
	/// @brief The VDP2's VRAM.
	VDP2_USAGE_VRAM,
	/// @brief The VDP2's colour RAM (CRAM).
	VDP2_USAGE_CRAM,
	/// @brief The number of VDP2 memories tracked; not a real memory.
	VDP2_USAGE_MEMORIES
} vdp2_usage_memory_t;

/// @brief What is used and free of one VDP2 memory: its bytes, used and free, used + free = size.
typedef struct vdp2_usage {
	// The memory's bytes, used and free, used + free = size.
	/// @brief The memory's bytes in all: used + free = size.
	uint32_t size;
	/// @brief Bytes claimed by the ranges kept, counted once where they overlap.
	uint32_t used;
	/// @brief Bytes no range claims; free here whatever the VDP2 reads there.
	uint32_t free;
} vdp2_usage_t;

// The ranges vdp2_usage_add keeps, the two memories' together. A scroll layer adds at most 11 (four pattern name
// tables and four tile sets, two line scroll tables and the cell scroll table), a rotation layer 7.
/// @brief Maximum number of ranges vdp2_usage_add can keep across both memories.
#define VDP2_USAGE_RANGES	48

/// @brief Adds [@p offset, @p offset + @p size) of @p memory, for @p owner (any address that names who placed it,
/// as a layer's). A @p size of 0 adds nothing. false, with nothing added, when VDP2_USAGE_RANGES are kept.
/// @details Stops with an assert when the range goes past the memory's end.
/// @param owner Address that names who placed the range, such as a layer's pointer.
/// @param memory Which VDP2 memory the range belongs to.
/// @param offset Start byte of the range from the memory's beginning.
/// @param size Length in bytes of the range to add.
/// @return true when added or when size is 0, false when no room remains.
///
/// ### Example
/// @code{.c}
/// extern const void *const layer; // who places the range: the program's layer
/// extern const uint32_t offset; // the range's first byte in VRAM
/// if (!vdp2_usage_add(layer, VDP2_USAGE_VRAM, offset, 4096)) {
/// 	// no room left for the range
/// }
/// @endcode
extern bool vdp2_usage_add(const void *owner, vdp2_usage_memory_t memory, uint32_t offset, uint32_t size);

/// @brief Takes away every range @p owner added, in both memories.
/// @param owner Address of the ranges to remove, as passed to vdp2_usage_add.
///
/// ### Example
/// @code{.c}
/// extern const void *const layer; // the owner given to vdp2_usage_add
/// vdp2_usage_clear(layer); // its ranges in VRAM and colour RAM free again
/// @endcode
extern void vdp2_usage_clear(const void *owner);

/// @brief What is used and free of @p memory now. Its time grows with the ranges kept. //? Not measured.
/// @param memory Which VDP2 memory to query.
/// @param usage On return, holds the memory's total, used and free byte counts.
///
/// ### Example
/// @code{.c}
/// vdp2_usage_t usage;
/// vdp2_usage_get(VDP2_USAGE_VRAM, &usage);
/// uint32_t used = usage.used; // of usage.size
/// @endcode
extern void vdp2_usage_get(vdp2_usage_memory_t memory, vdp2_usage_t *usage);

/// @}

__END_DECLS

#endif /* !_JANUS_VDP2_USAGE_H_ */
