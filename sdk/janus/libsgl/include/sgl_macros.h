/**
 *    Name:         sgl_macros.h
 *    Description:  The macros of sgl.h, from the behavior spec/sgl/interface.json gives each one in words (#18)
 *    Version:      0.1.0
 *    Created:      28-11-2026
 *    Modified:     28-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_SGL_SGL_MACROS_H_
#define _JANUS_SGL_SGL_MACROS_H_

/* VDP1 VRAM's size in bytes, 512 KB (VDP1 User's Manual ST-013-R3, 2.1): AdjCG keeps its address inside it. */
#define SGL_VDP1_VRAM_SIZE 0x80000u

/* AdjCG rounds up to a multiple of 32 bytes: the step interface.json's sentence gives. */
#define SGL_VDP1_ALIGN 32u

/* The six interface.json adds to the maximum polygon count for CGADDRESS. //? What the six count is not
 * said (#258). */
#define SGL_CGADDR_OFFSET 6u

/* The VDP1 character address that follows a texture of hs by vs pixels placed at cga, col being the texture's
 * color depth shift: cga plus hs * vs * 4 >> col bytes, rounded up to 32 bytes and kept in VDP1 VRAM.
 * //? "Kept within" is read as a mask, not a clamp, and the rounding as applying to the sum (the same as to
 * the size alone when cga is a multiple of 32): the spec's sentence settles neither (#258). */
#define AdjCG(cga, hs, vs, col) \
	((uint32_t)((((cga) + (((uint32_t)(hs) * (uint32_t)(vs) * 4u) >> (col))) + (SGL_VDP1_ALIGN - 1u)) & ~(SGL_VDP1_ALIGN - 1u)) & (SGL_VDP1_VRAM_SIZE - 1u))

/* The character address past the command tables: the maximum polygon count plus six, times a SPRITE's size,
 * times two. //? The spec names no symbol for the maximum polygon count: MaxPolygons is the work area's
 * (interface.json, variables). It calls the value a byte offset, where SaturnRingLib shifts it left by 3
 * before adding it to SpriteVRAM (srl_vdp1.hpp, 796552f), so its unit is not settled either (#258). */
#define CGADDRESS (((uint32_t)(MaxPolygons + SGL_CGADDR_OFFSET) * sizeof(SPRITE) * 2u))

#endif /* _JANUS_SGL_SGL_MACROS_H_ */
