/**
 *    Name:         sgl_macros.h
 *    Description:  The macros of sgl.h, from the behavior spec/sgl/interface.json gives each one in words (#18)
 *    Version:      0.1.1
 *    Created:      28-11-2026
 *    Modified:     13-12-2026 (0.1.1: a doc comment for every public name, #44);
 *                  28-11-2026
 *    Author:       Sebastian Toyos
 */

/**
 * @file
 * @brief The macros of sgl.h, from the behavior spec/sgl/interface.json gives each one in words (#18).
 */

#ifndef _JANUS_SGL_SGL_MACROS_H_
#define _JANUS_SGL_SGL_MACROS_H_

/** VDP1 VRAM's size in bytes, 512 KB (VDP1 User's Manual ST-013-R3, 2.1): AdjCG reduces a texture's size modulo it. */
#define SGL_VDP1_VRAM_SIZE 0x80000

/** AdjCG rounds a texture's size up to a multiple of 32 bytes (interface.json). */
#define SGL_VDP1_ALIGN 32

/** CGADDRESS: SGL_MAX_POLYGONS plus six, times a SPRITE's size, times two (interface.json, #258). The six: SGL's
 * VDP1 list is its 3 system tables, a pair of tables for a second window (slWindow takes 2 a frame), the
 * MaxPolygons polygons and the end (cf9288d, measured). The two: a second half SGL leaves unwritten (measured
 * with MaxPolygons 8 against the same program with the case off). //? What it is kept for is not in spec/
 * (#258). */
#define SGL_CGADDR_OFFSET 6u
/** The multiplier applied to the sprite count and offset when computing the CGADDRESS byte offset in VDP1 VRAM. */
#define SGL_CGADDR_FACTOR 2u

/** The VDP1 character address, in bytes, that follows a texture of hs by vs pixels placed at cga, col its color
 * depth shift: cga plus the texture's size (hs * vs * 4 >> col) rounded up to 32 bytes and reduced modulo 512
 * KB. Only the size is reduced, never the sum, and nothing clamps it: cga plus the size may pass VDP1 VRAM's end
 * (interface.json, #258, checked there on 675 inputs). With int arguments the result is an int. */
#define AdjCG(cga, hs, vs, col) \
	((cga) + ((((((hs) * (vs) * 4) >> (col)) + (SGL_VDP1_ALIGN - 1)) & ~(SGL_VDP1_ALIGN - 1)) % SGL_VDP1_VRAM_SIZE))

/** The byte offset in VDP1 VRAM after SGL's command area, an unsigned int constant: the build gives
 * SGL_MAX_POLYGONS (SaturnRingLib's makefiles pass -DSGL_MAX_POLYGONS, the number its work area gives
 * MaxPolygons), and without it the macro doesn't compile (interface.json, #258). */
#define CGADDRESS ((SGL_MAX_POLYGONS + SGL_CGADDR_OFFSET) * sizeof(SPRITE) * SGL_CGADDR_FACTOR)

#endif /* _JANUS_SGL_SGL_MACROS_H_ */
