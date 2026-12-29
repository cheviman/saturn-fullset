/**
 *    Name:         rotation_plane.c
 *    Description:  Rotation planes (#124): places RBG0's and RBG1's tiles, maps, pictures and palettes in VDP2 VRAM
 *                  and colour RAM, builds their pattern names (pattern_name.c), writes their registers into Janus's
 *                  VDP2 register shadow, and writes the rotation parameter and coefficient tables for a view, a
 *                  floor or a camera over a surface. rotation_plane.h says where everything goes;
 *                  sdk/tests/rotation/rotation_rules.py works the same out apart.
 *    Version:      0.3.0
 *    Created:      24-11-2026
 *    Modified:     28-12-2026 (0.3.0: rotation_camera_set, planes of 2 and 4 pages, two sets of tables, #1108)
 *                  22-12-2026 (0.2.5: rotation_over_set, the screen-over process after the load, #857)
 *                  21-12-2026 (0.2.4: a floor's coefficients written when its height or horizon change, #929)
 *                  14-12-2026 (#724: the RBG1 exclusive-monitor comment in our own words)
 *                  13-12-2026 (0.2.1: RPTA through Janus's vdp2_scrn_rotation_table_address_set, #672)
 *                  13-12-2026 (0.2.2: the supplement through Janus's vdp2_fields_pnc_supplement, #671)
 *                  14-12-2026 (0.2.3: the colour RAM modes by vdp2/cram.h's names, #760)
 *    Author:       Sebastian Toyos
 *
 *    The facts are from the VDP2 User's Manual (ST-058-R2); each names its page, table or figure. The registers
 *    are written here and not through Janus's vdp2_scrn_rotation_* setters, which the issue found untested and
 *    which don't do what the manual says: vdp2_scrn_rotation_rp_mode_set clears only RPMD's bit 0, so mode 3 can't
 *    go back to 1; vdp2_scrn_rotation_coeff_params_set ANDs KTCTL with FFFFH, clearing nothing. RPTA, the table's
 *    address in words, is Janus's vdp2_scrn_rotation_table_address_set (#672).
 */

#include <assert.h>
#include <stddef.h>
#include <string.h>

#include <dbgio/dbgio.h>
#include <gamemath/fix16/fix16_trig.h>
#include <vdp2/cram.h>
#include <vdp2/fields.h>
#include <vdp2/map.h>
#include <vdp2/scrn_fields.h>
#include <vdp2/tvmd.h>
#include <vdp2/vram.h>

#include "pattern_name.h"
#include "rotation_plane.h"

// Bits a dot and entries a palette by colour count (Table 4.1, p. 53; Figure 4.18, p. 111), as scroll_plane.c's.
static const uint8_t _BITS[PLANE_BANKS_COLOURS_COUNT] = { 4, 8, 16, 16, 32 };
static const uint16_t _PALETTE_SIZE[PLANE_BANKS_COLOURS_COUNT] = { 16, 256, 2048, 0, 0 };

// The rotation bit map is 512 dots wide, 256 or 512 tall (R0BMSZ, CHCTLB p. 61); its boundary is 20000H (Table
// 4.11, p. 97), counted in MPOFR's RxMP bits (Table 4.11's "map offset register").
#define _BITMAP_W		512
#define _BITMAP_H_SHORT		256
#define _BITMAP_H_TALL		512

// Colour RAM (3.4, p. 43): 1024 RGB555 entries in mode 0, 2048 in mode 1, 1024 of 32 bits in mode 2 (RAMCTL CRMD,
// p. 45); two bytes an entry in modes 0 and 1, four in mode 2 (Figure 3.10, p. 44). As scroll_plane.c's (#309).
#define _CRAM_ENTRIES_MODE_0	1024
#define _CRAM_ENTRIES_MODE_1	2048
#define _CRAM_ENTRIES_MODE_2	1024
#define _CRAM_ENTRY_BYTES	2
#define _CRAM_ENTRY_BYTES_RGB888	4

// RAMCTL (p. 149): two RDBS bits a bank from bit 0 (A0, A1, B0, B1); 10B the bank holds RBG0's pattern names, 11B
// its characters or bit map.
#define _RDBS_BITS		2
#define _RDBS_BANK_MASK		0x3U
#define _RDBS_MASK		0x00FFU
#define _RDBS_PN		0x2U
#define _RDBS_CG		0x3U

// BGON (p. 49): NxON bits 3-0, R0ON bit 4, R1ON bit 5; N0TPON bit 8 (RBG1's with RBG1 on), R0TPON bit 12.
#define _BGON_NBG_ON		0x000FU
#define _BGON_R0ON		0x0010U
#define _BGON_R1ON		0x0020U
#define _BGON_N0TPON		0x0100U
#define _BGON_R0TPON		0x1000U
// With R0ON and R1ON both on, VRAM-B0 is fixed as RBG1's character pattern table and VRAM-B1 as its pattern
// name table (BGON R1ON, p. 49).
#define _RBG1_CG_BANK		2
#define _RBG1_PN_BANK		3

// CHCTLA (p. 59), NBG0's fields RBG1 takes: N0CHCN bits 6-4, N0BMSZ 3-2, N0BMEN 1, N0CHSZ 0.
#define _CHCTLA_N0_MASK		0x007FU
#define _CHCTLA_N0CHCN_SHIFT	4
#define _CHCTLA_N0CHSZ		0x0001U
// CHCTLB (p. 61): R0CHCN bits 14-12, R0BMSZ bit 10, R0BMEN bit 9, R0CHSZ bit 8.
#define _CHCTLB_R0_MASK		0x7700U
#define _CHCTLB_R0CHCN_SHIFT	12
#define _CHCTLB_R0BMSZ		0x0400U
#define _CHCTLB_R0BMEN		0x0200U
#define _CHCTLB_R0CHSZ		0x0100U
// PNCN0 and PNCR (p. 77): one-word pattern names bit 15 (NxPNB), supplement mode bit 14 (0: mode 0), the
// supplement bits 9-0 (_supplement).
#define _PNC_ONE_WORD		0x8000U
// PLSZ (pp. 80-81): RAPLSZ bits 9-8, RAOVR 11-10, RBPLSZ 13-12, RBOVR 15-14. Plane size 0 is 1 H page x 1 V page,
// 1 2 x 1, 3 2 x 2 (Janus's vdp2_scrn_plane_size_t less one, and the native's).
#define _PLSZ_A_SHIFT		8
#define _PLSZ_B_SHIFT		12
#define _PLSZ_PARAM_MASK	0xFU
#define _PLSZ_2X1		1U
#define _PLSZ_2X2		3U
#define _PLSZ_OVR_SHIFT		2
#define _PLSZ_OVR_MASK		0x3U
// MPOFR (p. 87): RAMP bits 2-0, RBMP bits 6-4; the map registers' upper three bits.
#define _MPOFR_A_SHIFT		0
#define _MPOFR_B_SHIFT		4
#define _MPOFR_FIELD_MASK	0x7U
#define _MP_BITS		6
#define _MP_MASK		0x3FU
// MPABRA to MPOPRA and MPABRB to MPOPRB (p. 89): eight registers a parameter, two planes each, the first in bits
// 5-0, the second in 13-8.
#define _MP_REGS		8
#define _MP_HIGH_SHIFT		8
// TVMD HRESO (p. 16): bits 2-0, 4 and up the exclusive monitor (#128).
#define _TVMD_HRESO_MASK	0x7U
#define _TVMD_HRESO_EXCLUSIVE	4U
// RPMD (p. 162) bits 1-0.
#define _RPMD_MASK		0x3U
// KTCTL (p. 168), A's bits 4-0 and B's 12-8: RxKTE bit 0, RxKDBS bit 1 (0: 2 words), RxKMD bits 3-2 (0: kx and ky),
// RxKLCE bit 4.
#define _KTCTL_B_SHIFT		8
#define _KTCTL_FIELD_MASK	0x1FU
#define _KTCTL_KTE		0x01U
#define _KTCTL_KLCE		0x10U
// KTAOF (pp. 168-170): RAKTAOS bits 2-0, RBKTAOS bits 10-8.
//? Page 170, where KTAOF is described, and p. 166, the coefficient table's lead address (Table 6.3), are missing
//? from our copy. The read address is taken as (KTAOS x 10000H + KAst's integer part) x the coefficient's bytes:
//? Janus's vdp2_scrn_rotation_coeff_table_set and the native emulator (vdp2.cpp, after Mednafen) both make it so.
#define _KTAOF_B_SHIFT		8
#define _KTAOF_FIELD_MASK	0x7U
#define _KTAOS_UNIT		0x10000UL

