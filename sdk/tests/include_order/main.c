/**
 *    Name:         main.c
 *    Description:  A program with its own types.h, config.h and text.h, in a folder it adds (own/), that links
 *                  libraries with headers of the same names (#669): each include must find the program's. The
 *                  libraries' are reached through their folder in the same file.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <types.h>
#include <config.h>
#include <text.h>

#ifndef INCLUDE_ORDER_OWN_TYPES
#error "types.h is a library's, not the program's own"
#endif
#ifndef INCLUDE_ORDER_OWN_CONFIG
#error "config.h is a library's, not the program's own"
#endif
#ifndef INCLUDE_ORDER_OWN_TEXT
#error "text.h is a library's, not the program's own"
#endif

#include <mic3d/types.h>
#include <mic3d/config.h>
#include <layer2d/text.h>

int
main(void)
{
	/* A type of libmic3d's types.h and the program's own beside it: neither header hid the other. */
	static const mesh_t mesh;
	const own_types_t own = { .polygons = INCLUDE_ORDER_OWN_CONFIG };

	return (mesh.points == NULL) ? (int)own.polygons : INCLUDE_ORDER_OWN_TEXT;
}
