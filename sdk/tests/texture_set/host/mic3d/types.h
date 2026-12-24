/**
 *    Name:         types.h
 *    Description:  The few of libmic3d's types that mic3d/texture_set.h names, for building texture_set.c on the PC:
 *                  the library's own mic3d/types.h brings in the VDP1's and the SH-2's headers. texture_t is copied
 *                  from it field by field; the rest is only named.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef TEXTURE_SET_TEST_TYPES_H
#define TEXTURE_SET_TEST_TYPES_H

#include <assert.h>
#include <stdint.h>

typedef uint16_t texture_slot_t;

typedef struct texture {
	uint16_t vram_index;
	uint16_t size;
} texture_t;

typedef struct mesh mesh_t;
typedef struct fix16_mat43 fix16_mat43_t;

#endif /* TEXTURE_SET_TEST_TYPES_H */