// The parameter table's fields (Figure 6.3, p. 156) and their bits (Figure 6.2, pp. 153-155), as 16.16 words.
#define _T_XST			0x00
#define _T_YST			0x04
#define _T_ZST			0x08
#define _T_DXST			0x0C
#define _T_DYST			0x10
#define _T_DX			0x14
#define _T_DY			0x18
#define _T_A			0x1C
#define _T_PXY			0x34
#define _T_PZ			0x38
#define _T_CXY			0x3C
#define _T_CZ			0x40
#define _T_MX			0x44
#define _T_MY			0x48
#define _T_KX			0x4C
#define _T_KY			0x50
#define _T_KAST			0x54
#define _T_DKAST		0x58
#define _T_DKAX			0x5C
#define _MATRIX_FIELDS		6
// Screen start: sign and 12 integer bits, 10 fraction. Increments: sign and 2, 10. Matrix: sign and 3, 10. View
// point and centre: sign and 13 integer bits, a 16-bit word. Shift: sign and 13, 10. Scale: sign and 7, 16.
// KAst: 16 and 10. Its increments: sign and 9, 10.
#define _XST_MASK		0x1FFFFFC0UL
#define _DELTA_MASK		0x0007FFC0UL
#define _MATRIX_MASK		0x000FFFC0UL
#define _POINT_MASK		0x3FFFU
#define _POINT_MIN		(-8192)
#define _POINT_MAX		8191
#define _SHIFT_MASK		0x3FFFFFC0UL
#define _SHIFT_LIMIT		0x20000000L
#define _SCALE_MASK		0x00FFFFFFUL
#define _SCALE_LIMIT		0x00800000L
#define _KAST_MASK		0xFFFFFFC0UL
#define _DKA_MASK		0x03FFFFC0UL
// A 2-word coefficient of mode 0 (Figure 6.7, p. 165): sign and 7 integer bits, 16 fraction, in bits 23-0.
#define _COEF_K_MASK		0x00FFFFFFUL
#define _COEF_BYTES		4

// fix16_t's one (gamemath/fix16.h) and a quarter turn down (angle_t is 65536 a turn).
#define _FIX16_ONE		0x10000L
#define _ANGLE_DOWN		((angle_t)-0x4000)

// rotation_camera_set (#1108, rotation_plane.h): the matrix is written times 4 and the coefficient a quarter, so the
// elements keep two bits more of the camera's angle in their steps of 2^-10 (a rotation's are within 1, the field
// takes 8, Figure 6.2); half a step added before the field's cut rounds to the nearest. A roll over 1/256 of the
// right axis's y isn't taken. A coefficient takes less than 128 (7 integer bits, Figure 6.7).
#define _CAMERA_SHIFT		2
#define _CAMERA_ROUND		0x20
#define _CAMERA_ROLL_MAX	(_FIX16_ONE / 256)
#define _COEF_LIMIT_LOG2	7

// The sets of tables (config->tables_twice, #1108, and tables_thrice, #1189): a set's coefficient tables are two.
#define _SETS_MAX		3

static uint32_t
_sets(const rotation_layer_config_t *config)
{
	return config->tables_thrice ? _SETS_MAX : (config->tables_twice ? 2 : 1);
}

const rotation_layer_config_t ROTATION_LAYER_CONFIG_DEFAULT = {
	.cram_first = 0,
	.cram_count = _CRAM_ENTRIES_MODE_1,
	.rbg0_pn_bank = 0,
	.rbg0_cg_bank = 1,
	.table_bank = 2,
	// dbgio's character pattern table at 7C000H, its page at 7E000H and the back screen table at 7FFFEH.
	.reserved = { 0, 0, 0, 0x4000 }
};

static uint32_t
_align(uint32_t value, uint32_t to)
{
	return ((value + to - 1) / to) * to;
}

static uint32_t
_tile_bytes(const rotation_plane_t *plane)
{
	return (plane->big ? 4U : 1U) * PLANE_CELL_DOTS * PLANE_CELL_DOTS * _BITS[plane->colours] / 8;
}

static uint32_t
_page_tiles(const rotation_plane_t *plane)
{
	return plane->big ? PLANE_PAGE_TILES_BIG : PLANE_PAGE_CELLS;
}

static uint32_t
_page_bytes(const rotation_plane_t *plane, bool two_words)
{
	const uint32_t pt = _page_tiles(plane);

	return pt * pt * (two_words ? 4 : 2);
}

// The pages of an image's plane across and down (#1108); plane_pages 0 is 1.
static uint32_t
_plane_wide(const rotation_image_t *image)
{
	return (image->plane_pages >= 2) ? 2 : 1;
}

static uint32_t
_plane_tall(const rotation_image_t *image)
{
	return (image->plane_pages == 4) ? 2 : 1;
}

static uint32_t
_plane_bytes(const rotation_plane_t *plane, const rotation_image_t *image, bool two_words)
{
	return _plane_wide(image) * _plane_tall(image) * _page_bytes(plane, two_words);
}

static uint32_t
_bitmap_bytes(const rotation_plane_t *plane)
{
	const uint32_t h = (plane->picture_height > _BITMAP_H_SHORT) ? _BITMAP_H_TALL : _BITMAP_H_SHORT;

	return (uint32_t)_BITMAP_W * h * _BITS[plane->colours] / 8;
}

// The parameters whose image the screen shows: RBG0 by its mode, RBG1 always B.
static uint8_t
_params(const rotation_plane_t *plane)
{
	if (plane->screen == ROTATION_SCREEN_RBG1) {
		return 1U << ROTATION_PARAM_B;
	}
	switch (plane->mode) {
	case ROTATION_MODE_A:
		return 1U << ROTATION_PARAM_A;
	case ROTATION_MODE_B:
		return 1U << ROTATION_PARAM_B;
	default:
		return (1U << ROTATION_PARAM_A) | (1U << ROTATION_PARAM_B);
	}
}

// A side of a map: one, two or four planes; with a plane two pages wide or tall there, three too (#1108).
static bool
_map_side(uint16_t tiles, uint32_t page_tiles, uint32_t plane_pages)
{
	const uint32_t plane = plane_pages * page_tiles;
	const uint32_t planes = tiles / plane;

	return ((tiles % plane) == 0) && ((planes == 1) || (planes == 2) || (planes == ROTATION_PLANES_SIDE) ||
	    ((planes == 3) && (plane_pages == 2)));
}

