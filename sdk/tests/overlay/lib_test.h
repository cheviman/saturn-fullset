/**
 *    Name:         lib_test.h
 *    Description:  What sdk/tests/overlay's program with a library in its overlays (#1155) and its two overlays
 *                  share: the overlays' entries.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef LIB_TEST_H
#define LIB_TEST_H

#include <stdbool.h>

#include <mic3d.h>

// What an overlay saw of its copy of libmic3d, filled by its entry.
typedef struct lib_test_seen {
	// What its tlist_get() gives after its tlist_set(), and the table it set.
	const texture_t *got;
	const texture_t *set;
	// Its copy of tlist_get(), by its address.
	uintptr_t function;
} lib_test_seen_t;

// LIBA's and LIBB's entries: mic3d_init() on the program's work area, a texture table of their own set, and what their
// library then holds. draw, always false, keeps render_mesh_xform() and what it calls in the overlay without a mesh.
extern void liba_run(workarea_mic3d_t *workarea, bool draw, lib_test_seen_t *seen);
// LIBB's also turns a sprite with the program's liblayer2d, which the resident code never calls.
extern void libb_run(workarea_mic3d_t *workarea, bool draw, lib_test_seen_t *seen, int16_vec2_t corners[4]);

#endif /* LIB_TEST_H */