static void
_check(const rotation_plane_t *plane, bool rbg1_on)
{
	assert(((plane->screen == ROTATION_SCREEN_RBG0) || (plane->screen == ROTATION_SCREEN_RBG1)) ||
	    !"rotation: a plane goes on RBG0 or RBG1");
	assert((plane->colours < PLANE_BANKS_COLOURS_COUNT) || !"rotation: a colour count that isn't one");
	assert((plane->priority <= 7) || !"rotation: a priority above 7");
	assert((plane->mode <= ROTATION_MODE_WINDOW) || !"rotation: a rotation parameter mode that isn't one");
	assert(!rbg1_on || (plane->screen != ROTATION_SCREEN_RBG0) || (plane->mode == ROTATION_MODE_A) ||
	    !"rotation: with RBG1 on, RBG1 is parameter B and RBG0 parameter A");
	assert(!plane->bitmap || (plane->screen == ROTATION_SCREEN_RBG0) ||
	    !"rotation: a bit map on RBG1 (the layer takes it on RBG0 only)");
	if (_PALETTE_SIZE[plane->colours] != 0) {
		const bool rgb888 = (vdp2_cram_mode_get() == VDP2_CRAM_MODE_2);

		// #309: as scroll_plane.c's, 2048 colours are mode 1's (3.4, p. 43; Table 4.1's note, p. 53).
		assert((plane->colours != PLANE_BANKS_COLOURS_2048) || (vdp2_cram_mode_get() == VDP2_CRAM_MODE_1) ||
		    !"rotation: 2048 colours in colour RAM mode 0 or 2 (1024 colours there, Table 4.1's note)");
		assert(!rgb888 || ((plane->palettes32 != NULL) && (plane->palettes == NULL)) ||
		    !"rotation: colour RAM mode 2 takes 32-bit palettes (palettes32, Figure 3.9)");
		assert(rgb888 || (plane->palettes32 == NULL) ||
		    !"rotation: 32-bit palettes (palettes32) and colour RAM not in mode 2 (Figure 3.9)");
		assert((((plane->palettes != NULL) || (plane->palettes32 != NULL)) && (plane->palette_count > 0)) ||
		    !"rotation: palette colours and no palette");
		assert(!plane->bitmap || (plane->palette_count == 1) || !"rotation: a bit map takes one palette");
		assert((plane->colours != PLANE_BANKS_COLOURS_256) || (plane->palette_count <= 8) ||
		    !"rotation: more than 8 palettes of 256 colours (palette number bits 6-4)");
		assert((plane->colours != PLANE_BANKS_COLOURS_2048) || (plane->palette_count == 1) ||
		    !"rotation: 2048 colours take one palette");
		assert((plane->colours != PLANE_BANKS_COLOURS_16) || (plane->palette_count <= 128) ||
		    !"rotation: more than 128 palettes of 16 colours (palette number, 7 bits)");
	}
	const uint8_t params = _params(plane);

	for (uint8_t p = 0; p < ROTATION_PARAMS; p++) {
		const rotation_image_t * const image = &plane->image[p];

		if ((params & (1U << p)) == 0) {
			continue;
		}
		assert((image->over <= ROTATION_OVER_CLEAR_512) || !"rotation: a screen-over process that isn't one");
		// The manual (p. 115) notes that screen-over pattern name data is unusable while a rotation scroll
		// screen uses the bitmap display format.
		assert(!plane->bitmap || (image->over != ROTATION_OVER_PATTERN) ||
		    !"rotation: the screen-over pattern with a bit map (p. 115)");
		if (plane->bitmap) {
			continue;
		}
		assert((image->map != NULL) || !"rotation: cells and no map");
		assert(((image->plane_pages <= 2) || (image->plane_pages == 4)) ||
		    !"rotation: a plane that isn't 1, 2 or 4 pages (PLSZ)");
		assert((_map_side(image->map_width, _page_tiles(plane), _plane_wide(image)) &&
		    _map_side(image->map_height, _page_tiles(plane), _plane_tall(image))) ||
		    !"rotation: a map side that isn't one, two or four planes (or three of two pages)");
		const uint32_t entries = (uint32_t)image->map_width * image->map_height;

		for (uint32_t i = 0; i < entries; i++) {
			assert((PLANE_CELL_TILE(image->map[i]) < plane->tile_count) ||
			    !"rotation: a map entry past the tile set");
			assert((_PALETTE_SIZE[plane->colours] == 0) ||
			    (PLANE_CELL_PALETTE(image->map[i]) < plane->palette_count) ||
			    !"rotation: a map entry past the palettes");
		}
		if (image->over == ROTATION_OVER_PATTERN) {
			assert((PLANE_CELL_TILE(image->over_cell) < plane->tile_count) ||
			    !"rotation: the screen-over cell past the tile set");
			assert(((PLANE_CELL_FLAGS(image->over_cell) & (PLANE_SPECIAL_PRIORITY | PLANE_SPECIAL_COLOR)) == 0) ||
			    !"rotation: special bits in the screen-over cell (a one-word name, p. 115)");
		}
	}
	if (plane->bitmap) {
		assert(((plane->picture_width <= _BITMAP_W) && (plane->picture_height <= _BITMAP_H_TALL)) ||
		    !"rotation: a picture larger than 512 x 512 dots (R0BMSZ)");
		assert((((uint32_t)plane->picture_width * _BITS[plane->colours]) % 16 == 0) ||
		    !"rotation: a picture's row isn't whole 16-bit words");
		return;
	}
	assert(((plane->tiles != NULL) && (plane->tile_count > 0)) || !"rotation: cells and no tiles");
	assert(((uint32_t)plane->tile_count * _tile_bytes(plane) <= PLANE_BANKS_BANK_SIZE) ||
	    !"rotation: a tile set larger than a bank");
}

// The palette number a supplement carries: at 16 colours a one-word name keeps only bits 3-0 and the supplement
// gives 6-4 (Table 4.6, p. 70); otherwise the name has the bits the plane uses and the supplement's are left at 0.
static uint32_t
_supplement_palette(const rotation_plane_t *plane, plane_cell_t cell)
{
	return (plane->colours == PLANE_BANKS_COLOURS_16) ?
	    pattern_name_palette_number(plane->colours, PLANE_CELL_PALETTE(cell)) : 0;
}

// The pattern name control's supplement, bits 7-0, for a one-word name in supplement mode 0 (Figure 4.10, pp. 71-73):
// Janus's rule (#671). _supplement_palette gives 0 past 16 colours, where the VDP2 reads no palette bits from it.
static uint16_t
_supplement(const rotation_plane_t *plane, uint32_t chr, uint32_t palette_number)
{
	return vdp2_fields_pnc_supplement(chr, palette_number, plane->big, false, plane->colours == PLANE_BANKS_COLOURS_16);
}

// Whether the screen's maps and screen-over cells can be named in one word (pattern_name.h), the characters set
// aside: each map passes, and at 16 colours they and the over cells share the palette bits 6-4 the supplement holds.
static bool
_one_word_allowed(const rotation_plane_t *plane)
{
	const uint8_t params = _params(plane);
	bool first = true;
	uint32_t high = 0;

	for (uint8_t p = 0; p < ROTATION_PARAMS; p++) {
		const rotation_image_t * const image = &plane->image[p];

		if ((params & (1U << p)) == 0) {
			continue;
		}
		if (!pattern_name_one_word_allowed(plane->colours, image->map,
		    (uint32_t)image->map_width * image->map_height)) {
			return false;
		}
		const uint32_t h = pattern_name_palette_number(plane->colours, PLANE_CELL_PALETTE(image->map[0])) & 0x70U;

		if (!first && (plane->colours == PLANE_BANKS_COLOURS_16) && (h != high)) {
			return false;
		}
		first = false;
		high = h;
	}
	for (uint8_t p = 0; p < ROTATION_PARAMS; p++) {
		const rotation_image_t * const image = &plane->image[p];

		if (((params & (1U << p)) != 0) && (image->over == ROTATION_OVER_PATTERN) &&
		    (plane->colours == PLANE_BANKS_COLOURS_16) &&
		    ((pattern_name_palette_number(plane->colours, PLANE_CELL_PALETTE(image->over_cell)) & 0x70U) != high)) {
			return false;
		}
	}
	return true;
}

static void
_copy16(uint32_t vram, const void *data, uint32_t bytes)
{
	const uint16_t *src = (const uint16_t *)data;
	volatile uint16_t * const dst = (volatile uint16_t *)VDP2_VRAM_ADDR(0, vram);

	assert(((uintptr_t)data & 1) == 0);
	for (uint32_t i = 0; i < (bytes / 2); i++) {
		dst[i] = src[i];
	}
}

static void
_vram_write32(uint32_t vram, uint32_t word)
{
	*(volatile uint32_t *)VDP2_VRAM_ADDR(0, vram) = word;
}

// Writes the map's pattern names into its pages: map tile (x, y) is page (x / page tiles, y / page tiles), at page
// tile (x mod page tiles, y mod page tiles). From pn_vram the planes go row by row, and a plane's pages row by row
// inside it (Figure 4.13, p. 79).
static void
_map_write(const rotation_state_t *state, const rotation_image_t *image, uint32_t pn_vram)
{
	const rotation_plane_t * const plane = state->plane;
	const uint32_t pt = _page_tiles(plane);
	const uint32_t pages_x = image->map_width / pt;
	const uint32_t page_bytes = _page_bytes(plane, state->two_words);
	const uint32_t wide = _plane_wide(image);
	const uint32_t tall = _plane_tall(image);
	const uint32_t planes_x = pages_x / wide;

	for (uint32_t y = 0; y < image->map_height; y++) {
		for (uint32_t x = 0; x < image->map_width; x++) {
			const uint32_t page = ((((y / pt) / tall) * planes_x) + ((x / pt) / wide)) * wide * tall +
			    (((y / pt) % tall) * wide) + ((x / pt) % wide);
			const uint32_t at = (y % pt) * pt + (x % pt);
			const uint32_t word = pattern_name_word(plane->colours, plane->big, state->two_words, state->first_char,
			    state->tile_chars, image->map[y * image->map_width + x]);
			const uint32_t vram = pn_vram + page * page_bytes;

			if (state->two_words) {
				((volatile uint32_t *)VDP2_VRAM_ADDR(0, vram))[at] = word;
			} else {
				((volatile uint16_t *)VDP2_VRAM_ADDR(0, vram))[at] = (uint16_t)word;
			}
		}
	}
}

// The map registers of one parameter: plane (i, j) of the 4 x 4 shows map plane (i mod planes across, j mod planes
// down). A plane's register value is its first page's address over the page's size, the low bits the plane's size
// ignores at 0 as the plane starts on its size (Table 4.8, p. 83), its bits 5-0 in the plane's map register and 8-6
// in MPOFR's field.
static void
_maps_set(const rotation_state_t *state, const rotation_image_t *image, uint8_t param)
{
	const rotation_plane_t * const plane = state->plane;
	vdp2_ioregs_t * const regs = vdp2_regs_get();
	const uint32_t pt = _page_tiles(plane);
	const uint32_t pages_x = image->map_width / pt;
	const uint32_t pages_y = image->map_height / pt;
	const uint32_t page_bytes = _page_bytes(plane, state->two_words);
	const uint32_t planes_x = pages_x / _plane_wide(image);
	const uint32_t planes_y = pages_y / _plane_tall(image);
	const uint32_t plane_bytes = _plane_bytes(plane, image, state->two_words);
	uint16_t * const mp = (param == ROTATION_PARAM_A) ? &regs->mpabra : &regs->mpabrb;
	uint32_t offset = 0;

	for (uint32_t k = 0; k < _MP_REGS; k++) {
		uint16_t value = 0;

		for (uint32_t half = 0; half < 2; half++) {
			const uint32_t plane_no = 2 * k + half;
			const uint32_t i = plane_no % ROTATION_PLANES_SIDE;
			const uint32_t j = plane_no / ROTATION_PLANES_SIDE;
			const uint32_t shown = (j % planes_y) * planes_x + (i % planes_x);
			const uint32_t v = (state->pn_vram[param] + shown * plane_bytes) / page_bytes;

			value |= (uint16_t)((v & _MP_MASK) << (half * _MP_HIGH_SHIFT));
			// Every page of one map is in one bank (rotation_plane.h), so the upper bits are the same.
			offset = (v >> _MP_BITS) & _MPOFR_FIELD_MASK;
		}
		mp[k] = value;
	}
	const uint32_t shift = (param == ROTATION_PARAM_A) ? _MPOFR_A_SHIFT : _MPOFR_B_SHIFT;

	regs->mpofr = (uint16_t)((regs->mpofr & ~(_MPOFR_FIELD_MASK << shift)) | (offset << shift));
}

// The coefficients in VRAM, a record for each set and parameter: the table's address and what its words come from
// (rotation_floor_set, rotation_camera_set). A floor or a camera whose words are the ones there leaves them, as one
// that moves and turns over its surface changes only the parameter table; a division and a write a line were most of
// what a floor cost, all in the vertical blank (#929). rotation_layer_set, which places the tables, forgets them.
typedef enum {
	_COEF_NONE,	// Not known, or with line colours
	_COEF_FLOOR,	// a, b: height and horizon
	_COEF_CAMERA	// a, b, c: the height over the surface, the line 0's fall and its step
} _coef_kind_t;

typedef struct {
	uint32_t coef;
	_coef_kind_t kind;
	fix16_t a;
	fix16_t b;
	fix16_t c;
	uint16_t lines;
} _coef_written_t;

static _coef_written_t _coef_written[_SETS_MAX][ROTATION_PARAMS];

// The set's parameter table and coefficient table of a parameter.
static uint32_t
_table_at(const rotation_layer_t *layer, rotation_param_t param)
{
	return layer->table_vram + (uint32_t)layer->back_set * ROTATION_TABLES_BYTES +
	    ((param == ROTATION_PARAM_B) ? ROTATION_TABLE_B : 0);
}

static uint32_t
_coef_at(const rotation_layer_t *layer, rotation_param_t param)
{
	return layer->coef_vram[param] + (uint32_t)layer->back_set * ROTATION_PARAMS * ROTATION_COEF_BYTES;
}

void
rotation_layer_set(rotation_layer_t *layer, const rotation_plane_t *planes, uint8_t count,
    const rotation_layer_config_t *config)
{
	assert(layer != NULL);
	assert((planes != NULL) || (count == 0));
	assert(config != NULL);
	assert((count <= ROTATION_SCREENS) || !"rotation: more planes than RBG0 and RBG1");
	memset(layer, 0, sizeof(*layer));
	memset(_coef_written, 0, sizeof(_coef_written));
	layer->sets = (uint8_t)_sets(config);
	layer->tables_twice = (layer->sets > 1);
	vdp2_tvmd_display_res_get(&layer->width, &layer->height);

	bool rbg1_on = false;

	for (uint8_t i = 0; i < count; i++) {
		assert((planes[i].screen <= ROTATION_SCREEN_RBG1) || !"rotation: a plane goes on RBG0 or RBG1");
		rotation_state_t * const state = &layer->rbg[planes[i].screen];

		assert((state->plane == NULL) || !"rotation: two planes on one screen");
		state->plane = &planes[i];
		rbg1_on = rbg1_on || (planes[i].screen == ROTATION_SCREEN_RBG1);
	}
	// R1ON must not be set to 1 while R0ON is 0 (p. 49).
	assert(!rbg1_on || (layer->rbg[ROTATION_SCREEN_RBG0].plane != NULL) || !"rotation: RBG1 on without RBG0 (p. 49)");
	// #128: the exclusive monitor modes do not show RBG1 (CHCTLA's note, p. 59): TVMD HRESO 4 and up.
	assert(!rbg1_on || ((vdp2_regs_get()->tvmd & _TVMD_HRESO_MASK) < _TVMD_HRESO_EXCLUSIVE) ||
	    !"rotation: RBG1 on the exclusive monitor (p. 59)");
	for (uint32_t s = 0; s < ROTATION_SCREENS; s++) {
		if (layer->rbg[s].plane != NULL) {
			_check(layer->rbg[s].plane, rbg1_on);
		}
	}

	// Banks.
	uint8_t pn_bank[ROTATION_SCREENS] = { config->rbg0_pn_bank, _RBG1_PN_BANK };
	uint8_t cg_bank[ROTATION_SCREENS] = { config->rbg0_cg_bank, _RBG1_CG_BANK };
	uint32_t used[PLANE_BANKS_BANKS] = { 0, 0, 0, 0 };
	uint16_t rdbs = 0;

	assert((config->rbg0_pn_bank < PLANE_BANKS_BANKS) && (config->rbg0_cg_bank < PLANE_BANKS_BANKS) &&
	    (config->table_bank < PLANE_BANKS_BANKS));
	if (rbg1_on) {
		assert(((config->rbg0_pn_bank < _RBG1_CG_BANK) && (config->rbg0_cg_bank < _RBG1_CG_BANK)) ||
		    !"rotation: with RBG1 on, VRAM-B is RBG1's and RBG0 keeps to VRAM-A (p. 49)");
	}
	for (uint32_t s = 0; s < ROTATION_SCREENS; s++) {
		rotation_state_t * const state = &layer->rbg[s];
		const rotation_plane_t * const plane = state->plane;

		if (plane == NULL) {
			continue;
		}
		if (plane->bitmap) {
			const uint32_t bytes = _bitmap_bytes(plane);
			const uint32_t banks = _align(bytes, PLANE_BANKS_BANK_SIZE) / PLANE_BANKS_BANK_SIZE;

			assert(((cg_bank[s] + banks) <= PLANE_BANKS_BANKS) || !"rotation: the bit map runs past VRAM");
			state->cg_vram = (uint32_t)cg_bank[s] * PLANE_BANKS_BANK_SIZE;
			for (uint32_t b = cg_bank[s]; b < (cg_bank[s] + banks); b++) {
				assert((used[b] == 0) || !"rotation: the bit map's banks hold other data");
				used[b] = PLANE_BANKS_BANK_SIZE;
				rdbs |= (uint16_t)(_RDBS_CG << (b * _RDBS_BITS));
			}
			continue;
		}
		assert((pn_bank[s] != cg_bank[s]) ||
		    !"rotation: pattern names and characters in one bank (RAMCTL gives a bank one use, p. 149)");
		state->two_words = !_one_word_allowed(plane);
		for (;;) {
			const uint32_t tiles_at = (uint32_t)cg_bank[s] * PLANE_BANKS_BANK_SIZE + used[cg_bank[s]];

			state->tile_chars = (uint16_t)(_tile_bytes(plane) / PATTERN_NAME_CHAR_UNIT);
			state->first_char = (uint16_t)((tiles_at / PATTERN_NAME_CHAR_UNIT) & PATTERN_NAME_CHAR_MASK);
			if (state->two_words ||
			    pattern_name_chars_share(plane->big, plane->tile_count, state->first_char, state->tile_chars)) {
				break;
			}
			state->two_words = true;
		}
		state->cg_vram = (uint32_t)cg_bank[s] * PLANE_BANKS_BANK_SIZE + used[cg_bank[s]];
		used[cg_bank[s]] += (uint32_t)plane->tile_count * _tile_bytes(plane);
		const uint8_t params = _params(plane);

		for (uint8_t p = 0; p < ROTATION_PARAMS; p++) {
			if ((params & (1U << p)) == 0) {
				continue;
			}
			const rotation_image_t * const image = &plane->image[p];
			const uint32_t pt = _page_tiles(plane);
			const uint32_t pages = (image->map_width / pt) * (image->map_height / pt);

			// A plane starts on its size (Table 4.8, p. 83).
			used[pn_bank[s]] = _align(used[pn_bank[s]], _plane_bytes(plane, image, state->two_words));
			state->pn_vram[p] = (uint32_t)pn_bank[s] * PLANE_BANKS_BANK_SIZE + used[pn_bank[s]];
			used[pn_bank[s]] += pages * _page_bytes(plane, state->two_words);
		}
		if (s == ROTATION_SCREEN_RBG0) {
			rdbs |= (uint16_t)(_RDBS_PN << (pn_bank[s] * _RDBS_BITS));
			rdbs |= (uint16_t)(_RDBS_CG << (cg_bank[s] * _RDBS_BITS));
		}
	}
	// The tables, after the data in their bank, or at its end under its reserved bytes (#720). With more sets than one
	// (#1108) all the sets' parameter tables, then the first set's coefficient tables, A's and B's, and the next ones.
	{
		const uint32_t base = (uint32_t)config->table_bank * PLANE_BANKS_BANK_SIZE;
		const uint32_t sets = layer->sets;
		const uint32_t more = (sets - 1) * ROTATION_PARAMS * ROTATION_COEF_BYTES;

		if (config->tables_at_end) {
			const uint32_t end = base + PLANE_BANKS_BANK_SIZE -
			    plane_banks_kept(config->table_bank, config->reserved[config->table_bank]);

			layer->coef_vram[ROTATION_PARAM_B] = ((end / ROTATION_COEF_BYTES) - 1) * ROTATION_COEF_BYTES - more;
			layer->coef_vram[ROTATION_PARAM_A] = layer->coef_vram[ROTATION_PARAM_B] - ROTATION_COEF_BYTES;
			layer->table_vram = layer->coef_vram[ROTATION_PARAM_A] - sets * ROTATION_TABLES_BYTES;
			assert((layer->table_vram >= base + used[config->table_bank]) ||
			    !"rotation: the tables at the bank's end run into the layer's data");
		} else {
			layer->table_vram = _align(base + used[config->table_bank], ROTATION_TABLES_BYTES);
			layer->coef_vram[ROTATION_PARAM_A] = _align(layer->table_vram + sets * ROTATION_TABLES_BYTES,
			    ROTATION_COEF_BYTES);
			layer->coef_vram[ROTATION_PARAM_B] = layer->coef_vram[ROTATION_PARAM_A] + ROTATION_COEF_BYTES;
		}
		used[config->table_bank] = layer->coef_vram[ROTATION_PARAM_B] + ROTATION_COEF_BYTES + more - base;
		assert(((uint32_t)layer->height * _COEF_BYTES <= ROTATION_COEF_BYTES) ||
		    !"rotation: more display lines than a coefficient table holds");
	}
	// dbgio's NBG3 reads VRAM-B1 while dbgio is started (#345). With RBG1 no normal scroll screen is displayed
	// (p. 49), and the cycle pattern of a bank that is RBG0's is ignored (p. 31).
	const bool dbgio = dbgio_vdp2_default_started();

	assert(!dbgio || !rbg1_on || !"rotation: RBG1 takes NBG3, dbgio's text, off the display (p. 49)");
	assert(!dbgio || ((rdbs & (_RDBS_BANK_MASK << (DBGIO_VDP2_DEFAULT_BANK * _RDBS_BITS))) == 0) ||
	    !"rotation: VRAM-B1 is RBG0's, and the reads of dbgio's text are in it (p. 31)");
	for (uint32_t b = 0; b < PLANE_BANKS_BANKS; b++) {
		assert((used[b] <= PLANE_BANKS_BANK_SIZE - plane_banks_kept((uint8_t)b, config->reserved[b])) ||
		    !"rotation: the data runs into a bank's reserved bytes");
	}

	// Colour RAM, by screen.
	static const uint16_t cram_entries[VDP2_CRAM_MODES] = { _CRAM_ENTRIES_MODE_0, _CRAM_ENTRIES_MODE_1, _CRAM_ENTRIES_MODE_2 };
	const vdp2_cram_mode_t cram_mode = vdp2_cram_mode_get();

	assert((cram_mode < VDP2_CRAM_MODES) || !"rotation: colour RAM mode 3 (3.4 names modes 0 to 2, p. 43)");
	const uint32_t entries = cram_entries[cram_mode];
	uint32_t next = config->cram_first;

	assert(((config->cram_first % PLANE_CRAM_BLOCK) == 0) || !"rotation: cram_first not on a 256-entry boundary");
	// The colour RAM the palettes take, told to dbgio before each screen's palettes are written (dbgio.h, #355):
	// nothing yet, then from cram_first to the end of the last screen's.
	dbgio_vdp2_cram_claim(DBGIO_VDP2_CRAM_ROTATION, (vdp2_cram_t)VDP2_CRAM_ADDR(0), (vdp2_cram_t)VDP2_CRAM_ADDR(0));
	for (uint32_t s = 0; s < ROTATION_SCREENS; s++) {
		rotation_state_t * const state = &layer->rbg[s];

		if ((state->plane == NULL) || (_PALETTE_SIZE[state->plane->colours] == 0)) {
			continue;
		}
		const uint32_t region = _align(next, PLANE_CRAM_BLOCK);
		const uint32_t words = (uint32_t)state->plane->palette_count * _PALETTE_SIZE[state->plane->colours];

		next = region + words;
		assert(((next <= (uint32_t)config->cram_first + config->cram_count) && (next <= entries)) ||
		    !"rotation: the palettes don't fit in the colour RAM given");
		state->cram_region = (uint16_t)region;

		// A long word an entry in mode 2, a word in modes 0 and 1 (Figure 3.10, p. 44); the registers take the offset
		// in 256 entries whatever the mode (CRAOFA/CRAOFB, below).
		const uint32_t entry_bytes = (state->plane->palettes32 != NULL) ? _CRAM_ENTRY_BYTES_RGB888 : _CRAM_ENTRY_BYTES;

		dbgio_vdp2_cram_claim(DBGIO_VDP2_CRAM_ROTATION,
		    (vdp2_cram_t)(VDP2_CRAM_ADDR(0) + config->cram_first * entry_bytes),
		    (vdp2_cram_t)(VDP2_CRAM_ADDR(0) + next * entry_bytes));
		if (state->plane->palettes32 != NULL) {
			volatile uint32_t * const cram = (volatile uint32_t *)(VDP2_CRAM_ADDR(0) + region * _CRAM_ENTRY_BYTES_RGB888);

			for (uint32_t i = 0; i < words; i++) {
				cram[i] = state->plane->palettes32[i];
			}
		} else {
			volatile uint16_t * const cram = (volatile uint16_t *)(VDP2_CRAM_ADDR(0) + region * _CRAM_ENTRY_BYTES);

			for (uint32_t i = 0; i < words; i++) {
				cram[i] = state->plane->palettes[i];
			}
		}
	}

	// Data and registers.
	vdp2_ioregs_t * const regs = vdp2_regs_get();
	uint16_t bgon = (uint16_t)(regs->bgon & ~(_BGON_R0ON | _BGON_R1ON | _BGON_R0TPON));

	if (rbg1_on) {
		// When R0ON and R1ON are both 1, write 0 into the N0ON, N1ON, N2ON, N3ON bits (p. 49).
		bgon &= (uint16_t)~(_BGON_NBG_ON | _BGON_N0TPON);
	}
	regs->ramctl = (uint16_t)((regs->ramctl & ~_RDBS_MASK) | rdbs);
	// The rotation parameters' fields only: N0PLSZ to N3PLSZ (bits 0 to 7, p. 81) are the normal screens' (#720).
	regs->plsz &= (uint16_t)~((_PLSZ_PARAM_MASK << _PLSZ_A_SHIFT) | (_PLSZ_PARAM_MASK << _PLSZ_B_SHIFT));
	for (uint32_t s = 0; s < ROTATION_SCREENS; s++) {
		rotation_state_t * const state = &layer->rbg[s];
		const rotation_plane_t * const plane = state->plane;

		if (plane == NULL) {
			continue;
		}
		const uint8_t params = _params(plane);
		const uint16_t caos = (uint16_t)((state->cram_region / PLANE_CRAM_BLOCK) & 0x7U);
		uint16_t pnc = 0;

		if (plane->bitmap) {
			volatile uint32_t * const clear = (volatile uint32_t *)VDP2_VRAM_ADDR(0, state->cg_vram);
			const uint32_t row = (uint32_t)plane->picture_width * _BITS[plane->colours] / 8;
			const uint32_t stride = (uint32_t)_BITMAP_W * _BITS[plane->colours] / 8;

			for (uint32_t i = 0; i < (_bitmap_bytes(plane) / 4); i++) {
				clear[i] = 0;
			}
			for (uint32_t y = 0; (plane->picture != NULL) && (y < plane->picture_height); y++) {
				_copy16(state->cg_vram + y * stride, (const uint8_t *)plane->picture + y * row, row);
			}
			// The bit map's boundary in RxMP, for both parameters (Table 4.11, p. 97); R0BMP (BMPNB) at 0: the
			// palette is where the colour RAM offset points.
			const uint32_t boundary = (state->cg_vram / PLANE_BANKS_BANK_SIZE) & _MPOFR_FIELD_MASK;

			regs->mpofr = (uint16_t)((boundary << _MPOFR_A_SHIFT) | (boundary << _MPOFR_B_SHIFT));
			regs->bmpnb &= (uint16_t)~0x00FFU;
			regs->chctlb = (uint16_t)((regs->chctlb & ~_CHCTLB_R0_MASK) |
			    ((uint16_t)plane->colours << _CHCTLB_R0CHCN_SHIFT) | _CHCTLB_R0BMEN |
			    ((plane->picture_height > _BITMAP_H_SHORT) ? _CHCTLB_R0BMSZ : 0));
		} else {
			_copy16(state->cg_vram, plane->tiles, (uint32_t)plane->tile_count * _tile_bytes(plane));
			// The supplement: the first character's bits, and the palette bits 6-4 the maps share (one word), or the
			// screen-over cell's own (two words, where the supplement serves the over pattern name only).
			uint32_t over_chr = state->first_char;
			uint32_t over_pal = 0;
			bool over_seen = false;

			for (uint8_t p = 0; p < ROTATION_PARAMS; p++) {
				const rotation_image_t * const image = &plane->image[p];

				if ((params & (1U << p)) == 0) {
					continue;
				}
				_map_write(state, image, state->pn_vram[p]);
				_maps_set(state, image, p);
				if (!over_seen) {
					over_pal = _supplement_palette(plane, image->map[0]);
				}
				if ((image->over == ROTATION_OVER_PATTERN) && state->two_words && !over_seen) {
					over_chr = state->first_char + (uint32_t)PLANE_CELL_TILE(image->over_cell) * state->tile_chars;
					over_pal = _supplement_palette(plane, image->over_cell);
					over_seen = true;
				}
			}
			for (uint8_t p = 0; p < ROTATION_PARAMS; p++) {
				const rotation_image_t * const image = &plane->image[p];

				if (((params & (1U << p)) == 0) || (image->over != ROTATION_OVER_PATTERN)) {
					continue;
				}
				// The over pattern name is one word, whatever the plane's (p. 115).
				const uint16_t word = (uint16_t)pattern_name_word(plane->colours, plane->big, false,
				    state->first_char, state->tile_chars, image->over_cell);

				if (p == ROTATION_PARAM_A) {
					regs->ovpnra = word;
				} else {
					regs->ovpnrb = word;
				}
			}
			const uint16_t supplement = _supplement(plane, over_chr, over_pal);

			// Both parameters' over cells take the one supplement.
			for (uint8_t p = 0; p < ROTATION_PARAMS; p++) {
				const rotation_image_t * const image = &plane->image[p];

				assert(((params & (1U << p)) == 0) || (image->over != ROTATION_OVER_PATTERN) ||
				    (_supplement(plane,
				    state->first_char + (uint32_t)PLANE_CELL_TILE(image->over_cell) * state->tile_chars,
				    _supplement_palette(plane, image->over_cell)) ==
				    supplement) || !"rotation: the two screen-over cells need different supplement bits");
			}
			pnc = (uint16_t)((state->two_words ? 0 : _PNC_ONE_WORD) | supplement);
			if (s == ROTATION_SCREEN_RBG0) {
				regs->chctlb = (uint16_t)((regs->chctlb & ~_CHCTLB_R0_MASK) |
				    ((uint16_t)plane->colours << _CHCTLB_R0CHCN_SHIFT) | (plane->big ? _CHCTLB_R0CHSZ : 0));
				regs->pncr = pnc;
			} else {
				regs->chctla = (uint16_t)((regs->chctla & ~_CHCTLA_N0_MASK) |
				    ((uint16_t)plane->colours << _CHCTLA_N0CHCN_SHIFT) | (plane->big ? _CHCTLA_N0CHSZ : 0));
				regs->pncn0 = pnc;
			}
		}
		// The plane size and the screen-over process of each parameter shown (PLSZ, pp. 80-81).
		for (uint8_t p = 0; p < ROTATION_PARAMS; p++) {
			if ((params & (1U << p)) == 0) {
				continue;
			}
			const uint32_t shift = (p == ROTATION_PARAM_A) ? _PLSZ_A_SHIFT : _PLSZ_B_SHIFT;

			const rotation_image_t * const image = &plane->image[p];
			const uint32_t size = (_plane_wide(image) == 1) ? 0 : ((_plane_tall(image) == 1) ? _PLSZ_2X1 : _PLSZ_2X2);

			regs->plsz = (uint16_t)((regs->plsz & ~(_PLSZ_PARAM_MASK << shift)) | (size << shift) |
			    ((uint32_t)image->over << (shift + _PLSZ_OVR_SHIFT)));
		}
		if (s == ROTATION_SCREEN_RBG0) {
			regs->craofb = (uint16_t)((regs->craofb & ~0x7U) | caos);
			regs->prir = (uint16_t)((regs->prir & ~0x7U) | plane->priority);
			regs->rpmd = (uint16_t)(plane->mode & _RPMD_MASK);
			bgon |= (uint16_t)(_BGON_R0ON | (plane->opaque ? _BGON_R0TPON : 0));
		} else {
			regs->craofa = (uint16_t)((regs->craofa & ~0x7U) | caos);
			regs->prina = (uint16_t)((regs->prina & ~0x7U) | plane->priority);
			bgon |= (uint16_t)(_BGON_R1ON | (plane->opaque ? _BGON_N0TPON : 0));
		}
	}
	// The tables at zero until a view or a floor is set; no line reads Xst, Yst or KAst again (RPRCTL 0, p. 157), no
	// coefficient table. With more sets than one the VDP2 reads the first and the writes go to the second.
	for (uint32_t i = 0; i < ((uint32_t)layer->sets * ROTATION_TABLES_BYTES); i += 4) {
		_vram_write32(layer->table_vram + i, 0);
	}
	layer->back_set = (layer->sets > 1) ? 1 : 0;
	regs->rprctl = 0;
	regs->ktctl = 0;
	regs->ktaof = 0;
	// RPTA in words (ST-058-R2 6.3, p. 158-159): Janus's rule (#672).
	vdp2_scrn_rotation_table_address_set((vdp2_vram_t)VDP2_VRAM_ADDR(0, layer->table_vram));
	regs->bgon = bgon;
}

// A fix16 value as a table field: its bits under the field's mask (two's complement, the fraction cut to the
// field's last bit, Figure 6.2).
static uint32_t
_field(fix16_t value, uint32_t mask)
{
	return (uint32_t)value & mask;
}

static uint32_t
_point(int16_t value)
{
	assert(((value >= _POINT_MIN) && (value <= _POINT_MAX)) || !"rotation: a view point or centre past 13 bits");
	return (uint32_t)value & _POINT_MASK;
}

// The parameter's table of the set being written: the screen's dots, the matrix (rows A B C and D E F), the view's
// points, shift and scale, and the coefficient table's address.
static void
_table_fill(rotation_layer_t *layer, rotation_param_t param, const rotation_view_t *view, const fix16_t *matrix,
    uint32_t kast, fix16_t dkast)
{
	assert(((view->shift_x > -_SHIFT_LIMIT) && (view->shift_x < _SHIFT_LIMIT) &&
	    (view->shift_y > -_SHIFT_LIMIT) && (view->shift_y < _SHIFT_LIMIT)) ||
	    !"rotation: a shift past -8192 to 8192 (Figure 6.2)");

	const uint32_t t = _table_at(layer, param);

	// The screen's dots: start (0, 0, 0), a line down, a dot across.
	_vram_write32(t + _T_XST, 0);
	_vram_write32(t + _T_YST, 0);
	_vram_write32(t + _T_ZST, 0);
	_vram_write32(t + _T_DXST, 0);
	_vram_write32(t + _T_DYST, _field(_FIX16_ONE, _DELTA_MASK));
	_vram_write32(t + _T_DX, _field(_FIX16_ONE, _DELTA_MASK));
	_vram_write32(t + _T_DY, 0);
	for (uint32_t i = 0; i < _MATRIX_FIELDS; i++) {
		_vram_write32(t + _T_A + 4 * i, _field(matrix[i], _MATRIX_MASK));
	}
	_vram_write32(t + _T_PXY, (_point(view->view_x) << 16) | _point(view->view_y));
	_vram_write32(t + _T_PZ, _point(view->view_z) << 16);
	_vram_write32(t + _T_CXY, (_point(view->centre_x) << 16) | _point(view->centre_y));
	_vram_write32(t + _T_CZ, _point(view->centre_z) << 16);
	_vram_write32(t + _T_MX, _field(view->shift_x, _SHIFT_MASK));
	_vram_write32(t + _T_MY, _field(view->shift_y, _SHIFT_MASK));
	_vram_write32(t + _T_KX, _field(view->scale_x, _SCALE_MASK));
	_vram_write32(t + _T_KY, _field(view->scale_y, _SCALE_MASK));
	_vram_write32(t + _T_KAST, kast & _KAST_MASK);
	_vram_write32(t + _T_DKAST, _field(dkast, _DKA_MASK));
	_vram_write32(t + _T_DKAX, 0);
}

static void
_table_write(rotation_layer_t *layer, rotation_param_t param, const rotation_view_t *view, uint32_t kast,
    fix16_t dkast)
{
	assert(layer != NULL);
	assert(view != NULL);
	assert((param == ROTATION_PARAM_A) || (param == ROTATION_PARAM_B));
	assert(((view->scale_x > -_SCALE_LIMIT) && (view->scale_x < _SCALE_LIMIT) &&
	    (view->scale_y > -_SCALE_LIMIT) && (view->scale_y < _SCALE_LIMIT)) ||
	    !"rotation: a scale past -128 to 128 (Figure 6.2)");

	fix16_t sa, ca, sb, cb, sz, cz;

	fix16_sincos(view->angle_x, &sa, &ca);
	fix16_sincos(view->angle_y, &sb, &cb);
	fix16_sincos(view->angle_z, &sz, &cz);
	// The rows A B C and D E F of Rz Ry Rx (rotation_plane.h).
	const fix16_t sbsa = fix16_mul(sb, sa);
	const fix16_t sbca = fix16_mul(sb, ca);
	const fix16_t matrix[_MATRIX_FIELDS] = {
		fix16_mul(cz, cb),
		fix16_mul(cz, sbsa) - fix16_mul(sz, ca),
		fix16_mul(cz, sbca) + fix16_mul(sz, sa),
		fix16_mul(sz, cb),
		fix16_mul(sz, sbsa) + fix16_mul(cz, ca),
		fix16_mul(sz, sbca) - fix16_mul(cz, sa)
	};
	_table_fill(layer, param, view, matrix, kast, dkast);
}

void
rotation_view_set(rotation_layer_t *layer, rotation_param_t param, const rotation_view_t *view)
{
	_table_write(layer, param, view, 0, 0);

	vdp2_ioregs_t * const regs = vdp2_regs_get();
	const uint32_t shift = (param == ROTATION_PARAM_B) ? _KTCTL_B_SHIFT : 0;

	regs->ktctl = (uint16_t)(regs->ktctl & ~(_KTCTL_FIELD_MASK << shift));
}

// Whether the coefficients of the set's table are already these; when they aren't, the record is as if they were,
// since the caller writes them now. _COEF_NONE is never kept.
static bool
_coef_kept(const rotation_layer_t *layer, rotation_param_t param, _coef_kind_t kind, fix16_t a, fix16_t b, fix16_t c)
{
	_coef_written_t * const written = &_coef_written[layer->back_set][param];
	const uint32_t coef = _coef_at(layer, param);

	if ((kind != _COEF_NONE) && (written->kind == kind) && (written->a == a) && (written->b == b) &&
	    (written->c == c) && (written->coef == coef) && (written->lines == layer->height)) {
		return true;
	}

	// Another layer's table can be over another record's.
	for (uint32_t set = 0; set < _SETS_MAX; set++) {
		for (uint32_t p = 0; p < ROTATION_PARAMS; p++) {
			if ((_coef_written[set][p].coef < (coef + ROTATION_COEF_BYTES)) &&
			    (coef < (_coef_written[set][p].coef + ROTATION_COEF_BYTES))) {
				_coef_written[set][p].kind = _COEF_NONE;
			}
		}
	}

	*written = (_coef_written_t){ .coef = coef, .kind = kind, .a = a, .b = b, .c = c, .lines = layer->height };

	return false;
}

// KAst: the first coefficient's number (its address over its bytes), the part past 16 bits in KTAOF. The sets are in
// one bank, so their KTAOF is the same.
static uint32_t
_coef_number(const rotation_layer_t *layer, rotation_param_t param)
{
	return _coef_at(layer, param) / _COEF_BYTES;
}

// KTCTL and KTAOF for the parameter's coefficient table: two words, kx and ky (p. 168).
static void
_coef_on(const rotation_layer_t *layer, rotation_param_t param, bool line_colours)
{
	vdp2_ioregs_t * const regs = vdp2_regs_get();
	const uint32_t shift = (param == ROTATION_PARAM_B) ? _KTCTL_B_SHIFT : 0;
	const uint32_t ktctl = _KTCTL_KTE | (line_colours ? _KTCTL_KLCE : 0);
	const uint32_t number = _coef_number(layer, param);

	regs->ktctl = (uint16_t)((regs->ktctl & ~(_KTCTL_FIELD_MASK << shift)) | (ktctl << shift));
	regs->ktaof = (uint16_t)((regs->ktaof & ~(_KTAOF_FIELD_MASK << shift)) |
	    (((number / _KTAOS_UNIT) & _KTAOF_FIELD_MASK) << shift));
}

void
rotation_floor_set(rotation_layer_t *layer, rotation_param_t param, const rotation_floor_t *floor)
{
	assert(floor != NULL);
	assert(((floor->height > 0) && (floor->height < (fix16_t)(_SCALE_LIMIT))) ||
	    !"rotation: a floor's height past 0 to 128 (a coefficient's 7 integer bits, Figure 6.7)");

	const rotation_view_t view = {
		.angle_x = _ANGLE_DOWN,
		.angle_y = 0,
		.angle_z = floor->yaw,
		.scale_x = _FIX16_ONE,
		.scale_y = _FIX16_ONE,
		.centre_x = floor->centre_x,
		.centre_y = floor->horizon,
		.centre_z = (int16_t)-floor->focal,
		.view_x = floor->centre_x,
		.view_y = floor->horizon,
		.view_z = (int16_t)-floor->focal,
		.shift_x = floor->x - (fix16_t)((int32_t)floor->centre_x * _FIX16_ONE),
		.shift_y = floor->y - (fix16_t)((int32_t)floor->horizon * _FIX16_ONE)
	};

	_table_write(layer, param, &view, (_coef_number(layer, param) & 0xFFFFU) << 16, _FIX16_ONE);
	// The lines, unless the ones there are this floor's.
	const uint32_t coef = _coef_at(layer, param);
	const int32_t lines = _coef_kept(layer, param, (floor->line_colours == NULL) ? _COEF_FLOOR : _COEF_NONE,
	    floor->height, floor->horizon, 0) ? 0 : (int32_t)layer->height;

	for (int32_t v = 0; v < lines; v++) {
		uint32_t word;

		if (v <= floor->horizon) {
			word = ROTATION_COEF_MSB;
		} else {
			word = (uint32_t)fix16_div(floor->height, (fix16_t)((v - floor->horizon) * _FIX16_ONE)) & _COEF_K_MASK;
		}
		if (floor->line_colours != NULL) {
			word |= ((uint32_t)floor->line_colours[v] & ROTATION_COEF_LC_MASK) << ROTATION_COEF_LC_SHIFT;
		}
		_vram_write32(coef + (uint32_t)v * _COEF_BYTES, word);
	}

	_coef_on(layer, param, floor->line_colours_used);
}

// A matrix element: the axis's component times 4, its sign by the map's flip, rounded for the field's cut.
static fix16_t
_camera_element(fix16_t component, bool negate)
{
	const fix16_t value = component * (1 << _CAMERA_SHIFT);

	return (negate ? -value : value) + _CAMERA_ROUND;
}

void
rotation_camera_set(rotation_layer_t *layer, rotation_param_t param, const rotation_camera_t *camera,
    const rotation_surface_t *surface)
{
	assert(layer != NULL);
	assert((param == ROTATION_PARAM_A) || (param == ROTATION_PARAM_B));
	assert((camera != NULL) && (camera->rotation != NULL) && (surface != NULL));
	assert((surface->dots > 0) || !"rotation: a surface's dots a world unit not over 0");

	const fix16_vec3_t * const row = camera->rotation->row;

	assert(((row[0].y <= _CAMERA_ROLL_MAX) && (row[0].y >= -_CAMERA_ROLL_MAX)) ||
	    !"rotation: a camera with roll (its right axis isn't level)");

	const int32_t focal = (camera->focal + (_FIX16_ONE / 2)) / _FIX16_ONE;

	assert(((focal > 0) && (focal <= _POINT_MAX)) || !"rotation: a focal distance past 1 to 8191 dots");

	// The third column is taken by the table's whole focal (the view point is in whole dots).
	const fix16_t rest = fix16_div(camera->focal, (fix16_t)(focal * _FIX16_ONE));
	// right = -row 0, down = row 1, forward = -row 2 (rotation_plane.h).
	const fix16_t forward_x = -row[2].x;
	const fix16_t forward_y = -row[2].y;
	const fix16_t forward_z = -row[2].z;
	const fix16_t matrix[_MATRIX_FIELDS] = {
		_camera_element(-row[0].x, surface->flip_x),
		_camera_element(row[1].x, surface->flip_x),
		_camera_element(fix16_mul(forward_x, rest), surface->flip_x),
		_camera_element(-row[0].z, surface->flip_z),
		_camera_element(row[1].z, surface->flip_z),
		_camera_element(fix16_mul(forward_z, rest), surface->flip_z)
	};
	const fix16_t eye_u = fix16_mul(camera->position.x - surface->origin_x, surface->dots);
	const fix16_t eye_v = fix16_mul(camera->position.z - surface->origin_z, surface->dots);
	const rotation_view_t view = {
		.scale_x = _FIX16_ONE,
		.scale_y = _FIX16_ONE,
		.centre_x = camera->centre_x,
		.centre_y = camera->centre_y,
		.centre_z = (int16_t)-focal,
		.view_x = camera->centre_x,
		.view_y = camera->centre_y,
		.view_z = (int16_t)-focal,
		.shift_x = (surface->flip_x ? -eye_u : eye_u) - (fix16_t)((int32_t)camera->centre_x * _FIX16_ONE),
		.shift_y = (surface->flip_z ? -eye_v : eye_v) - (fix16_t)((int32_t)camera->centre_y * _FIX16_ONE)
	};

	_table_fill(layer, param, &view, matrix, (_coef_number(layer, param) & 0xFFFFU) << 16, _FIX16_ONE);

	// A line's ray falls d(V) = (V - centre_y) down.y + focal forward.y and meets the surface at height / d of it;
	// the coefficient is that in map dots, a quarter of it for the matrix's 4.
	const fix16_t height = fix16_mul(surface->height - camera->position.y, surface->dots) >> _CAMERA_SHIFT;
	const fix16_t step = row[1].y;
	const fix16_t first = fix16_mul(camera->focal, forward_y) - (fix16_t)((int32_t)camera->centre_y * step);

	if (!_coef_kept(layer, param, _COEF_CAMERA, height, first, step)) {
		const uint32_t coef = _coef_at(layer, param);
		const uint32_t high = (uint32_t)((height < 0) ? -height : height) >> _COEF_LIMIT_LOG2;
		fix16_t fall = first;

		for (uint32_t v = 0; v < layer->height; v++, fall += step) {
			const uint32_t depth = (uint32_t)((fall < 0) ? -fall : fall);
			uint32_t word = ROTATION_COEF_MSB;

			// The ray meets it ahead (the signs agree), less than 128 away.
			if ((height != 0) && ((height < 0) == (fall < 0)) && (depth > high)) {
				word = (uint32_t)fix16_div(height, fall) & _COEF_K_MASK;
			}
			_vram_write32(coef + v * _COEF_BYTES, word);
		}
	}

	_coef_on(layer, param, false);
}

void
rotation_tables_put(rotation_layer_t *layer)
{
	assert(layer != NULL);
	assert(layer->tables_twice || !"rotation: rotation_tables_put without the config's tables_twice");

	// The first set's address, each next one 100H after it (RPTA, p. 158), in the shadow for the next commit.
	vdp2_scrn_rotation_table_address_set((vdp2_vram_t)VDP2_VRAM_ADDR(0,
	    layer->table_vram + (uint32_t)layer->back_set * ROTATION_TABLES_BYTES));
	const uint8_t next = (uint8_t)(layer->back_set + 1);

	layer->back_set = (next < layer->sets) ? next : 0;
}

// RPRCTL (p. 157): RAXSTRE bit 0, RAYSTRE bit 1, RAKASTRE bit 2; parameter B's eight bits up.
#define _RPRCTL_B_SHIFT		8
#define _RPRCTL_FIELD_MASK	0x7U
#define _RPRCTL_XSTRE		0x1U
#define _RPRCTL_YSTRE		0x2U
#define _RPRCTL_KASTRE		0x4U

void
rotation_reread_set(rotation_param_t param, bool xst, bool yst, bool kast)
{
	assert((param == ROTATION_PARAM_A) || (param == ROTATION_PARAM_B));
	vdp2_ioregs_t * const regs = vdp2_regs_get();
	const uint32_t shift = (param == ROTATION_PARAM_B) ? _RPRCTL_B_SHIFT : 0;
	const uint32_t bits = (xst ? _RPRCTL_XSTRE : 0) | (yst ? _RPRCTL_YSTRE : 0) | (kast ? _RPRCTL_KASTRE : 0);

	regs->rprctl = (uint16_t)((regs->rprctl & ~(_RPRCTL_FIELD_MASK << shift)) | (bits << shift));
}

void
rotation_over_set(rotation_param_t param, rotation_over_t over)
{
	assert((param == ROTATION_PARAM_A) || (param == ROTATION_PARAM_B));
	assert(((over == ROTATION_OVER_REPEAT) || (over == ROTATION_OVER_CLEAR) || (over == ROTATION_OVER_CLEAR_512)) ||
	    !"rotation: rotation_over_set takes REPEAT, CLEAR or CLEAR_512");

	vdp2_ioregs_t * const regs = vdp2_regs_get();
	const uint32_t shift = ((param == ROTATION_PARAM_A) ? _PLSZ_A_SHIFT : _PLSZ_B_SHIFT) + _PLSZ_OVR_SHIFT;

	regs->plsz = (uint16_t)((regs->plsz & ~(_PLSZ_OVR_MASK << shift)) | ((uint32_t)over << shift));
}

void
rotation_start_set(const rotation_layer_t *layer, rotation_param_t param, fix16_t xst, fix16_t yst)
{
	assert(layer != NULL);
	assert((param == ROTATION_PARAM_A) || (param == ROTATION_PARAM_B));
	const uint32_t t = _table_at(layer, param);

	_vram_write32(t + _T_XST, _field(xst, _XST_MASK));
	_vram_write32(t + _T_YST, _field(yst, _XST_MASK));
}

vdp2_vram_t
rotation_vram_get(const rotation_layer_t *layer, rotation_screen_t screen)
{
	assert(layer != NULL);
	assert(((screen <= ROTATION_SCREEN_RBG1) && (layer->rbg[screen].plane != NULL)) ||
	    !"rotation: no plane on that screen");
	return VDP2_VRAM_ADDR(0, layer->rbg[screen].cg_vram);
}

// #388's include is here and not with the others: a line added above would move the __LINE__ of every
// assert below it, and a program that doesn't use what follows has to stay the same byte for byte.
#include <vdp2/usage.h>

// #388: the pieces as rotation_layer_set puts them: each screen's characters or bit map, its pattern name tables
// (one a rotation parameter it reads), and the parameter and coefficient tables, from table_vram to the end of the
// second coefficient table. The colour RAM is the palettes' claim (vdp2/usage.h).
bool
rotation_layer_usage_add(const rotation_layer_t *layer)
{
	assert(layer != NULL);

	bool kept = true;

	vdp2_usage_clear(layer);
	for (uint32_t s = 0; s < ROTATION_SCREENS; s++) {
		const rotation_state_t * const state = &layer->rbg[s];
		const rotation_plane_t * const plane = state->plane;

		if (plane == NULL) {
			continue;
		}
		if (plane->bitmap) {
			kept = vdp2_usage_add(layer, VDP2_USAGE_VRAM, state->cg_vram, _bitmap_bytes(plane)) && kept;
			continue;
		}
		kept = vdp2_usage_add(layer, VDP2_USAGE_VRAM, state->cg_vram,
		    (uint32_t)plane->tile_count * _tile_bytes(plane)) && kept;
		const uint8_t params = _params(plane);

		for (uint8_t p = 0; p < ROTATION_PARAMS; p++) {
			if ((params & (1U << p)) == 0) {
				continue;
			}
			const rotation_image_t * const image = &plane->image[p];
			const uint32_t pt = _page_tiles(plane);
			const uint32_t pages = (image->map_width / pt) * (image->map_height / pt);

			kept = vdp2_usage_add(layer, VDP2_USAGE_VRAM, state->pn_vram[p],
			    pages * _page_bytes(plane, state->two_words)) && kept;
		}
	}
	kept = vdp2_usage_add(layer, VDP2_USAGE_VRAM, layer->table_vram,
	    layer->coef_vram[ROTATION_PARAM_B] + ROTATION_COEF_BYTES +
	    (layer->sets - 1U) * ROTATION_PARAMS * ROTATION_COEF_BYTES - layer->table_vram) && kept;

	return kept;
}
