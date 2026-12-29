/**
 *    Name:         vdp2_test.c
 *    Description:  Host-side test for Janus's VDP2 scroll screen setters: checks that a scroll screen
 *                  set as cells after being set as a bitmap leaves the same register shadow as a screen
 *                  set as cells from the start, catching issue #78 (a scroll screen not reset going
 *                  from bitmap to cell format) and #93 (RBG0's plane size written into PLSZ's
 *                  screen-over bits), and that a screen set as a bitmap gets the size and colour count
 *                  bits the VDP2 reads (#94), that the setters stop with an assert on what they can't
 *                  set (#122), that the VRAM control vdp2_vram_control_set keeps is the one it was
 *                  given (#187), that the colour calculation setters write their bits where ST-058-R2
 *                  puts them, nothing else, and stop on what the VDP2 has no bits for (#69), and that
 *                  vdp2_vram_control_set leaves RAMCTL's colour RAM mode and RDBS fields alone (#389), and that
 *                  vdp2_scrn_rotation_over_pattern_set writes OVPNRA or OVPNRB whole, nothing else (#571), and
 *                  that the register-level calls write the bits, byte or word they name and nothing else, and the
 *                  tables go to VRAM where and as they are given (#581), and that a screen's fields from the
 *                  manual's values and the calls by field and by byte number write those bits alone, where
 *                  ST-058-R2 puts them (#613), and that a screen's maps, pattern name control and bit map from
 *                  addresses and a bank's use are the VDP2's rules (#614), and that vdp2_scrn_rotation_rp_table_set
 *                  writes RPTA from the word address (#672) and vdp2_scrn_pnd_set's supplement is Figure 4.10's
 *                  (#671), and that vdp2_scrn_rotation_rp_mode_set writes RPMD's two bits whole (#728) and
 *                  vdp2_scrn_rotation_coeff_params_set one parameter's KTCTL fields, off included (#729), and that
 *                  the cycle pattern calls take a bank number's two low bits alike (#731), and that
 *                  vdp2_cram_mode_set takes only the colour RAM modes the manual gives and writes CRMD alone (#760), and that
 *                  vdp2_scrn_sf_set writes each screen's special function fields and no other bit (#939), and
 *                  vdp2_scrn_sf_cc_mode_set each screen's two bits of SFCCMD (#1139).
 *    Version:      0.19.0
 *    Created:      20-11-2026
 *    Modified:     08-12-2026 (0.8.0: the screen-over pattern name setter, #571)
 *                  08-12-2026 (0.9.0: the register-level calls and the tables written to VRAM, #581)
 *                  09-12-2026 (0.10.0: a screen's fields and the calls by field and by byte number, #613)
 *                  09-12-2026 (0.11.0: maps, pages, bit maps and the rotation banks from addresses, #614)
 *                  13-12-2026 (0.12.0: rp_table_set's RPTA, #672; pnd_set's supplement against Figure 4.10, #671)
 *                  13-12-2026 (0.13.0: rp_mode_set's RPMD from mode 3, #728)
 *                  13-12-2026 (0.14.0: coeff_params_set's KTCTL fields for A and B, #729)
 *                  13-12-2026 (0.15.0: the cycle pattern words by bank number, #731)
 *                  14-12-2026 (0.16.0: vdp2_cram.c built in place of its getter's copy; its mode setter, #760)
 *                  14-12-2026 (0.16.1: the kept start writes RAMCTL's shadow alone since #568, merged with #760)
 *                  15-12-2026 (0.17.0: vdp2_scrn_rotation_matrix_center_set, the translation from a kept center, #825)
 *                  21-12-2026 (0.18.0: vdp2_scrn_sf_set's fields, screen by screen, #939; RAMCTL's reads and writes
 *                  by memcpy, which GCC on Linux takes, #842)
 *                  28-12-2026 (0.19.0: the special colour calculation modes, #1139)
 *    Author:       Sebastian Toyos
 */

#include <setjmp.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <vdp2/cram.h>
#include <vdp2/map.h>
#include <vdp2/scrn.h>
#include <vdp2/sprite.h>
#include <vdp2/vram.h>

// After the VDP2 headers, which include sys/cdefs.h first (as before #581).
#include <gamemath/color/rgb1555.h>

#include <cpu/dmac.h>

#include "vdp-internal.h"

#include "../vdp2_fields/figure_4_10.h"

// Defined here so the setters (linked from vdp2_scrn_cell.c and vdp2_scrn_bitmap.c) find it through
// _state_vdp2().
struct state_vdp2 __state_vdp2;

// The VDP2's register block as host/scu/map.h places it: vdp2_vram_control_set writes VRSIZE and RAMCTL here.
// (host/assert.h leaves static_assert out, so vram_control_kept checks that it holds one at run time.)
uint64_t vdp2_test_ioregs[VDP2_TEST_IOREGS_WORDS];

// vdp2_vram.c's start, which no header declares: Janus's vdp2 init calls it.
void __vdp2_vram_init(void);

// vdp2_cram.c's starts, which no header declares either: __vdp2_cram_init clears colour RAM through the DMAC below.
void __vdp2_cram_init(void);
void __vdp2_cram_kept_init(void);

// __vdp2_vram_init and __vdp2_cram_init clear VRAM and colour RAM with the SH-2's DMAC; the test has neither, and
// reads no VRAM.
void cpu_dmac_memset(cpu_dmac_channel_t ch, void *dst, uint32_t value, size_t size) {
	(void)ch;
	(void)dst;
	(void)value;
	(void)size;
}

// CRAM mode 1 in RAMCTL bits 12-13, the mode Janus's __vdp2_cram_init() sets at start.
#define RAMCTL_CRAM_MODE_1 0x1000

// The bitmap fields as the VDP2 reads them (emu/src/vdp2/vdp2.cpp: _configNBG0, _configNBG1,
// _configRBG0, _readSizeBitmap, _fetchPixelCell). The expected values come from the register, not from
// Janus's enums.
#define N0BMEN		0x0002	// CHCTLA bit 1: NBG0 is a bitmap
#define N0BMSZ_SHIFT	2	// CHCTLA bits 2-3: NBG0's bitmap size
#define N0BMSZ_MASK	0x3
#define N0CHCN_SHIFT	4	// CHCTLA bits 4-6: NBG0's colour count
#define N0CHCN_MASK	0x7
#define N1BMEN		0x0200	// CHCTLA bit 9: NBG1 is a bitmap
#define N1BMSZ_SHIFT	10	// CHCTLA bits 10-11: NBG1's bitmap size
#define N1BMSZ_MASK	0x3
#define N1CHCN_SHIFT	12	// CHCTLA bits 12-13: NBG1's colour count
#define N1CHCN_MASK	0x3
#define R0BMEN		0x0200	// CHCTLB bit 9: RBG0 is a bitmap
#define R0BMSZ_SHIFT	10	// CHCTLB bit 10: RBG0's bitmap size
#define R0BMSZ_MASK	0x1
#define R0CHCN_SHIFT	12	// CHCTLB bits 12-14: RBG0's colour count
#define R0CHCN_MASK	0x7

// Codes of the bitmap size field (_readSizeBitmap).
#define BMSZ_512X256	0
#define BMSZ_512X512	1

// Codes of the colour count field (_fetchPixelCell).
#define CHCN_16		0
#define CHCN_256	1
#define CHCN_2048	2
#define CHCN_32K	3	// RGB 5-5-5
#define CHCN_16M	4	// RGB 8-8-8

// How many entries of bitmap_cccs[] a screen takes, from the first.
#define CCC_COUNT_ALL		5	// 16 to 16M colours
#define CCC_COUNT_NO_16M	4	// 16 to 32K colours: NBG1's colour count has two bits

typedef struct {
	vdp2_scrn_t screen;
	const char *name;
	bool in_chctlb;
	uint16_t bitmap_enable;
	unsigned bmsz_shift;
	uint16_t bmsz_mask;
	unsigned chcn_shift;
	uint16_t chcn_mask;
	size_t ccc_count;
} screen_info_t;

// Each screen's bitmap enable bit (the one vdp2_scrn_bitmap_ccc_set() sets), bitmap size and colour
// count fields, in CHCTLA or CHCTLB. The VDP2 User's Manual (ST-058-R2) gives the same bits (CHCTLA and
// CHCTLB, pp. 60-61), and says the colour count field also counts a bitmap's colours. Its table 1.4 gives
// NBG0 and RBG0 16 to 16,770,000 colours, and NBG1 16 to 32,768; 16,770,000 colours only in the normal
// TV screen modes, not in hi-res (#94).
static const screen_info_t screens[] = {
	{ VDP2_SCRN_NBG0,    "NBG0",    false, N0BMEN, N0BMSZ_SHIFT, N0BMSZ_MASK, N0CHCN_SHIFT, N0CHCN_MASK, CCC_COUNT_ALL },
	{ VDP2_SCRN_NBG1,    "NBG1",    false, N1BMEN, N1BMSZ_SHIFT, N1BMSZ_MASK, N1CHCN_SHIFT, N1CHCN_MASK, CCC_COUNT_NO_16M },
	{ VDP2_SCRN_RBG0,    "RBG0",    true,  R0BMEN, R0BMSZ_SHIFT, R0BMSZ_MASK, R0CHCN_SHIFT, R0CHCN_MASK, CCC_COUNT_ALL },
	{ VDP2_SCRN_RBG0_PA, "RBG0_PA", true,  R0BMEN, R0BMSZ_SHIFT, R0BMSZ_MASK, R0CHCN_SHIFT, R0CHCN_MASK, CCC_COUNT_ALL },
	{ VDP2_SCRN_RBG0_PB, "RBG0_PB", true,  R0BMEN, R0BMSZ_SHIFT, R0BMSZ_MASK, R0CHCN_SHIFT, R0CHCN_MASK, CCC_COUNT_ALL },
};

static const size_t SCREEN_COUNT = sizeof screens / sizeof screens[0];

static void reset_state(void) {
	memset(&__state_vdp2, 0, sizeof __state_vdp2);
	__state_vdp2.shadow_regs.ramctl = RAMCTL_CRAM_MODE_1;
}

// Cells B: the format every case ends with.
static void fill_cells_b(vdp2_scrn_cell_format_t *fmt, vdp2_scrn_normal_map_t *map, vdp2_scrn_t scrn) {
	memset(fmt, 0, sizeof *fmt);
	memset(map, 0, sizeof *map);
	fmt->scroll_screen = scrn;
	fmt->ccc = VDP2_SCRN_CCC_PALETTE_16;
	fmt->char_size = VDP2_SCRN_CHAR_SIZE_1X1;
	fmt->pnd_size = 1;
	fmt->aux_mode = VDP2_SCRN_AUX_MODE_0;
	fmt->plane_size = VDP2_SCRN_PLANE_SIZE_1X1;
	fmt->cpd_base = VDP2_VRAM_ADDR(0, 0x00000);
	fmt->palette_base = VDP2_CRAM_ADDR(0x0100);
	map->plane_a = VDP2_VRAM_ADDR(2, 0x00000);
	map->plane_b = VDP2_VRAM_ADDR(2, 0x00800);
	map->plane_c = VDP2_VRAM_ADDR(2, 0x01000);
	map->plane_d = VDP2_VRAM_ADDR(2, 0x01800);
}

// Cells A: a different cell format, used to verify that re-setting cells from a different cell format
// also produces the correct shadow. 2x2 planes on every screen: a plane size written outside the bits
// cells B's 1x1 clears stays behind (#93, RBG0's size landing in PLSZ's screen-over bits).
static void fill_cells_a(vdp2_scrn_cell_format_t *fmt, vdp2_scrn_normal_map_t *map, vdp2_scrn_t scrn) {
	memset(fmt, 0, sizeof *fmt);
	memset(map, 0, sizeof *map);
	fmt->scroll_screen = scrn;
	fmt->ccc = VDP2_SCRN_CCC_PALETTE_256;
	fmt->char_size = VDP2_SCRN_CHAR_SIZE_2X2;
	fmt->pnd_size = 2;
	fmt->aux_mode = VDP2_SCRN_AUX_MODE_1;
	fmt->plane_size = VDP2_SCRN_PLANE_SIZE_2X2;
	fmt->cpd_base = VDP2_VRAM_ADDR(3, 0x04000);
	fmt->palette_base = VDP2_CRAM_ADDR(0x0300);
	map->plane_a = VDP2_VRAM_ADDR(1, 0x08000);
	map->plane_b = VDP2_VRAM_ADDR(1, 0x0A000);
	map->plane_c = VDP2_VRAM_ADDR(1, 0x0C000);
	map->plane_d = VDP2_VRAM_ADDR(1, 0x0E000);
}

// Bitmap: 512x512 is a size every one of the five screens has; a non-zero palette base so the bitmap
// palette number register gets bits.
static void fill_bitmap(vdp2_scrn_bitmap_format_t *fmt, vdp2_scrn_t scrn) {
	memset(fmt, 0, sizeof *fmt);
	fmt->scroll_screen = scrn;
	fmt->ccc = VDP2_SCRN_CCC_PALETTE_256;
	fmt->bitmap_size = VDP2_SCRN_BITMAP_SIZE_512X512;
	fmt->palette_base = VDP2_CRAM_ADDR(0x0300);
	fmt->bitmap_base = VDP2_VRAM_ADDR(2, 0x00000);
}

typedef struct {
	vdp2_scrn_bitmap_size_t size;
	uint16_t code;
	const char *name;
} bitmap_size_case_t;

// 512x256 and 512x512 are the sizes all five screens have.
static const bitmap_size_case_t bitmap_sizes[] = {
	{ VDP2_SCRN_BITMAP_SIZE_512X256, BMSZ_512X256, "512x256" },
	{ VDP2_SCRN_BITMAP_SIZE_512X512, BMSZ_512X512, "512x512" }
};

static const size_t BITMAP_SIZE_COUNT = sizeof bitmap_sizes / sizeof bitmap_sizes[0];

typedef struct {
	vdp2_scrn_ccc_t ccc;
	uint16_t code;
	const char *name;
} ccc_case_t;

static const ccc_case_t bitmap_cccs[] = {
	{ VDP2_SCRN_CCC_PALETTE_16,   CHCN_16,   "16 colours" },
	{ VDP2_SCRN_CCC_PALETTE_256,  CHCN_256,  "256 colours" },
	{ VDP2_SCRN_CCC_PALETTE_2048, CHCN_2048, "2048 colours" },
	{ VDP2_SCRN_CCC_RGB_32768,    CHCN_32K,  "32K colours" },
	{ VDP2_SCRN_CCC_RGB_16770000, CHCN_16M,  "16M colours" }
};

// Copies made with memcpy, not by assignment: regs_equal() compares the whole structures with memcmp, and assignment
// may leave padding with any value. vdp2_ioregs_t has none on any compiler since #742 (vdp2/map.h checks it); the
// copies stay memcpy so the comparison doesn't rest on that.
static void cells_from_start(vdp2_scrn_t scrn, vdp2_ioregs_t *out) {
	vdp2_scrn_cell_format_t fmt;
	vdp2_scrn_normal_map_t map;
	reset_state();
	fill_cells_b(&fmt, &map, scrn);
	vdp2_scrn_cell_format_set(&fmt, &map);
	memcpy(out, &__state_vdp2.shadow_regs, sizeof *out);
}

static void bitmap_alone(vdp2_scrn_t scrn, vdp2_ioregs_t *out) {
	vdp2_scrn_bitmap_format_t fmt;
	reset_state();
	fill_bitmap(&fmt, scrn);
	vdp2_scrn_bitmap_format_set(&fmt);
	memcpy(out, &__state_vdp2.shadow_regs, sizeof *out);
}

static void cells_after_cells(vdp2_scrn_t scrn, vdp2_ioregs_t *out) {
	vdp2_scrn_cell_format_t fmt_a, fmt_b;
	vdp2_scrn_normal_map_t map_a, map_b;
	reset_state();
	fill_cells_a(&fmt_a, &map_a, scrn);
	vdp2_scrn_cell_format_set(&fmt_a, &map_a);
	fill_cells_b(&fmt_b, &map_b, scrn);
	vdp2_scrn_cell_format_set(&fmt_b, &map_b);
	memcpy(out, &__state_vdp2.shadow_regs, sizeof *out);
}

static void cells_after_bitmap(vdp2_scrn_t scrn, vdp2_ioregs_t *out) {
	vdp2_scrn_bitmap_format_t bfmt;
	vdp2_scrn_cell_format_t cfmt;
	vdp2_scrn_normal_map_t cmap;
	reset_state();
	fill_bitmap(&bfmt, scrn);
	vdp2_scrn_bitmap_format_set(&bfmt);
	fill_cells_b(&cfmt, &cmap, scrn);
	vdp2_scrn_cell_format_set(&cfmt, &cmap);
	memcpy(out, &__state_vdp2.shadow_regs, sizeof *out);
}

// Sets the screen as a bitmap of each size and colour count it takes and compares the register's fields
// with the codes the VDP2 reads, so a setter writing a field into the wrong bits fails. Returns how many
// cases differ; with print, prints each one.
static int bitmap_field_mismatches(const screen_info_t *info, bool print) {
	int mismatches = 0;
	for (size_t i = 0; i < BITMAP_SIZE_COUNT; i++) {
		for (size_t j = 0; j < info->ccc_count; j++) {
			vdp2_scrn_bitmap_format_t fmt;
			reset_state();
			fill_bitmap(&fmt, info->screen);
			fmt.bitmap_size = bitmap_sizes[i].size;
			fmt.ccc = bitmap_cccs[j].ccc;
			vdp2_scrn_bitmap_format_set(&fmt);
			uint16_t reg = info->in_chctlb ? __state_vdp2.shadow_regs.chctlb : __state_vdp2.shadow_regs.chctla;
			uint16_t size = (reg >> info->bmsz_shift) & info->bmsz_mask;
			uint16_t colours = (reg >> info->chcn_shift) & info->chcn_mask;
			bool enabled = (reg & info->bitmap_enable) != 0;
			if (!enabled || size != bitmap_sizes[i].code || colours != bitmap_cccs[j].code) {
				mismatches++;
				if (print) {
					printf("     %s, %s: %s 0x%04X, enable %d, size %u (want %u), colours %u (want %u)\n",
						bitmap_sizes[i].name,
						bitmap_cccs[j].name,
						info->in_chctlb ? "CHCTLB" : "CHCTLA",
						reg,
						enabled,
						(unsigned)size,
						(unsigned)bitmap_sizes[i].code,
						(unsigned)colours,
						(unsigned)bitmap_cccs[j].code);
				}
			}
		}
	}
	return mismatches;
}

typedef struct {
	const char *name;
	size_t offset;
} reg_entry_t;

// The registers the screen setters write, in the order they appear in vdp2_ioregs_t.
static const reg_entry_t reg_table[] = {
	{ "RAMCTL",  offsetof(vdp2_ioregs_t, ramctl)  },
	{ "BGON",    offsetof(vdp2_ioregs_t, bgon)    },
	{ "CHCTLA",  offsetof(vdp2_ioregs_t, chctla)  },
	{ "CHCTLB",  offsetof(vdp2_ioregs_t, chctlb)  },
	{ "BMPNA",   offsetof(vdp2_ioregs_t, bmpna)   },
	{ "BMPNB",   offsetof(vdp2_ioregs_t, bmpnb)   },
	{ "PNCN0",   offsetof(vdp2_ioregs_t, pncn0)   },
	{ "PNCN1",   offsetof(vdp2_ioregs_t, pncn1)   },
	{ "PNCN2",   offsetof(vdp2_ioregs_t, pncn2)   },
	{ "PNCN3",   offsetof(vdp2_ioregs_t, pncn3)   },
	{ "PNCR",    offsetof(vdp2_ioregs_t, pncr)    },
	{ "PLSZ",    offsetof(vdp2_ioregs_t, plsz)    },
	{ "MPOFN",   offsetof(vdp2_ioregs_t, mpofn)   },
	{ "MPOFR",   offsetof(vdp2_ioregs_t, mpofr)   },
	{ "MPABN0",  offsetof(vdp2_ioregs_t, mpabn0)  },
	{ "MPCDN0",  offsetof(vdp2_ioregs_t, mpcdn0)  },
	{ "MPABN1",  offsetof(vdp2_ioregs_t, mpabn1)  },
	{ "MPCDN1",  offsetof(vdp2_ioregs_t, mpcdn1)  },
	{ "MPABN2",  offsetof(vdp2_ioregs_t, mpabn2)  },
	{ "MPCDN2",  offsetof(vdp2_ioregs_t, mpcdn2)  },
	{ "MPABN3",  offsetof(vdp2_ioregs_t, mpabn3)  },
	{ "MPCDN3",  offsetof(vdp2_ioregs_t, mpcdn3)  },
	{ "MPABRA",  offsetof(vdp2_ioregs_t, mpabra)  },
	{ "MPCDRA",  offsetof(vdp2_ioregs_t, mpcdra)  },
	{ "MPEFRA",  offsetof(vdp2_ioregs_t, mpefra)  },
	{ "MPGHRA",  offsetof(vdp2_ioregs_t, mpghra)  },
	{ "MPIJRA",  offsetof(vdp2_ioregs_t, mpijra)  },
	{ "MPKLRA",  offsetof(vdp2_ioregs_t, mpklra)  },
	{ "MPMNRA",  offsetof(vdp2_ioregs_t, mpmnra)  },
	{ "MPOPRA",  offsetof(vdp2_ioregs_t, mpopra)  },
	{ "MPABRB",  offsetof(vdp2_ioregs_t, mpabrb)  },
	{ "MPCDRB",  offsetof(vdp2_ioregs_t, mpcdrb)  },
	{ "MPEFRB",  offsetof(vdp2_ioregs_t, mpefrb)  },
	{ "MPGHRB",  offsetof(vdp2_ioregs_t, mpghrb)  },
	{ "MPIJRB",  offsetof(vdp2_ioregs_t, mpijrb)  },
	{ "MPKLRB",  offsetof(vdp2_ioregs_t, mpklrb)  },
	{ "MPMNRB",  offsetof(vdp2_ioregs_t, mpmnrb)  },
	{ "MPOPRB",  offsetof(vdp2_ioregs_t, mpoprb)  },
	{ "CRAOFA",  offsetof(vdp2_ioregs_t, craofa)  },
	{ "CRAOFB",  offsetof(vdp2_ioregs_t, craofb)  },
};

static const size_t REG_TABLE_COUNT = sizeof reg_table / sizeof reg_table[0];

static uint16_t read_reg(const vdp2_ioregs_t *regs, size_t offset) {
	uint16_t val;
	memcpy(&val, (const uint8_t *)regs + offset, sizeof val);
	return val;
}

// The whole register file is compared, so a setter writing a register the table doesn't name still
// fails the check; the table only names what differs.
static bool regs_equal(const vdp2_ioregs_t *control, const vdp2_ioregs_t *got) {
	return memcmp(control, got, sizeof *control) == 0;
}

static void print_reg_diffs(const vdp2_ioregs_t *control, const vdp2_ioregs_t *got) {
	bool any_table_diff = false;
	for (size_t i = 0; i < REG_TABLE_COUNT; i++) {
		uint16_t c = read_reg(control, reg_table[i].offset);
		uint16_t g = read_reg(got, reg_table[i].offset);
		if (c != g) {
			any_table_diff = true;
			printf("     %-7s control 0x%04X, got 0x%04X\n", reg_table[i].name, c, g);
		}
	}
	if (memcmp(control, got, sizeof *control) != 0 && !any_table_diff) {
		printf("     a register outside the table differs\n");
	}
}

static int g_checks = 0;
static int g_failures = 0;

// A case that expects a setter's assert (#122): host/assert.h calls vdp2_test_assert_failed, which jumps back
// here while a case is armed, and aborts otherwise.
static jmp_buf g_assert_jump;
static volatile bool g_assert_armed = false;
static const char *volatile g_assert_text = NULL;
// A case that goes on past the assert, as a libjanus built without its asserts does (#760): the assert is counted
// and returns.
static volatile bool g_assert_passed_over = false;
static volatile int g_assert_count = 0;

void vdp2_test_assert_failed(const char *file, int line, const char *expression) {
	if (g_assert_passed_over) {
		g_assert_text = expression;
		g_assert_count++;
		return;
	}
	if (g_assert_armed) {
		g_assert_text = expression;
		longjmp(g_assert_jump, 1);
	}
	fprintf(stderr, "%s:%d: assert failed: %s\n", file, line, expression);
	abort();
}

// Whether fn stops on an assert whose text holds text.
static bool asserts(void (*fn)(void), const char *text) {
	g_assert_text = NULL;
	g_assert_armed = true;
	if (setjmp(g_assert_jump) == 0) {
		fn();
		g_assert_armed = false;
		return false;
	}
	g_assert_armed = false;
	return (g_assert_text != NULL) && (strstr(g_assert_text, text) != NULL);
}

// The cases: a screen a setter doesn't list, colours a screen doesn't take, and a screen's planes in two
// map offsets, which the VDP2 can't show (one MPOFN field a screen, ST-058-R2 p. 87, Table 4.8 p. 84).
static void char_size_on_sprite(void) {
	vdp2_scrn_cell_format_t fmt;
	vdp2_scrn_normal_map_t map;
	reset_state();
	fill_cells_b(&fmt, &map, VDP2_SCRN_NBG0);
	fmt.scroll_screen = VDP2_SCRN_SPRITE;
	vdp2_scrn_char_size_set(&fmt);
}

static void nbg2_at_2048(void) {
	vdp2_scrn_cell_format_t fmt;
	vdp2_scrn_normal_map_t map;
	reset_state();
	fill_cells_b(&fmt, &map, VDP2_SCRN_NBG2);
	fmt.ccc = VDP2_SCRN_CCC_PALETTE_2048;
	vdp2_scrn_cell_ccc_set(&fmt);
}

// One-word names, 2x2 cells: 800H-byte pages, so a map offset spans 64 x 800H = 20000H bytes, one bank.
static void planes_in(vdp2_vram_t plane_b) {
	vdp2_scrn_cell_format_t fmt;
	vdp2_scrn_normal_map_t map;
	reset_state();
	fill_cells_b(&fmt, &map, VDP2_SCRN_NBG0);
	fmt.char_size = VDP2_SCRN_CHAR_SIZE_2X2;
	map.plane_a = VDP2_VRAM_ADDR(0, 0x00000);
	map.plane_b = plane_b;
	map.plane_c = VDP2_VRAM_ADDR(0, 0x00000);
	map.plane_d = VDP2_VRAM_ADDR(0, 0x00000);
	vdp2_scrn_cell_format_set(&fmt, &map);
}

static void planes_apart(void) {
	planes_in(VDP2_VRAM_ADDR(1, 0x00000));
}

static void planes_together(void) {
	planes_in(VDP2_VRAM_ADDR(0, 0x1F800));
}

// One-word names, 1x1 cells, the page at VRAM 0: map number 0, so MPOFN's NBG0 field is 0. The CPU's address
// of VRAM (25E00000H) holds bits a map number above the 512 KB doesn't have (Table 4.8's note, p. 84).
static uint16_t mpofn_of_page_at_0(void) {
	vdp2_scrn_cell_format_t fmt;
	vdp2_scrn_normal_map_t map;
	reset_state();
	fill_cells_b(&fmt, &map, VDP2_SCRN_NBG0);
	map.plane_a = VDP2_VRAM_ADDR(0, 0x00000);
	map.plane_b = VDP2_VRAM_ADDR(0, 0x00000);
	map.plane_c = VDP2_VRAM_ADDR(0, 0x00000);
	map.plane_d = VDP2_VRAM_ADDR(0, 0x00000);
	vdp2_scrn_cell_format_set(&fmt, &map);
	return __state_vdp2.shadow_regs.mpofn & 0x0007;
}

static void nbg1_bitmap_at_16m(void) {
	vdp2_scrn_bitmap_format_t fmt;
	reset_state();
	fill_bitmap(&fmt, VDP2_SCRN_NBG1);
	fmt.ccc = VDP2_SCRN_CCC_RGB_16770000;
	vdp2_scrn_bitmap_ccc_set(&fmt);
}

static void bitmap_size_on_nbg2(void) {
	vdp2_scrn_bitmap_format_t fmt;
	reset_state();
	fill_bitmap(&fmt, VDP2_SCRN_NBG2);
	vdp2_scrn_bitmap_size_set(&fmt);
}

// The control vdp2_vram_control_set keeps in the state is the one the program gave (#187). libyaul copied
// from the address of its parameter, a pointer, so the state held the pointer's bytes (and, on the SH-2, 4
// of the stack). __vdp2_vram_init hands it the state's own control: that one keeps Janus's defaults.
static bool vram_control_after_init(void) {
	reset_state();
	__vdp2_vram_init();
	const vdp2_vram_ctl_t *kept = __state_vdp2.vram_ctl;
	return (kept != NULL) && (kept->coeff_table == VDP2_VRAM_CTL_COEFF_TABLE_VRAM) &&
	    (kept->vram_mode == VDP2_VRAM_CTL_MODE_PART_BANK_BOTH);
}

static bool vram_control_kept(void) {
	if (sizeof(vdp2_ioregs_t) > sizeof(vdp2_test_ioregs)) {
		printf("     vdp2_test_ioregs (%u bytes) can't hold vdp2_ioregs_t (%u)\n",
		    (unsigned)sizeof(vdp2_test_ioregs), (unsigned)sizeof(vdp2_ioregs_t));
		return false;
	}
	reset_state();
	__vdp2_vram_init();
	// Neither field at its default, so a state left as init set it doesn't pass.
	const vdp2_vram_ctl_t given = {
		.coeff_table = VDP2_VRAM_CTL_COEFF_TABLE_CRAM,
		.vram_mode = VDP2_VRAM_CTL_MODE_PART_BANK_A
	};
	vdp2_vram_control_set(&given);
	const vdp2_vram_ctl_t *kept = __state_vdp2.vram_ctl;
	return (kept != NULL) && (kept != &given) && (kept->coeff_table == given.coeff_table) &&
	    (kept->vram_mode == given.vram_mode);
}

// RAMCTL (ST-058-R2, RAM Control Register, p. 45): CRKTE bit 15, CRMD bits 13-12, VRBMD and VRAMD bits 9-8, the
// RDBS fields bits 7-0. Janus's default VRAM control divides both VRAMs (VRBMD = VRAMD = 1) and keeps the
// coefficients in VRAM (CRKTE 0).
#define RAMCTL_CRKTE 0x8000
#define RAMCTL_CRAM_MODE_2 0x2000
#define RAMCTL_VRAM_BOTH 0x0300
// Some rotation data bank selects (RDBSB1 11B, RDBSB0 10B, RDBSA1 01B, RDBSA0 00B), so a setter that writes
// them is seen.
#define RAMCTL_RDBS_SOME 0x00E4

// __vdp2_vram_init after __vdp2_cram_init's mode 1 (#389): libyaul's cleared CRMD's low bit and set RDBSA0,
// RAMCTL 0301H, the colour RAM in mode 0 for every program that doesn't set its own.
static bool ramctl_after_init(void) {
	reset_state();
	__vdp2_vram_init();
	const uint16_t got = __state_vdp2.shadow_regs.ramctl;
	const uint16_t want = RAMCTL_CRAM_MODE_1 | RAMCTL_VRAM_BOTH;
	if (got != want) {
		printf("     RAMCTL %04XH, expected %04XH\n", got, want);
	}
	return got == want;
}

// The coefficients in colour RAM: CRKTE set, mode 1 kept, nothing else moved.
// reset_state, then __vdp2_vram_init for the state's VRAM control that vdp2_vram_control_set copies into (a
// NULL one is written through), then RAMCTL as reset_state leaves it, for the case to set its own.
static void ram_ctl_reset(void) {
	reset_state();
	__vdp2_vram_init();
	__state_vdp2.shadow_regs.ramctl = RAMCTL_CRAM_MODE_1;
}

static bool ramctl_coeff_cram(void) {
	ram_ctl_reset();
	__state_vdp2.shadow_regs.ramctl |= RAMCTL_RDBS_SOME;
	const vdp2_vram_ctl_t given = {
		.coeff_table = VDP2_VRAM_CTL_COEFF_TABLE_CRAM,
		.vram_mode = VDP2_VRAM_CTL_MODE_PART_BANK_BOTH
	};
	vdp2_vram_control_set(&given);
	const uint16_t got = __state_vdp2.shadow_regs.ramctl;
	const uint16_t want = RAMCTL_CRKTE | RAMCTL_CRAM_MODE_1 | RAMCTL_VRAM_BOTH | RAMCTL_RDBS_SOME;
	if (got != want) {
		printf("     RAMCTL %04XH, expected %04XH\n", got, want);
	}
	return got == want;
}

// The coefficients in VRAM leave the program's mode 2 and its RDBS fields as they are.
static bool ramctl_mode_2_kept(void) {
	ram_ctl_reset();
	__state_vdp2.shadow_regs.ramctl = RAMCTL_CRAM_MODE_2 | RAMCTL_RDBS_SOME;
	const vdp2_vram_ctl_t given = {
		.coeff_table = VDP2_VRAM_CTL_COEFF_TABLE_VRAM,
		.vram_mode = VDP2_VRAM_CTL_MODE_PART_BANK_BOTH
	};
	vdp2_vram_control_set(&given);
	const uint16_t got = __state_vdp2.shadow_regs.ramctl;
	const uint16_t want = RAMCTL_CRAM_MODE_2 | RAMCTL_VRAM_BOTH | RAMCTL_RDBS_SOME;
	if (got != want) {
		printf("     RAMCTL %04XH, expected %04XH\n", got, want);
	}
	return got == want;
}

// When CRKTE is 1, switch Color RAM to mode 1 (p. 45): the coefficients in colour RAM in mode 2.
static void coeff_cram_in_mode_2(void) {
	ram_ctl_reset();
	__state_vdp2.shadow_regs.ramctl = RAMCTL_CRAM_MODE_2;
	const vdp2_vram_ctl_t given = {
		.coeff_table = VDP2_VRAM_CTL_COEFF_TABLE_CRAM,
		.vram_mode = VDP2_VRAM_CTL_MODE_PART_BANK_BOTH
	};
	vdp2_vram_control_set(&given);
}

static void check(const char *screen_name, const char *what, bool passed) {
	g_checks++;
	if (passed) {
		printf("ok   %s: %s\n", screen_name, what);
	} else {
		printf("FAIL %s: %s\n", screen_name, what);
		g_failures++;
	}
}

#ifdef VDP2_TEST_CC
// Colour calculation (#69): each setter's bits where ST-058-R2 puts them, and nothing else of the register file
// changed. CCCTL (1800ECH, pp. 240-241, appendix p. 311): N0CCEN bit 0 to N3CCEN bit 3, R0CCEN bit 4, LCCCEN
// bit 5, SPCCEN bit 6, CCMD bit 8, CCRTMD bit 9, EXCCEN bit 10; no bit for the back screen. CCRNA, CCRNB, CCRR,
// CCRLB (180108H to 18010EH, p. 243): NBG0 bits 4-0 and NBG1 12-8 of CCRNA, NBG2 and NBG3 the same of CCRNB,
// RBG0 bits 4-0 of CCRR, the line colour screen bits 4-0 and the back screen 12-8 of CCRLB. CCRSA to CCRSD
// (180100H to 180106H, p. 210): sprite register 2n in bits 4-0, 2n + 1 in bits 12-8. SPCTL (1800E0H, p. 207):
// SPCCCS bits 13-12, SPCCN bits 10-8. TVMD's HRESO (bits 2-0): 0 and 1 the normal resolutions, the only ones
// the extended calculation takes (p. 240).
#define CC_RATIO_MASK 0x1F
#define CC_CCCTL_KNOWN 0x077F
#define CC_CCCTL_LCCCEN 0x0020
#define CC_CCCTL_EXCCEN 0x0400
#define CC_CCCTL_MODE 0x0300
#define CC_SPCTL_CC 0x3700
#define CC_SPCTL_OTHERS 0x003F
// Any start value: the setters must replace their own field and keep the rest.
#define CC_START 0x1515

typedef struct cc_bit_case {
	vdp2_scrn_t screen;
	const char *name;
	uint16_t bit;
} cc_bit_case_t;

static const cc_bit_case_t cc_enables[] = {
	{ VDP2_SCRN_NBG0, "NBG0", 0x0001 },
	{ VDP2_SCRN_NBG1, "NBG1", 0x0002 },
	{ VDP2_SCRN_NBG2, "NBG2", 0x0004 },
	{ VDP2_SCRN_NBG3, "NBG3", 0x0008 },
	{ VDP2_SCRN_RBG0, "RBG0", 0x0010 },
	{ VDP2_SCRN_RBG0_PA, "RBG0_PA", 0x0010 },
	{ VDP2_SCRN_RBG0_PB, "RBG0_PB", 0x0010 },
	{ VDP2_SCRN_SPRITE, "SPRITE", 0x0040 },
};

typedef struct cc_field_case {
	vdp2_scrn_t screen;
	const char *name;
	size_t offset;
	unsigned shift;
} cc_field_case_t;

static const cc_field_case_t cc_ratios[] = {
	{ VDP2_SCRN_NBG0, "NBG0", offsetof(vdp2_ioregs_t, ccrna), 0 },
	{ VDP2_SCRN_NBG1, "NBG1", offsetof(vdp2_ioregs_t, ccrna), 8 },
	{ VDP2_SCRN_NBG2, "NBG2", offsetof(vdp2_ioregs_t, ccrnb), 0 },
	{ VDP2_SCRN_NBG3, "NBG3", offsetof(vdp2_ioregs_t, ccrnb), 8 },
	{ VDP2_SCRN_RBG0, "RBG0", offsetof(vdp2_ioregs_t, ccrr), 0 },
	{ VDP2_SCRN_RBG0_PA, "RBG0_PA", offsetof(vdp2_ioregs_t, ccrr), 0 },
	{ VDP2_SCRN_RBG0_PB, "RBG0_PB", offsetof(vdp2_ioregs_t, ccrr), 0 },
	{ VDP2_SCRN_BACK, "BACK", offsetof(vdp2_ioregs_t, ccrlb), 8 },
};

static const uint8_t cc_ratio_values[] = { 0, 1, 17, 30, 31 };

static void write_reg(vdp2_ioregs_t *regs, size_t offset, uint16_t value) {
	memcpy((uint8_t *)regs + offset, &value, sizeof value);
}

// The register file with every colour calculation register at CC_START (CCCTL at its known bits less the case's,
// SPCTL at its other fields), so a setter that writes a whole register, or the wrong one, shows.
static void cc_reset(void) {
	reset_state();
	__state_vdp2.shadow_regs.ccctl = CC_CCCTL_KNOWN;
	__state_vdp2.shadow_regs.spctl = CC_SPCTL_OTHERS | 0x2500;
	__state_vdp2.shadow_regs.ccrsa = CC_START;
	__state_vdp2.shadow_regs.ccrsb = CC_START;
	__state_vdp2.shadow_regs.ccrsc = CC_START;
	__state_vdp2.shadow_regs.ccrsd = CC_START;
	__state_vdp2.shadow_regs.ccrna = CC_START;
	__state_vdp2.shadow_regs.ccrnb = CC_START;
	__state_vdp2.shadow_regs.ccrr = CC_START;
	__state_vdp2.shadow_regs.ccrlb = CC_START;
}

// Whether the register file is before with one register changed to value.
static bool cc_only(const vdp2_ioregs_t *before, size_t offset, uint16_t value) {
	vdp2_ioregs_t expected;
	memcpy(&expected, before, sizeof expected);
	write_reg(&expected, offset, value);
	bool same = regs_equal(&expected, &__state_vdp2.shadow_regs);
	if (!same) {
		print_reg_diffs(&expected, &__state_vdp2.shadow_regs);
	}
	return same;
}

static bool cc_enable_case(const cc_bit_case_t *c) {
	const size_t ccctl = offsetof(vdp2_ioregs_t, ccctl);
	vdp2_ioregs_t before;
	cc_reset();
	__state_vdp2.shadow_regs.ccctl = CC_CCCTL_KNOWN & ~c->bit;
	memcpy(&before, &__state_vdp2.shadow_regs, sizeof before);
	vdp2_scrn_cc_set(c->screen);
	bool set = cc_only(&before, ccctl, CC_CCCTL_KNOWN);
	memcpy(&before, &__state_vdp2.shadow_regs, sizeof before);
	vdp2_scrn_cc_unset(c->screen);
	bool unset = cc_only(&before, ccctl, CC_CCCTL_KNOWN & ~c->bit);
	return set && unset;
}

static bool cc_ratio_case(const cc_field_case_t *c) {
	bool ok = true;
	for (size_t i = 0; i < sizeof cc_ratio_values; i++) {
		const uint8_t ratio = cc_ratio_values[i];
		vdp2_ioregs_t before;
		cc_reset();
		memcpy(&before, &__state_vdp2.shadow_regs, sizeof before);
		vdp2_scrn_cc_ratio_set(c->screen, ratio);
		const uint16_t value = (uint16_t)((CC_START & ~(CC_RATIO_MASK << c->shift)) | (ratio << c->shift));
		ok = cc_only(&before, c->offset, value) && ok;
	}
	return ok;
}

static bool cc_sprite_ratios(void) {
	static const size_t regs[] = {
		offsetof(vdp2_ioregs_t, ccrsa), offsetof(vdp2_ioregs_t, ccrsb),
		offsetof(vdp2_ioregs_t, ccrsc), offsetof(vdp2_ioregs_t, ccrsd)
	};
	bool ok = true;
	for (vdp2_sprite_register_t r = 0; r < 8; r++) {
		for (size_t i = 0; i < sizeof cc_ratio_values; i++) {
			const uint8_t ratio = cc_ratio_values[i];
			const unsigned shift = (r & 1) ? 8 : 0;
			vdp2_ioregs_t before;
			cc_reset();
			memcpy(&before, &__state_vdp2.shadow_regs, sizeof before);
			vdp2_sprite_cc_ratio_set(r, ratio);
			const uint16_t value = (uint16_t)((CC_START & ~(CC_RATIO_MASK << shift)) | (ratio << shift));
			if (!cc_only(&before, regs[r >> 1], value)) {
				printf("     sprite register %u, ratio %u\n", (unsigned)r, ratio);
				ok = false;
			}
		}
	}
	return ok;
}

static bool cc_sprite_conditions(void) {
	bool ok = true;
	for (unsigned condition = 0; condition < 4; condition++) {
		for (uint8_t number = 0; number < 8; number++) {
			vdp2_ioregs_t before;
			cc_reset();
			memcpy(&before, &__state_vdp2.shadow_regs, sizeof before);
			vdp2_sprite_cc_condition_set((vdp2_sprite_cc_condition_t)condition, number);
			const uint16_t value = (uint16_t)(CC_SPCTL_OTHERS | (condition << 12) | ((unsigned)number << 8));
			if (!cc_only(&before, offsetof(vdp2_ioregs_t, spctl), value)) {
				printf("     condition %u, number %u\n", condition, number);
				ok = false;
			}
		}
	}
	return ok;
}

static bool cc_modes(void) {
	static const struct {
		vdp2_scrn_cc_mode_t mode;
		uint16_t bits;
	} modes[] = {
		{ VDP2_SCRN_CC_RATIO_TOP, 0x0000 },
		{ VDP2_SCRN_CC_RATIO_SECOND, 0x0200 },
		{ VDP2_SCRN_CC_ADD, 0x0100 },
	};
	bool ok = true;
	for (size_t i = 0; i < sizeof modes / sizeof modes[0]; i++) {
		// From each of the other modes, so a setter that ORs without clearing shows.
		for (size_t from = 0; from < sizeof modes / sizeof modes[0]; from++) {
			vdp2_ioregs_t before;
			cc_reset();
			__state_vdp2.shadow_regs.ccctl = (uint16_t)((CC_CCCTL_KNOWN & ~CC_CCCTL_MODE) | modes[from].bits);
			memcpy(&before, &__state_vdp2.shadow_regs, sizeof before);
			vdp2_scrn_cc_mode_set(modes[i].mode);
			const uint16_t value = (uint16_t)((CC_CCCTL_KNOWN & ~CC_CCCTL_MODE) | modes[i].bits);
			ok = cc_only(&before, offsetof(vdp2_ioregs_t, ccctl), value) && ok;
		}
	}
	return ok;
}

// The extended calculation on and off in each horizontal resolution: on only in 0 and 1.
static bool cc_extended_in(uint16_t hreso) {
	const size_t ccctl = offsetof(vdp2_ioregs_t, ccctl);
	vdp2_ioregs_t before;
	cc_reset();
	__state_vdp2.shadow_regs.tvmd = hreso;
	__state_vdp2.shadow_regs.ccctl = CC_CCCTL_KNOWN & ~CC_CCCTL_EXCCEN;
	memcpy(&before, &__state_vdp2.shadow_regs, sizeof before);
	vdp2_scrn_cc_extended_set(true);
	bool on = cc_only(&before, ccctl, CC_CCCTL_KNOWN);
	memcpy(&before, &__state_vdp2.shadow_regs, sizeof before);
	vdp2_scrn_cc_extended_set(false);
	return on && cc_only(&before, ccctl, CC_CCCTL_KNOWN & ~CC_CCCTL_EXCCEN);
}

static uint16_t g_cc_hreso = 0;

static void cc_extended_on(void) {
	cc_reset();
	__state_vdp2.shadow_regs.tvmd = g_cc_hreso;
	vdp2_scrn_cc_extended_set(true);
}

static void cc_extended_off(void) {
	cc_reset();
	__state_vdp2.shadow_regs.tvmd = g_cc_hreso;
	vdp2_scrn_cc_extended_set(false);
}

static bool cc_lncl(void) {
	const size_t ccctl = offsetof(vdp2_ioregs_t, ccctl);
	vdp2_ioregs_t before;
	cc_reset();
	__state_vdp2.shadow_regs.ccctl = CC_CCCTL_KNOWN & ~CC_CCCTL_LCCCEN;
	memcpy(&before, &__state_vdp2.shadow_regs, sizeof before);
	vdp2_scrn_lncl_cc_set(true);
	bool ok = cc_only(&before, ccctl, CC_CCCTL_KNOWN);
	memcpy(&before, &__state_vdp2.shadow_regs, sizeof before);
	vdp2_scrn_lncl_cc_set(false);
	ok = cc_only(&before, ccctl, CC_CCCTL_KNOWN & ~CC_CCCTL_LCCCEN) && ok;
	for (size_t i = 0; i < sizeof cc_ratio_values; i++) {
		const uint8_t ratio = cc_ratio_values[i];
		cc_reset();
		memcpy(&before, &__state_vdp2.shadow_regs, sizeof before);
		vdp2_scrn_lncl_cc_ratio_set(ratio);
		ok = cc_only(&before, offsetof(vdp2_ioregs_t, ccrlb), (uint16_t)((CC_START & ~CC_RATIO_MASK) | ratio)) && ok;
	}
	return ok;
}

// What the setters refuse.
static void cc_set_back(void) { cc_reset(); vdp2_scrn_cc_set(VDP2_SCRN_BACK); }
static void cc_unset_back(void) { cc_reset(); vdp2_scrn_cc_unset(VDP2_SCRN_BACK); }
static void cc_set_none(void) { cc_reset(); vdp2_scrn_cc_set(VDP2_SCRN_NONE); }
static void cc_set_two(void) { cc_reset(); vdp2_scrn_cc_set(VDP2_SCRN_NBG0 | VDP2_SCRN_NBG1); }
static void cc_ratio_none(void) { cc_reset(); vdp2_scrn_cc_ratio_set(VDP2_SCRN_NONE, 0); }
static void cc_ratio_sprite(void) { cc_reset(); vdp2_scrn_cc_ratio_set(VDP2_SCRN_SPRITE, 0); }
static void cc_ratio_32(void) { cc_reset(); vdp2_scrn_cc_ratio_set(VDP2_SCRN_NBG0, 32); }
static void cc_lncl_ratio_32(void) { cc_reset(); vdp2_scrn_lncl_cc_ratio_set(32); }
static void cc_sprite_ratio_32(void) { cc_reset(); vdp2_sprite_cc_ratio_set(0, 32); }
static void cc_sprite_register_8(void) { cc_reset(); vdp2_sprite_cc_ratio_set(8, 0); }
static void cc_condition_4(void) { cc_reset(); vdp2_sprite_cc_condition_set((vdp2_sprite_cc_condition_t)4, 0); }
static void cc_number_8(void) { cc_reset(); vdp2_sprite_cc_condition_set(VDP2_SPRITE_CC_PRIORITY_LE, 8); }
static void cc_mode_both(void) { cc_reset(); vdp2_scrn_cc_mode_set((vdp2_scrn_cc_mode_t)0x0300); }

static void cc_checks(void) {
	for (size_t i = 0; i < sizeof cc_enables / sizeof cc_enables[0]; i++) {
		check(cc_enables[i].name, "vdp2_scrn_cc_set and _unset write its CCCTL bit alone", cc_enable_case(&cc_enables[i]));
	}
	for (size_t i = 0; i < sizeof cc_ratios / sizeof cc_ratios[0]; i++) {
		check(cc_ratios[i].name, "vdp2_scrn_cc_ratio_set writes its ratio field alone", cc_ratio_case(&cc_ratios[i]));
	}
	check("LNCL", "vdp2_scrn_lncl_cc_set and _ratio_set write LCCCEN and CCRLB bits 4-0 alone", cc_lncl());
	check("SPRITE", "vdp2_sprite_cc_ratio_set writes registers 0 to 7 in CCRSA to CCRSD", cc_sprite_ratios());
	check("SPRITE", "vdp2_sprite_cc_condition_set writes SPCCCS and SPCCN alone", cc_sprite_conditions());
	check("CCCTL", "vdp2_scrn_cc_mode_set writes CCMD and CCRTMD alone, from every mode", cc_modes());
	for (uint16_t hreso = 0; hreso < 8; hreso++) {
		char name[16];
		snprintf(name, sizeof name, "HRESO %u", (unsigned)hreso);
		g_cc_hreso = hreso;
		if (hreso <= 1) {
			check(name, "the extended calculation goes on and off", cc_extended_in(hreso));
		} else {
			check(name, "the extended calculation asserts", asserts(cc_extended_on, "normal resolution only"));
			check(name, "turning it off doesn't", !asserts(cc_extended_off, ""));
		}
	}
	check("BACK", "vdp2_scrn_cc_set asserts", asserts(cc_set_back, "the back screen has no enable bit"));
	check("BACK", "vdp2_scrn_cc_unset asserts", asserts(cc_unset_back, "the back screen has no enable bit"));
	check("NONE", "vdp2_scrn_cc_set asserts", asserts(cc_set_none, "a screen it doesn't take"));
	check("NBG0|NBG1", "vdp2_scrn_cc_set asserts", asserts(cc_set_two, "a screen it doesn't take"));
	check("NONE", "vdp2_scrn_cc_ratio_set asserts", asserts(cc_ratio_none, "a screen it doesn't take"));
	check("SPRITE", "vdp2_scrn_cc_ratio_set asserts",
	    asserts(cc_ratio_sprite, "the sprite's ratios are vdp2_sprite_cc_ratio_set's"));
	check("NBG0", "a ratio of 32 asserts", asserts(cc_ratio_32, "a ratio is 0 to 31"));
	check("LNCL", "a ratio of 32 asserts", asserts(cc_lncl_ratio_32, "a ratio is 0 to 31"));
	check("SPRITE", "a ratio of 32 asserts", asserts(cc_sprite_ratio_32, "a ratio is 0 to 31"));
	check("SPRITE", "register 8 asserts", asserts(cc_sprite_register_8, "sprite registers are 0 to 7"));
	check("SPRITE", "condition 4 asserts", asserts(cc_condition_4, "a condition vdp2_sprite_cc_condition_t doesn't name"));
	check("SPRITE", "condition number 8 asserts", asserts(cc_number_8, "a condition number is 0 to 7"));
	check("CCCTL", "CCMD and CCRTMD both set asserts", asserts(cc_mode_both, "a mode vdp2_scrn_cc_mode_t doesn't name"));
}
#endif

#ifdef VDP2_TEST_OVPNR
// The screen-over pattern name registers (#571): OVPNRA at 1800B8H for rotation parameter A, OVPNRB at 1800BAH for
// B, bits 15-0 each (ST-058-R2, 4.10, p. 116). Every register starts at OVPNR_START, so a setter that writes the
// other one, or any other register, shows.
#define OVPNR_START	0x5A5A

static const uint16_t ovpnr_values[] = { 0x0000, 0xFFFF, 0x8001, 0x1234 };

// One register word of a register file by its byte offset, as read_reg reads it.
static void write_reg_word(vdp2_ioregs_t *regs, size_t offset, uint16_t value) {
	memcpy((uint8_t *)regs + offset, &value, sizeof value);
}

static void ovpnr_reset(void) {
	reset_state();
	for (size_t offset = 0; offset < sizeof(vdp2_ioregs_t); offset += sizeof(uint16_t)) {
		write_reg_word(&__state_vdp2.shadow_regs, offset, OVPNR_START);
	}
}

// Whether each value lands whole in the register at offset, and nothing else changes.
static bool ovpnr_case(vdp2_scrn_t screen, size_t offset) {
	bool ok = true;
	for (size_t i = 0; i < sizeof ovpnr_values / sizeof ovpnr_values[0]; i++) {
		vdp2_ioregs_t expected;
		ovpnr_reset();
		memcpy(&expected, &__state_vdp2.shadow_regs, sizeof expected);
		write_reg_word(&expected, offset, ovpnr_values[i]);
		vdp2_scrn_rotation_over_pattern_set(screen, ovpnr_values[i]);
		if (!regs_equal(&expected, &__state_vdp2.shadow_regs)) {
			printf("     0x%04X: OVPNRA 0x%04X, OVPNRB 0x%04X\n", ovpnr_values[i],
			    read_reg(&__state_vdp2.shadow_regs, offsetof(vdp2_ioregs_t, ovpnra)),
			    read_reg(&__state_vdp2.shadow_regs, offsetof(vdp2_ioregs_t, ovpnrb)));
			ok = false;
		}
	}
	return ok;
}

static void ovpnr_nbg0(void) { ovpnr_reset(); vdp2_scrn_rotation_over_pattern_set(VDP2_SCRN_NBG0, 1); }
static void ovpnr_rbg0(void) { ovpnr_reset(); vdp2_scrn_rotation_over_pattern_set(VDP2_SCRN_RBG0, 1); }
static void ovpnr_both(void) {
	ovpnr_reset();
	vdp2_scrn_rotation_over_pattern_set((vdp2_scrn_t)(VDP2_SCRN_RBG0_PA | VDP2_SCRN_RBG0_PB), 1);
}

static void ovpnr_checks(void) {
	check("RBG0_PA", "vdp2_scrn_rotation_over_pattern_set writes OVPNRA whole, nothing else",
	    ovpnr_case(VDP2_SCRN_RBG0_PA, offsetof(vdp2_ioregs_t, ovpnra)));
	check("RBG0_PB", "vdp2_scrn_rotation_over_pattern_set writes OVPNRB whole, nothing else",
	    ovpnr_case(VDP2_SCRN_RBG0_PB, offsetof(vdp2_ioregs_t, ovpnrb)));
	check("NBG0", "vdp2_scrn_rotation_over_pattern_set asserts", asserts(ovpnr_nbg0, "VDP2_SCRN_RBG0_PA"));
	check("RBG0", "vdp2_scrn_rotation_over_pattern_set asserts (no parameter named)",
	    asserts(ovpnr_rbg0, "VDP2_SCRN_RBG0_PA"));
	check("RBG0_PA|RBG0_PB", "vdp2_scrn_rotation_over_pattern_set asserts", asserts(ovpnr_both, "VDP2_SCRN_RBG0_PA"));
}
#endif

#ifdef VDP2_TEST_REGS
// The register-level calls and the tables written to VRAM (#581). The VDP2's registers are 16-bit words at
// 180000H + offset, TVMD 000H to COBB 11EH (ST-058-R2 16.1, p. 296-314); a byte of the block is its word's high
// byte at the even offset, the SH-2 being big-endian (SH7604 Hardware Manual 2.2.2, p. 18). Every register starts at
// REGS_START, so a call that writes another register, or other bits, shows. The expected words are the rule's
// arithmetic, written out here.
#define REGS_START		0x5A5A
#define VRAM_BASE		0x25E00000UL
#define VRAM_BYTES		0x80000UL
#define VRAM_FILL		0xEE
#define BUS_LOG_COUNT		8
#define TABLE_LONGS		24	// a rotation parameter table, 60H bytes (ST-058-R2 6.3, Figures 6.2 and 6.3)
#define TABLE_B_OFFSET		0x80	// RPTA6 is 1 for parameter B (ST-058-R2 6.3, p. 158-159)
#define TABLE_GAP		0x20	// the bytes after each table's 60H that the VDP2 doesn't read
#define TABLES_AT		0x25E10080UL
#define COEFF_AT		0x25E40002UL	// a multiple of 2, not of 4
#define BACK_AT			0x25E3FFFEUL
#define BACK_COLOR		0x8421
// The registers the cases name, at 180000H + these (ST-058-R2 16.1, Register Map): this test's own, so a wrong
// offset in vdp2/map.h shows too. The words are read by these offsets from the start of the shadow, as its buffer
// holds them: since #742 vdp2_ioregs_t is the Saturn's layout on every compiler (vdp2/map.h checks each offset), and
// before it MSVC laid it out 128H bytes long.
#define REG_TVMD		0x000	// 180000H
#define REG_RAMCTL		0x00E	// 18000EH
#define REG_CHCTLB		0x02A	// 18002AH
#define REG_BMPNA		0x02C	// 18002CH
#define REG_PLSZ		0x03A	// 18003AH
#define REG_BKTAU		0x0AC	// 1800ACH
#define REG_BKTAL		0x0AE	// 1800AEH
#define REG_PRINA		0x0F8	// 1800F8H
#define REG_CLOFEN		0x110	// 180110H
#define REG_COBB		0x11E	// 18011EH

static uint8_t g_vram[VRAM_BYTES];
static uint32_t g_bus_writes;
static bool g_bus_outside;
static uint32_t g_bus_log[BUS_LOG_COUNT][2];

void vdp2_test_bus_write16(uint32_t address, uint16_t value) {
	if (g_bus_writes < BUS_LOG_COUNT) {
		g_bus_log[g_bus_writes][0] = address;
		g_bus_log[g_bus_writes][1] = value;
	}
	g_bus_writes++;
	if ((address < VRAM_BASE) || (address + 2 > VRAM_BASE + VRAM_BYTES)) {
		g_bus_outside = true;
		return;
	}
	g_vram[address - VRAM_BASE] = (uint8_t)(value >> 8);
	g_vram[address - VRAM_BASE + 1] = (uint8_t)value;
}

static void regs_put(vdp2_ioregs_t *regs, size_t offset, uint16_t value) {
	memcpy((uint8_t *)regs + offset, &value, sizeof value);
}

static void regs_fill(vdp2_ioregs_t *regs) {
	for (size_t offset = 0; offset < sizeof(vdp2_ioregs_t); offset += sizeof(uint16_t)) {
		regs_put(regs, offset, REGS_START);
	}
}

static void regs_reset(void) {
	reset_state();
	regs_fill(&__state_vdp2.shadow_regs);
	memset(vdp2_test_ioregs, 0, sizeof vdp2_test_ioregs);
	memset(g_vram, VRAM_FILL, sizeof g_vram);
	g_bus_writes = 0;
	g_bus_outside = false;
}

// The shadow is REGS_START everywhere but the given registers.
static bool regs_only(size_t count, const size_t *offsets, const uint16_t *words) {
	vdp2_ioregs_t expected;

	regs_fill(&expected);
	for (size_t i = 0; i < count; i++) {
		regs_put(&expected, offsets[i], words[i]);
	}
	if (!regs_equal(&expected, &__state_vdp2.shadow_regs)) {
		for (size_t offset = 0; offset < sizeof(vdp2_ioregs_t); offset += sizeof(uint16_t)) {
			if (read_reg(&expected, offset) != read_reg(&__state_vdp2.shadow_regs, offset)) {
				printf("     register %03X: 0x%04X where the rule gives 0x%04X\n", (unsigned)offset,
				    read_reg(&__state_vdp2.shadow_regs, offset), read_reg(&expected, offset));
			}
		}
		return false;
	}
	return true;
}

static bool regs_one(size_t offset, uint16_t word) {
	return regs_only(1, &offset, &word);
}

static bool bits_case(void) {
	regs_reset();
	vdp2_regs_bits_set(REG_CHCTLB, 0x0FF0, 0x1234);
	// (5A5A AND NOT 0FF0) OR (1234 AND 0FF0) = 500A OR 0230
	return regs_one(REG_CHCTLB, 0x523A);
}

static bool bits_outside_mask(void) {
	regs_reset();
	vdp2_regs_bits_set(REG_PLSZ, 0x00F0, 0xFFFF);
	// The value's bits outside the mask aren't written: (5A5A AND FF0F) OR 00F0
	return regs_one(REG_PLSZ, 0x5AFA);
}

static bool word_case(void) {
	regs_reset();
	vdp2_regs_word_set(REG_CLOFEN, 0x8001);
	return regs_one(REG_CLOFEN, 0x8001) && (vdp2_regs_word_get(REG_CLOFEN) == 0x8001);
}

static bool byte_even(void) {
	regs_reset();
	vdp2_regs_byte_set(REG_PRINA, 0xAB);
	return regs_one(REG_PRINA, 0xAB5A);
}

static bool byte_odd(void) {
	regs_reset();
	vdp2_regs_byte_set(REG_PRINA + 1, 0xCD);
	return regs_one(REG_PRINA, 0x5ACD);
}

static bool byte_bits(void) {
	regs_reset();
	vdp2_regs_byte_bits_set(REG_BMPNA + 1, 0x0F, 0x3C);
	// The low byte: (5A AND F0) OR (3C AND 0F)
	return regs_one(REG_BMPNA, 0x5A5C);
}

static bool byte_last(void) {
	regs_reset();
	vdp2_regs_byte_set(VDP2_REGS_BYTES - 1, 0x00);
	return regs_one(REG_COBB, 0x5A00);
}

static bool write_now_case(void) {
	regs_reset();
	regs_put(&__state_vdp2.shadow_regs, REG_RAMCTL, 0x1303);
	vdp2_regs_write_now(REG_RAMCTL);

	const uint16_t *written = (const uint16_t *)(const void *)vdp2_test_ioregs;
	bool ok = (written[REG_RAMCTL / 2] == 0x1303);

	for (size_t k = 0; k < sizeof(vdp2_ioregs_t) / 2; k++) {
		if ((k != REG_RAMCTL / 2) && (written[k] != 0)) {
			printf("     VDP2 register %03X written: 0x%04X\n", (unsigned)(k * 2), written[k]);
			ok = false;
		}
	}
	const size_t offset = REG_RAMCTL;
	const uint16_t word = 0x1303;
	return regs_only(1, &offset, &word) && ok;
}

static void word_odd(void) { regs_reset(); vdp2_regs_word_set(REG_TVMD + 1, 0); }
static void word_past(void) { regs_reset(); vdp2_regs_word_set(VDP2_REGS_BYTES, 0); }
static void bits_odd(void) { regs_reset(); vdp2_regs_bits_set(REG_TVMD + 1, 0xFFFF, 0); }
static void byte_past(void) { regs_reset(); vdp2_regs_byte_set(VDP2_REGS_BYTES, 0); }
static void write_now_past(void) { regs_reset(); vdp2_regs_write_now(VDP2_REGS_BYTES); }

static vdp2_scrn_rotation_table_t g_tables[2];

static uint32_t vram_long(uint32_t address) {
	const uint8_t *b = &g_vram[address - VRAM_BASE];

	return ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];
}

static bool vram_untouched(uint32_t address, uint32_t count) {
	for (uint32_t k = 0; k < count; k++) {
		if (g_vram[address - VRAM_BASE + k] != VRAM_FILL) {
			printf("     VRAM %08X written\n", (unsigned)(address + k));
			return false;
		}
	}
	return true;
}

static bool tables_case(void) {
	regs_reset();
	for (uint32_t k = 0; k < TABLE_LONGS; k++) {
		g_tables[0][k] = 0xA0000000UL + k * 0x00010001UL;
		g_tables[1][k] = 0xB0000000UL + k * 0x00010001UL;
	}
	vdp2_scrn_rotation_tables_set(TABLES_AT, (const vdp2_scrn_rotation_table_t *)g_tables);
	bool ok = (g_bus_writes == 0);	// nothing written until the sync

	vdp2_scrn_rotation_tables_sync();
	for (uint32_t t = 0; t < 2; t++) {
		const uint32_t table = TABLES_AT + t * TABLE_B_OFFSET;

		for (uint32_t k = 0; k < TABLE_LONGS; k++) {
			if (vram_long(table + 4 * k) != g_tables[t][k]) {
				printf("     table %c longword %u: %08X\n", 'A' + t, (unsigned)k, (unsigned)vram_long(table + 4 * k));
				ok = false;
			}
		}
		ok = vram_untouched(table + 4 * TABLE_LONGS, TABLE_GAP) && ok;
	}
	ok = vram_untouched(TABLES_AT - TABLE_B_OFFSET, TABLE_B_OFFSET) && ok;
	// Each longword as two word writes, the high one first; 96 in all.
	ok = ok && (g_bus_writes == 4 * TABLE_LONGS) && (g_bus_log[0][0] == TABLES_AT) &&
	    (g_bus_log[0][1] == 0xA000) && (g_bus_log[1][0] == TABLES_AT + 2) && (g_bus_log[1][1] == 0x0000);
	ok = ok && !g_bus_outside && regs_only(0, NULL, NULL);
	// The tables are read at each sync: one changed longword goes out at the next.
	g_tables[1][TABLE_LONGS - 1] = 0x12345678;
	vdp2_scrn_rotation_tables_sync();
	ok = ok && (vram_long(TABLES_AT + TABLE_B_OFFSET + 4 * (TABLE_LONGS - 1)) == 0x12345678);
	// None kept: nothing written.
	vdp2_scrn_rotation_tables_set(TABLES_AT, NULL);
	g_bus_writes = 0;
	vdp2_scrn_rotation_tables_sync();
	return ok && (g_bus_writes == 0);
}

static bool coeff_case(void) {
	static const uint32_t coefficients[] = { 0x80FF0000UL, 0x01234567UL, 0x7F000001UL };

	regs_reset();
	vdp2_scrn_coeff_table_write(COEFF_AT, coefficients, 3);

	bool ok = !g_bus_outside && (g_bus_writes == 6) && (g_bus_log[0][0] == COEFF_AT) && (g_bus_log[0][1] == 0x80FF);

	for (uint32_t k = 0; k < 3; k++) {
		ok = ok && (vram_long(COEFF_AT + 4 * k) == coefficients[k]);
	}
	return ok && vram_untouched(COEFF_AT - 2, 2) && vram_untouched(COEFF_AT + 12, 2) && regs_only(0, NULL, NULL);
}

static bool back_case(void) {
	regs_reset();
	regs_put(&__state_vdp2.shadow_regs, REG_BKTAU, 0xFFFF);
	regs_put(&__state_vdp2.shadow_regs, REG_BKTAL, 0x0000);

	const rgb1555_t color = { .raw = BACK_COLOR };

	vdp2_scrn_back_color_address_set(BACK_AT, color);

	// BKTA is the address in words, all 32 bits: 25E3FFFE >> 1 = 12F1FFFF, BKCLMD (bit 15) 0 (ST-058-R2 7.2, p. 176).
	const size_t offsets[] = { REG_BKTAU, REG_BKTAL };
	const uint16_t words[] = { 0x12F1, 0xFFFF };
	const uint8_t *b = &g_vram[BACK_AT - VRAM_BASE];

	return regs_only(2, offsets, words) && (b[0] == (BACK_COLOR >> 8)) && (b[1] == (BACK_COLOR & 0xFF)) &&
	    (g_bus_writes == 1) && !g_bus_outside;
}

static void regs_checks(void) {
	check("REGS", "vdp2_regs_bits_set writes the bits under the mask, nothing else", bits_case());
	check("REGS", "vdp2_regs_bits_set leaves the value's bits outside the mask", bits_outside_mask());
	check("REGS", "vdp2_regs_word_set and _get, the whole word", word_case());
	check("REGS", "vdp2_regs_byte_set at an even offset writes bits 15 to 8", byte_even());
	check("REGS", "vdp2_regs_byte_set at an odd offset writes bits 7 to 0", byte_odd());
	check("REGS", "vdp2_regs_byte_bits_set writes the byte's bits under the mask", byte_bits());
	check("REGS", "vdp2_regs_byte_set at 11FH writes COBB's low byte", byte_last());
	check("REGS", "vdp2_regs_write_now writes the register to the VDP2, the shadow kept", write_now_case());
	check("REGS", "an odd offset to vdp2_regs_word_set asserts", asserts(word_odd, "VDP2_REGS_WORD_OFFSET"));
	check("REGS", "an offset past 11EH to vdp2_regs_word_set asserts", asserts(word_past, "VDP2_REGS_WORD_OFFSET"));
	check("REGS", "an odd offset to vdp2_regs_bits_set asserts", asserts(bits_odd, "VDP2_REGS_WORD_OFFSET"));
	check("REGS", "an offset past 11FH to vdp2_regs_byte_set asserts", asserts(byte_past, "VDP2_REGS_BYTES"));
	check("REGS", "an offset past 11EH to vdp2_regs_write_now asserts", asserts(write_now_past, "VDP2_REGS_WORD_OFFSET"));
	check("RPT", "the rotation parameter tables go where they were set at the sync, A then B 80H after", tables_case());
	check("KTABLE", "the coefficients go at the address, high word first, at a multiple of 2", coeff_case());
	check("BACK", "the back colour at its address, BKTA the address in words", back_case());
}
#endif

#ifdef VDP2_TEST_FIELDS
// A scroll screen's fields from the manual's values and the register-level calls by field and by byte number
// (#613), from REGS_START in every register as the register-level checks. The registers' places and the fields' bits
// are ST-058-R2's, written out here, so a wrong one in vdp2/fields.h shows.
#define REG_BGON		0x020	// 180020H
#define REG_CHCTLA		0x028	// 180028H
#define REG_BMPNB		0x02E	// 18002EH
#define REG_ZMCTL		0x098	// 180098H
#define REG_PRISA		0x0F0	// 1800F0H
#define REG_PRISD		0x0F6	// 1800F6H
#define REG_PRIR		0x0FC	// 1800FCH
#define REG_CCRSA		0x100	// 180100H
#define REG_CCRNA		0x108	// 180108H
#define REG_CCRLB		0x10E	// 18010EH
// A group of the test's own: PRISA's high byte (-8) to PRIR's low one (5), from PRINA's high byte.
#define GROUP_FIRST		(-8)
#define GROUP_LAST		5

static bool field_value(void) {
	regs_reset();
	vdp2_regs_field_set(REG_PLSZ, 0x3, 4, 0x2);
	// (5A5A AND NOT 0030) OR 0020
	return regs_one(REG_PLSZ, 0x5A6A);
}

static bool field_past(void) {
	regs_reset();
	vdp2_regs_field_set(REG_PLSZ, 0x3, 4, 0xFF);
	// FFH's bits past the field's two aren't written: (5A5A AND NOT 0030) OR 0030
	return regs_one(REG_PLSZ, 0x5A7A);
}

static bool field_bits_on(void) {
	regs_reset();
	vdp2_regs_field_bits_set(REG_CLOFEN, 0x7F, 0x0185, 0xFFFF);
	// Bits 2 and 0, the ones of 0185 in the field: bit 8 and bit 7 aren't the field's
	return regs_one(REG_CLOFEN, 0x5A5F);
}

static bool field_bits_off(void) {
	regs_reset();
	vdp2_regs_field_bits_set(REG_CLOFEN, 0x7F, 0x0203, 0);
	// Bits 1 and 0 cleared, bit 9 (set in 5A5A) kept, past the field
	return regs_one(REG_CLOFEN, 0x5A58);
}

static bool number_ends(void) {
	regs_reset();
	bool in = vdp2_regs_number_byte_bits_set(REG_PRINA, GROUP_FIRST, GROUP_LAST, GROUP_FIRST, 0xFF, 0x01);
	in = vdp2_regs_number_byte_bits_set(REG_PRINA, GROUP_FIRST, GROUP_LAST, -1, 0xFF, 0x03) && in;
	in = vdp2_regs_number_byte_bits_set(REG_PRINA, GROUP_FIRST, GROUP_LAST, GROUP_LAST, 0xFF, 0x02) && in;
	// -8 is PRISA's high byte, -1 PRISD's low one and 5 PRIR's low one
	const size_t offsets[] = { REG_PRISA, REG_PRISD, REG_PRIR };
	const uint16_t words[] = { 0x015A, 0x5A03, 0x5A02 };
	return regs_only(3, offsets, words) && in;
}

static bool number_mask(void) {
	regs_reset();
	const bool in = vdp2_regs_number_byte_bits_set(REG_BMPNA, 0, 3, 1, 0xCF, 0xFF);
	// BMPNA's low byte: (5A AND 30) OR (FF AND CF)
	return regs_one(REG_BMPNA, 0x5ADF) && in;
}

static bool number_outside(void) {
	regs_reset();
	const bool after = vdp2_regs_number_byte_bits_set(REG_PRINA, GROUP_FIRST, GROUP_LAST, GROUP_LAST + 1, 0xFF, 0);
	const bool before = vdp2_regs_number_byte_bits_set(REG_PRINA, GROUP_FIRST, GROUP_LAST, GROUP_FIRST - 1, 0xFF, 0);
	return regs_only(0, NULL, NULL) && !after && !before;
}

static void number_odd(void) {
	regs_reset();
	vdp2_regs_number_byte_bits_set(REG_PRINA + 1, GROUP_FIRST, GROUP_LAST, 0, 0xFF, 0);
}
static void field_shift_past(void) { regs_reset(); vdp2_regs_field_set(REG_PLSZ, 0x1, 16, 1); }
static void char_sprite(void) { regs_reset(); vdp2_scrn_char_control_set(VDP2_SCRN_SPRITE, 0); }

// The control byte has NBG0's layout, CHCTLA's low byte (ST-058-R2 4.5, Character Control Register, p. 60): color
// count bits 6 to 4, bit map size 3 and 2, bit map 1, character size 0. Each screen gets the bits it has.
static bool char_control(vdp2_scrn_t scrn, uint32_t control, size_t offset, uint16_t word) {
	regs_reset();
	vdp2_scrn_char_control_set(scrn, control);
	return regs_one(offset, word);
}

// Maps, pattern name control, bit maps and the rotation banks from addresses (#614), from REGS_START. The registers'
// places are ST-058-R2's (16.1): PNCN0 180030H to PNCR 180038H, MPOFN 18003CH, MPOFR 18003EH, MPABN0 180040H,
// MPABRA 180050H, MPABRB 180060H.
#define REG_PNCN0		0x030
#define REG_PNCN1		0x032
#define REG_PNCN2		0x034
#define REG_PNCN3		0x036
#define REG_PNCR		0x038
#define REG_MPOFN		0x03C
#define REG_MPOFR		0x03E
#define REG_MPABN0		0x040
#define REG_MPCDN0		0x042
#define REG_MPABN1		0x044
#define REG_MPCDN1		0x046
#define REG_MPABRA		0x050
#define REG_MPABRB		0x060
#define VRAM_CPU		0x25E00000UL	// VRAM's address for the CPU (ST-058-R2 2.1)
#define CRAM_CPU		0x25F00000UL	// color RAM's
#define ROTATION_PLANES		16
#define ROTATION_REGS		8

// NBG0 with 2000H-byte pages (one-word names, PNCN0 bit 15; 1 by 1 cells, CHCTLA bit 0 clear; Table 4.8, p. 84):
// a plane is its place over 2000H, plane B in MPABN0's high byte, the map offset plane A's page over 64. A's page is
// 1, so the offset is 0 where the CPU's address would give 4 (25E00000H over 2000H is 12F00H); MPOFN's bit 3 (set in
// 5A5A) is kept.
static bool map_nbg0(void) {
	regs_reset();
	regs_put(&__state_vdp2.shadow_regs, REG_PNCN0, 0x8000);
	regs_put(&__state_vdp2.shadow_regs, REG_CHCTLA, 0x5A00);
	const vdp2_vram_t planes[4] = { VRAM_CPU + 0x2000, VRAM_CPU + 0x4000, VRAM_CPU + 0x7E000, VRAM_CPU };
	vdp2_scrn_map_planes_set(VDP2_SCRN_NBG0, planes);
	const size_t offsets[] = { REG_PNCN0, REG_CHCTLA, REG_MPABN0, REG_MPCDN0, REG_MPOFN };
	const uint16_t words[] = { 0x8000, 0x5A00, 0x0201, 0x003F, 0x5A58 };
	return regs_only(5, offsets, words);
}

// NBG1 with 800H-byte pages (one-word names, 2 by 2 cells: CHCTLA bit 8): plane A at 70000H is page E0H, plane 20H
// and map offset 3 (MPOFN bits 6 to 4); B, C and D are pages 1, 2 and FFH (plane 3FH).
static bool map_nbg1(void) {
	regs_reset();
	regs_put(&__state_vdp2.shadow_regs, REG_PNCN1, 0x8000);
	regs_put(&__state_vdp2.shadow_regs, REG_CHCTLA, 0x5B5A);
	const vdp2_vram_t planes[4] = { VRAM_CPU + 0x70000, 0x800, VRAM_CPU + 0x1000, 0x7F800 };
	vdp2_scrn_map_planes_set(VDP2_SCRN_NBG1, planes);
	const size_t offsets[] = { REG_PNCN1, REG_CHCTLA, REG_MPABN1, REG_MPCDN1, REG_MPOFN };
	const uint16_t words[] = { 0x8000, 0x5B5A, 0x0120, 0x3F02, 0x5A3A };
	return regs_only(5, offsets, words);
}

// Rotation parameter B's 16 planes with 4000H-byte pages (two-word names: PNCR bit 15 clear in 5A5A; 1 by 1 cells:
// CHCTLB bit 8 clear): planes 10H to 1FH from 40000H on, two to a register from MPABRB, B's map offset (MPOFR bits
// 6 to 4) 0.
static bool map_rotation_b(void) {
	regs_reset();
	vdp2_vram_t planes[ROTATION_PLANES];
	for (uint32_t k = 0; k < ROTATION_PLANES; k++) {
		planes[k] = VRAM_CPU + 0x40000 + k * 0x4000;
	}
	vdp2_scrn_map_planes_set(VDP2_SCRN_RBG0_PB, planes);
	size_t offsets[ROTATION_REGS + 1];
	uint16_t words[ROTATION_REGS + 1];
	for (uint32_t r = 0; r < ROTATION_REGS; r++) {
		offsets[r] = REG_MPABRB + 2 * r;
		words[r] = (uint16_t)(((0x11 + 2 * r) << 8) | (0x10 + 2 * r));
	}
	offsets[ROTATION_REGS] = REG_MPOFR;
	words[ROTATION_REGS] = 0x5A0A;
	return regs_only(ROTATION_REGS + 1, offsets, words);
}

// Rotation parameter A's 16 planes in units of 800H with 800H-byte pages (PNCR bit 15 and CHCTLB bit 8 set): a unit
// is a page; C1H is plane 1 with map offset 3 (MPOFR bits 2 to 0), FFH plane 3FH (six bits).
static bool map_units_a(void) {
	regs_reset();
	regs_put(&__state_vdp2.shadow_regs, REG_PNCR, 0x8000);
	regs_put(&__state_vdp2.shadow_regs, REG_CHCTLB, 0x5B5A);
	uint8_t units[ROTATION_PLANES] = { 0xC1, 0xFF };
	for (uint32_t k = 2; k < ROTATION_PLANES; k++) {
		units[k] = (uint8_t)k;
	}
	vdp2_scrn_map_units_set(VDP2_SCRN_RBG0_PA, units);
	const size_t offsets[] = { REG_PNCR, REG_CHCTLB, REG_MPABRA, REG_MPABRA + 2, REG_MPABRA + 4, REG_MPABRA + 6,
	    REG_MPABRA + 8, REG_MPABRA + 10, REG_MPABRA + 12, REG_MPABRA + 14, REG_MPOFR };
	const uint16_t words[] = { 0x8000, 0x5B5A, 0x3F01, 0x0302, 0x0504, 0x0706, 0x0908, 0x0B0A, 0x0D0C, 0x0F0E,
	    0x5A5B };
	return regs_only(11, offsets, words);
}

// Rotation parameter B's 16 planes in units of 800H with 4000H-byte pages (PNCR bit 15 and CHCTLB bit 8 clear in
// 5A5A): unit 8k is at 4000H times k, page k, plane k; the map offset (MPOFR bits 6 to 4) 0.
static bool map_units_b(void) {
	regs_reset();
	uint8_t units[ROTATION_PLANES];
	for (uint32_t k = 0; k < ROTATION_PLANES; k++) {
		units[k] = (uint8_t)(8 * k);
	}
	vdp2_scrn_map_units_set(VDP2_SCRN_RBG0_PB, units);
	size_t offsets[ROTATION_REGS + 1];
	uint16_t words[ROTATION_REGS + 1];
	for (uint32_t r = 0; r < ROTATION_REGS; r++) {
		offsets[r] = REG_MPABRB + 2 * r;
		words[r] = (uint16_t)(((2 * r + 1) << 8) | (2 * r));
	}
	offsets[ROTATION_REGS] = REG_MPOFR;
	words[ROTATION_REGS] = 0x5A0A;
	return regs_only(ROTATION_REGS + 1, offsets, words);
}

// The pattern name control register (Pattern Name Control Register, p. 76-77; Figure 4.10, p. 71-73).
static bool pnc_case(vdp2_scrn_t scrn, size_t chctl, uint16_t chctl_word, uint16_t ramctl, uint16_t control,
    vdp2_vram_t cells, vdp2_cram_t colors, size_t pnc, uint16_t word) {
	regs_reset();
	regs_put(&__state_vdp2.shadow_regs, chctl, chctl_word);
	regs_put(&__state_vdp2.shadow_regs, REG_RAMCTL, ramctl);
	vdp2_scrn_pnc_set(scrn, control, cells, colors);
	const size_t offsets[] = { chctl, REG_RAMCTL, pnc };
	const uint16_t words[] = { chctl_word, ramctl, word };
	return regs_only(3, offsets, words);
}

// The bit map's fields (4.5, p. 60-63): NBG1's 13 to 9 cleared from 00H, its character size (bit 8, set) kept;
// RBG0's 14 to 12, 10 and 9 set from FFH, bit 11 (no one's, set in 5A5A) and bit 8 (clear) kept.
static bool bitmap_nbg1(void) {
	regs_reset();
	regs_put(&__state_vdp2.shadow_regs, REG_CHCTLA, 0x5B5A);
	vdp2_scrn_bitmap_control_set(VDP2_SCRN_NBG1, 0x00);
	return regs_one(REG_CHCTLA, 0x415A);
}

static bool bitmap_rbg0(void) {
	regs_reset();
	vdp2_scrn_bitmap_control_set(VDP2_SCRN_RBG0, 0xFF);
	return regs_one(REG_CHCTLB, 0x7E5A);
}

// A bit map's map offset, its place over 20000H (Bit Map Pattern, p. 95): 60000H is 3 in NBG1's bits 6 to 4 of
// MPOFN, 40000H 2 in rotation parameter B's of MPOFR, 20000H 1 in A's.
static bool bitmap_offsets(void) {
	regs_reset();
	vdp2_scrn_bitmap_map_offset_set(VDP2_SCRN_NBG1, VRAM_CPU + 0x60000);
	vdp2_scrn_bitmap_map_offset_set(VDP2_SCRN_RBG0_PB, VRAM_CPU + 0x40000);
	const size_t offsets[] = { REG_MPOFN, REG_MPOFR };
	const uint16_t words[] = { 0x5A3A, 0x5A2A };
	const bool nbg1_pb = regs_only(2, offsets, words);
	regs_reset();
	vdp2_scrn_bitmap_map_offset_set(VDP2_SCRN_RBG0, 0x20000);
	return nbg1_pb && regs_one(REG_MPOFR, 0x5A59);
}

static void bitmap_nbg2(void) { regs_reset(); vdp2_scrn_bitmap_control_set(VDP2_SCRN_NBG2, 0); }

// RAMCTL's rotation data bank selects (p. 45, p. 167): 5A5A's low byte gives A0 and A1 the pattern names (10B) and
// B0 and B1 the coefficients (01B). Bank B1 (60000H) gets the pattern names: kept, A0 and A1 keep theirs (9AH);
// moved, theirs go to 0 first (90H). The high byte stays.
static bool bank_case(vdp2_scrn_bank_policy_t policy, uint16_t word) {
	regs_reset();
	vdp2_scrn_rotation_bank_set(VRAM_CPU + 0x60000, VDP2_VRAM_USAGE_TYPE_PND, policy);
	return regs_one(REG_RAMCTL, word);
}

// vdp2_scrn_pnd_set's pattern name control against ST-058-R2's Figure 4.10 (1) to (8), p. 71-73, the copy in
// figure_4_10.h that vdp2_fields' host.c checks vdp2_fields_pnc_supplement with (#671): every character number, its
// low 7 bits as the palette number, each cell size, supplement mode, 16 or 256 colors, color RAM mode 1 (REGS_START's
// RAMCTL). Bit 15 is one-word names, 14 the supplement mode (p. 76), 9 and 8 (SPR, SCC) stay as they were; of the
// supplement, bits 7 to 0, only those the VDP2 reads in the form are compared.
#define PNC_1WORD		0x8000
#define PNC_CNSM		0x4000
#define PNC_CONTROL		0xFF00
#define PNC_KEPT		0x0300
static uint32_t supplement_mismatches(void) {
	uint32_t bad = 0;
	regs_reset();
	for (uint32_t f = 0; f < FIGURE_4_10_FORMS; f++) {
		const figure_4_10_form_t *form = &FIGURE_4_10[f];
		const uint32_t read = figure_4_10_read(form);
		for (uint32_t chr = 0; chr < 0x8000; chr++) {
			vdp2_scrn_cell_format_t format = {
				.scroll_screen = VDP2_SCRN_NBG0,
				.ccc = form->sixteen_colors ? VDP2_SCRN_CCC_PALETTE_16 : VDP2_SCRN_CCC_PALETTE_256,
				.char_size = form->two_by_two ? VDP2_SCRN_CHAR_SIZE_2X2 : VDP2_SCRN_CHAR_SIZE_1X1,
				.pnd_size = 1,
				.aux_mode = form->mode1 ? VDP2_SCRN_AUX_MODE_1 : VDP2_SCRN_AUX_MODE_0,
				.cpd_base = VRAM_CPU + (chr << 5),
				.palette_base = CRAM_CPU + ((chr & 0x7F) << 5),
			};
			vdp2_scrn_pnd_set(&format);
			const uint16_t pnc = __state_vdp2.shadow_regs.pncn0;
			const uint32_t want = PNC_1WORD | (form->mode1 ? PNC_CNSM : 0) | (REGS_START & PNC_KEPT) |
			    figure_4_10_supplement(form, chr, chr & 0x7F);
			if ((pnc & (PNC_CONTROL | read)) != want) {
				if (bad < 4) {
					printf("     %s, character %04lX: PNCN0 %04X where the figure gives %04lX under %04lX\n",
					    form->name, (unsigned long)chr, pnc, (unsigned long)want,
					    (unsigned long)(PNC_CONTROL | read));
				}
				bad++;
			}
		}
	}
	return bad;
}

// vdp2_fields_char_control_get gives back what vdp2_fields_char_control put, for every byte and screen, the
// screen's bits only: NBG0 7FH, NBG1 3FH, NBG2 and NBG3 11H (one bit of the color count, the character size), RBG0
// 77H (ST-058-R2 4.5, p. 60-63).
static bool char_control_round_trip(void) {
	const uint32_t bits[5] = { 0x7F, 0x3F, 0x11, 0x11, 0x77 };
	for (uint32_t screen = 0; screen < 5; screen++) {
		for (uint32_t control = 0; control < 0x100; control++) {
			uint16_t field;
			const uint16_t chctl = vdp2_fields_char_control(screen, control, &field);
			if (vdp2_fields_char_control_get(screen, chctl) != (control & bits[screen])) {
				return false;
			}
		}
	}
	return true;
}

static void maps_checks(void) {
	check("FIELDS", "vdp2_scrn_map_planes_set, NBG0: planes and map offset from the places in VRAM", map_nbg0());
	check("FIELDS", "vdp2_scrn_map_planes_set, NBG1: 800H-byte pages, map offset from plane A", map_nbg1());
	check("FIELDS", "vdp2_scrn_map_planes_set, rotation parameter B: 16 planes, 4000H-byte pages", map_rotation_b());
	check("FIELDS", "vdp2_scrn_map_units_set, rotation parameter A: units of 800H, six bits a plane", map_units_a());
	check("FIELDS", "vdp2_scrn_map_units_set, rotation parameter B: units of 800H in 4000H-byte pages", map_units_b());
	// NBG0, 16 colors (CHCTLA 5A00), 1 by 1, mode 0, color RAM mode 1 (2 bytes): control BFFFH keeps 15, 9 and 8;
	// cells at 7FC00H are character 3FE0H, bits 14 to 10 0FH; colors at E00H are palette 70H, bits 6 to 4 7
	check("FIELDS", "vdp2_scrn_pnc_set, NBG0: 16 colors, mode 0",
	    pnc_case(VDP2_SCRN_NBG0, REG_CHCTLA, 0x5A00, 0x5A5A, 0xBFFF, VRAM_CPU + 0x7FC00, CRAM_CPU + 0xE00,
	    REG_PNCN0, 0x83EF));
	// NBG1, 16 colors (CHCTLA 4A5A: bits 13 and 12 clear), 1 by 1, mode 1: character bits 14 to 12 (3) in 4 to 2
	check("FIELDS", "vdp2_scrn_pnc_set, NBG1: 16 colors, mode 1, 1 by 1",
	    pnc_case(VDP2_SCRN_NBG1, REG_CHCTLA, 0x4A5A, 0x5A5A, 0xC000, VRAM_CPU + 0x7FC00, CRAM_CPU + 0xE00,
	    REG_PNCN1, 0xC0EC));
	// NBG3, 16 colors and 2 by 2 (CHCTLB 5A5A: bit 5 clear, bit 4 set), color RAM mode 2 (4 bytes): character 3FFFH
	// gives 0FH; colors at FC0H are palette 3FH over 40H, bits 6 to 4 3 (over 20H they would be 7)
	check("FIELDS", "vdp2_scrn_pnc_set, NBG3: 16 colors, 2 by 2, 4-byte colors",
	    pnc_case(VDP2_SCRN_NBG3, REG_CHCTLB, 0x5A5A, 0x2000, 0x8000, 0x7FFE0, CRAM_CPU + 0xFC0, REG_PNCN3, 0x806F));
	// RBG0, 256 colors and 2 by 2 (CHCTLB 1B5A), mode 1: no palette bits
	check("FIELDS", "vdp2_scrn_pnc_set, RBG0: 256 colors, no supplementary palette",
	    pnc_case(VDP2_SCRN_RBG0, REG_CHCTLB, 0x1B5A, 0x2000, 0xC000, 0x7FFE0, CRAM_CPU + 0xFC0, REG_PNCR, 0xC00F));
	// NBG2, two-word names: the supplement isn't read, 0
	check("FIELDS", "vdp2_scrn_pnc_set, NBG2: two-word names, no supplement",
	    pnc_case(VDP2_SCRN_NBG2, REG_CHCTLB, 0x5A5A, 0x5A5A, 0x7FFF, 0x7FFE0, CRAM_CPU + 0xFC0, REG_PNCN2, 0x4300));
	check("FIELDS", "vdp2_scrn_bitmap_control_set, NBG1: bits 13 to 9, the character size kept", bitmap_nbg1());
	check("FIELDS", "vdp2_scrn_bitmap_control_set, RBG0: bits 14 to 12, 10 and 9", bitmap_rbg0());
	check("FIELDS", "vdp2_scrn_bitmap_control_set asserts on a screen without bit maps",
	    asserts(bitmap_nbg2, "NBG0, NBG1 and RBG0 have bit maps"));
	check("FIELDS", "vdp2_scrn_bitmap_map_offset_set: the place over 20000H in the screen's field", bitmap_offsets());
	check("FIELDS", "vdp2_scrn_rotation_bank_set, kept: the other banks keep the use",
	    bank_case(VDP2_SCRN_BANK_KEEP, 0x5A9A));
	check("FIELDS", "vdp2_scrn_rotation_bank_set, moved: the use leaves the other banks",
	    bank_case(VDP2_SCRN_BANK_MOVE, 0x5A90));
	const uint32_t mismatches = supplement_mismatches();
	if (mismatches != 0) {
		printf("     %u of 262144 pattern name controls differ from Figure 4.10's\n", (unsigned)mismatches);
	}
	check("FIELDS", "vdp2_scrn_pnd_set's supplement is Figure 4.10's", mismatches == 0);
	check("FIELDS", "vdp2_fields_char_control_get reads back vdp2_fields_char_control", char_control_round_trip());

	// The fields' places: VRAM's 512 KB (3.1), the smallest page 800H (Table 4.8, p. 84), a bit map's boundary 20000H
	// (p. 95), a character number's unit 20H (Table 4.2, p. 53), a palette number's 16 colors of 2 or 4 bytes (p. 74,
	// Figure 3.10), PNC's CNSM bit 14, SPR and SCC 9 and 8, the supplement 7 to 0 (p. 76).
	const struct { const char *name; uint32_t got, manual; } places[] = {
		{ "VRAM", VDP2_FIELDS_VRAM_MASK + 1, 0x80000 },
		{ "the map unit", 1U << VDP2_FIELDS_MAP_UNIT_SHIFT, 0x800 },
		{ "the bit map boundary", 1U << VDP2_FIELDS_BITMAP_OFFSET_SHIFT, 0x20000 },
		{ "the character unit", 1U << VDP2_FIELDS_CHAR_UNIT_SHIFT, 0x20 },
		{ "a palette of 2-byte colors", 1U << VDP2_FIELDS_PALETTE_SHIFT, 16 * 2 },
		{ "a palette of 4-byte colors", 1U << VDP2_FIELDS_PALETTE_4BYTE_SHIFT, 16 * 4 },
		{ "PNC's control bits", VDP2_FIELDS_PNC_CONTROL, 0xC300 },
		{ "PNC's supplement", VDP2_FIELDS_PNC_SUPPLEMENT, 0x00FF },
	};
	bool right = true;
	for (size_t i = 0; i < sizeof places / sizeof places[0]; i++) {
		if (places[i].got != places[i].manual) {
			printf("     %s: %X where ST-058-R2 gives %X\n", places[i].name, (unsigned)places[i].got,
			    (unsigned)places[i].manual);
			right = false;
		}
	}
	check("FIELDS", "vdp2/fields.h's sizes and fields of #614 are ST-058-R2's", right);
}

// -- #615: the reduction step, the rotation parameter tables, RPTA, the coefficient table and a perspective table --

#define REG_KTCTL		0x0B4	// 1800B4H
#define REG_KTAOF		0x0B6	// 1800B6H
#define REG_RPTAU		0x0BC	// 1800BCH
#define REG_RPTAL		0x0BE	// 1800BEH
#define TABLE_FILL		0xA5A5A5A5UL

// 2^32 / scale, cut toward zero, the nearest that fits past 32 signed bits (ST-058-R2 5.2, p. 120-121): 1.5 gives
// 0000.AAAA, -100.25 FFFF.FD73, 1.0 1.0, 2.0 0.5, 3 units 55555555H; 0, 1 and 2 units 7FFFFFFFH; -2 units
// 80000000H, which fits, and -1 unit 80000000H, the nearest.
static bool reduction_steps(void) {
	const struct { int32_t scale; uint32_t step; } cases[] = {
		{ 0x00018000, 0x0000AAAA }, { -0x00644000, 0xFFFFFD73 }, { 0x00010000, 0x00010000 },
		{ 0x00020000, 0x00008000 }, { 3, 0x55555555 }, { 0, 0x7FFFFFFF }, { 1, 0x7FFFFFFF }, { 2, 0x7FFFFFFF },
		{ -2, 0x80000000 }, { -1, 0x80000000 },
	};
	bool right = true;
	for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
		const uint32_t got = (uint32_t)vdp2_fields_reduction_step(cases[i].scale);
		if (got != cases[i].step) {
			printf("     scale %08X: %08X where 2^32 / scale gives %08X\n", (unsigned)cases[i].scale, (unsigned)got,
			    (unsigned)cases[i].step);
			right = false;
		}
	}
	return right;
}

static bool table_equal(const uint32_t *got, const uint32_t *want) {
	bool right = true;
	for (uint32_t k = 0; k < VDP2_FIELDS_RPT_LONGS; k++) {
		if (got[k] != want[k]) {
			printf("     longword %u: %08X where the rule gives %08X\n", (unsigned)k, (unsigned)got[k],
			    (unsigned)want[k]);
			right = false;
		}
	}
	return right;
}

// The table's bytes 00H to 5FH, as VRAM holds them, give longword k (4k << 24) | (4k + 1 << 16) | ...: the high
// byte first (Figure 6.3, p. 155).
static bool table_read(void) {
	uint8_t bytes[VDP2_FIELDS_RPT_LONGS * 4];
	uint32_t want[VDP2_FIELDS_RPT_LONGS];
	vdp2_scrn_rotation_table_t got;
	for (uint32_t b = 0; b < sizeof bytes; b++) {
		bytes[b] = (uint8_t)b;
	}
	for (uint32_t k = 0; k < VDP2_FIELDS_RPT_LONGS; k++) {
		want[k] = ((4 * k) << 24) | ((4 * k + 1) << 16) | ((4 * k + 2) << 8) | (4 * k + 3);
	}
	vdp2_scrn_rotation_table_read(got, bytes);
	return table_equal(got, want);
}

// 320 by 224 at the distance 123H and a half: dYst, dX, A, E, kx and ky 1.0; Px:Py and Cx:Cy 00A0:0070; Pz and
// Cz 0123:0000 (whole dots); 0 in the rest up to KAst, and KAst, dKAst and dKAx as they were.
static bool table_init(void) {
	vdp2_scrn_rotation_table_t got;
	uint32_t want[VDP2_FIELDS_RPT_LONGS];
	for (uint32_t k = 0; k < VDP2_FIELDS_RPT_LONGS; k++) {
		got[k] = TABLE_FILL;
		want[k] = (k < VDP2_FIELDS_RPT_KAST) ? 0 : TABLE_FILL;
	}
	want[VDP2_FIELDS_RPT_DYST] = want[VDP2_FIELDS_RPT_DX] = want[VDP2_FIELDS_RPT_A] = 0x00010000;
	want[VDP2_FIELDS_RPT_E] = want[VDP2_FIELDS_RPT_KX] = want[VDP2_FIELDS_RPT_KY] = 0x00010000;
	want[VDP2_FIELDS_RPT_PX_PY] = want[VDP2_FIELDS_RPT_CX_CY] = 0x00A00070;
	want[VDP2_FIELDS_RPT_PZ] = want[VDP2_FIELDS_RPT_CZ] = 0x01230000;
	vdp2_scrn_rotation_table_init(got, 320, 224, 0x01238000);
	return table_equal(got, want) && (vdp2_fields_rpt_pair(0x12345, 0xABCDE) == 0x2345BCDE);
}

// Table A at 25E7FF00H: its place 7FF00H is word 3FF80H, RPTAU's bits 2 to 0 3 and RPTAL's 15 to 1 FF80H; the other
// bits of 5A5A stay (5A5B and FF80: 5A5A's bit 0 is 0). At 25E7FF02H, word 3FF81H, RPTAL's bit 0 isn't RPTA's: FF80
// again.
static bool table_address(void) {
	const size_t offsets[2] = { REG_RPTAU, REG_RPTAL };
	const uint16_t words[2] = { 0x5A5B, 0xFF80 };
	regs_reset();
	vdp2_scrn_rotation_table_address_set(VRAM_CPU + 0x7FF00);
	const bool aligned = regs_only(2, offsets, words);
	regs_reset();
	vdp2_scrn_rotation_table_address_set(VRAM_CPU + 0x7FF02);
	return aligned && regs_only(2, offsets, words);
}

// #672: RPTA's bits after vdp2_scrn_rotation_rp_table_set for a table at a place in VRAM, RPTAU's bits 2 to 0 and
// RPTAL's 15 to 1, the word address's bits 18 to 16 and 15 to 1 (ST-058-R2 6.3, p. 158-159; Figure 6.4, p. 156); the
// registers' other bits and every other register as they were. Only RPTA's bits are compared: what the call does
// with the bits the VDP2 doesn't read isn't the rule.
static bool rp_table_case(uint32_t place, uint16_t rptau, uint16_t rptal) {
	vdp2_scrn_rotation_params_t params;
	memset(&params, 0, sizeof params);
	params.rp_table_base = (vdp2_vram_t)(VRAM_CPU + place);
	regs_reset();
	vdp2_scrn_rotation_rp_table_set(&params);
	const uint16_t got_u = (uint16_t)(read_reg(&__state_vdp2.shadow_regs, REG_RPTAU) & VDP2_FIELDS_RPTAU_MASK);
	const uint16_t got_l = (uint16_t)(read_reg(&__state_vdp2.shadow_regs, REG_RPTAL) & VDP2_FIELDS_RPTAL_MASK);
	if ((got_u != rptau) || (got_l != rptal)) {
		printf("     table at %05lXH: RPTAU %X RPTAL %04X where the manual gives %X and %04X\n", (unsigned long)place,
		    (unsigned)got_u, (unsigned)got_l, (unsigned)rptau, (unsigned)rptal);
		return false;
	}
	regs_put(&__state_vdp2.shadow_regs, REG_RPTAU, REGS_START);
	regs_put(&__state_vdp2.shadow_regs, REG_RPTAL, REGS_START);
	return regs_only(0, NULL, NULL);
}

// The issue's two places: 7FF00H is word 3FF80H (RPTAU 3, RPTAL FF80H), 10000H word 8000H (RPTAU 0, RPTAL 8000H);
// 260H, Figure 6.4's parameter A, is word 130H.
static bool rp_table_places(void) {
	return rp_table_case(0x7FF00, 0x3, 0xFF80) && rp_table_case(0x10000, 0x0, 0x8000) &&
	    rp_table_case(0x00260, 0x0, 0x0130);
}

// The rows 1 to 6 units into A to F; the center 00A0:0070, so Mx = 50.0 - 160.0 = FFB0.0000 and My = 1.0 - 112.0 =
// FF91.0000 (p. 147); a center at -1 (FFFF) moves the translation by 1.0. The rest of the table stays.
static bool matrix_set(void) {
	const fix16_t rows[2][3] = { { 1, 2, 3 }, { 4, 5, 6 } };
	vdp2_scrn_rotation_table_t got;
	uint32_t want[VDP2_FIELDS_RPT_LONGS];
	for (uint32_t k = 0; k < VDP2_FIELDS_RPT_LONGS; k++) {
		got[k] = want[k] = TABLE_FILL;
	}
	got[VDP2_FIELDS_RPT_CX_CY] = want[VDP2_FIELDS_RPT_CX_CY] = 0x00A00070;
	want[VDP2_FIELDS_RPT_A] = 1;
	want[VDP2_FIELDS_RPT_B] = 2;
	want[VDP2_FIELDS_RPT_C] = 3;
	want[VDP2_FIELDS_RPT_D] = 4;
	want[VDP2_FIELDS_RPT_E] = 5;
	want[VDP2_FIELDS_RPT_F] = 6;
	want[VDP2_FIELDS_RPT_MX] = 0xFFB00000;
	want[VDP2_FIELDS_RPT_MY] = 0xFF910000;
	vdp2_scrn_rotation_matrix_set(got, rows, 0x00500000, 0x00010000);
	const bool centered = table_equal(got, want);
	got[VDP2_FIELDS_RPT_CX_CY] = 0xFFFF0000;
	vdp2_scrn_rotation_matrix_set(got, rows, 0x00500000, 0x00010000);
	return centered && (got[VDP2_FIELDS_RPT_MX] == 0x00510000) && (got[VDP2_FIELDS_RPT_MY] == 0x00010000);
}

// The same rows and translation from a center kept apart, 0100:0080, its x and y apart so that one can't stand for the
// other (#825): Mx = 50H - 100H = FF50.0000 and My = 1H - 80H = FF81.0000, whatever the table's Cx and Cy (00A0:0070,
// then FFFF:0000) hold; a kept center at -1, 2 (FFFF:0002) gives 51.0000 and FFFF.0000. The rest of the table stays.
static bool matrix_center_set(void) {
	const fix16_t rows[2][3] = { { 1, 2, 3 }, { 4, 5, 6 } };
	vdp2_scrn_rotation_table_t got;
	uint32_t want[VDP2_FIELDS_RPT_LONGS];
	for (uint32_t k = 0; k < VDP2_FIELDS_RPT_LONGS; k++) {
		got[k] = want[k] = TABLE_FILL;
	}
	got[VDP2_FIELDS_RPT_CX_CY] = want[VDP2_FIELDS_RPT_CX_CY] = 0x00A00070;
	want[VDP2_FIELDS_RPT_A] = 1;
	want[VDP2_FIELDS_RPT_B] = 2;
	want[VDP2_FIELDS_RPT_C] = 3;
	want[VDP2_FIELDS_RPT_D] = 4;
	want[VDP2_FIELDS_RPT_E] = 5;
	want[VDP2_FIELDS_RPT_F] = 6;
	want[VDP2_FIELDS_RPT_MX] = 0xFF500000;
	want[VDP2_FIELDS_RPT_MY] = 0xFF810000;
	vdp2_scrn_rotation_matrix_center_set(got, rows, 0x00500000, 0x00010000, 0x01000080);
	const bool kept = table_equal(got, want);
	got[VDP2_FIELDS_RPT_CX_CY] = 0xFFFF0000;
	vdp2_scrn_rotation_matrix_center_set(got, rows, 0x00500000, 0x00010000, 0x01000080);
	const bool table_unread = (got[VDP2_FIELDS_RPT_MX] == 0xFF500000) && (got[VDP2_FIELDS_RPT_MY] == 0xFF810000);
	vdp2_scrn_rotation_matrix_center_set(got, rows, 0x00500000, 0x00010000, 0xFFFF0002);
	return kept && table_unread && (got[VDP2_FIELDS_RPT_MX] == 0x00510000) && (got[VDP2_FIELDS_RPT_MY] == 0xFFFF0000);
}

// Rotation parameter A, two-word coefficients (control 01H) at 25E40000H: number 10000H, KTAOF's bits 2 to 0 1, KTCTL's
// bits 4 to 0 01H, KAst 0. B, control 3FH (one word, bit 5 no one's) at 25E7FFFEH: number 3FFFFH, KTAOF's bits 10 to
// 8 3, KTCTL's bits 12 to 8 1FH, KAst FFFF0000H (p. 168-169).
static bool coeff_set(void) {
	const size_t offsets[2] = { REG_KTCTL, REG_KTAOF };
	const uint16_t a_words[2] = { 0x5A41, 0x5A59 };
	const uint16_t b_words[2] = { 0x5F5A, 0x5B5A };
	regs_reset();
	const uint32_t a_kast = vdp2_scrn_rotation_coeff_set(VDP2_SCRN_RBG0_PA, VRAM_CPU + 0x40000, 0x01);
	const bool a = regs_only(2, offsets, a_words) && (a_kast == 0);
	regs_reset();
	const uint32_t b_kast = vdp2_scrn_rotation_coeff_set(VDP2_SCRN_RBG0_PB, VRAM_CPU + 0x7FFFE, 0x3F);
	return a && regs_only(2, offsets, b_words) && (b_kast == 0xFFFF0000);
}

// A perspective table centered on 16384, as slMakeKtable's: n = 1 transparent with all seven line color bits
// (FF000000H), n = 2 64.0 with line 126 (7E400000H), n = 3 42.6667 rounded up to 2AAAABH (7E2AAAABH), n = 9 14.2222
// (0E38E4H) with line 127 - 15 / 8 = 126, the last before 125 (7E0E38E4H), n = 16383 with line 0 (0 and 128 / 16383 =
// 200H, 0.0078127 to the nearest: 00000200H).
static bool perspective_values(void) {
	const struct { uint32_t number; uint32_t value; } cases[] = {
		{ 16385, 0xFF000000 }, { 0, 0xFF000000 }, { 16386, 0x7E400000 }, { 16387, 0x7E2AAAAB }, { 16393, 0x7E0E38E4 },
		{ 32767, 0x00000200 },
	};
	bool right = true;
	for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
		const uint32_t got = vdp2_fields_coeff_perspective(cases[i].number, 16384);
		if (got != cases[i].value) {
			printf("     coefficient %u: %08X where the rule gives %08X\n", (unsigned)cases[i].number, (unsigned)got,
			    (unsigned)cases[i].value);
			right = false;
		}
	}
	return right;
}

// The largest error of the table's coefficients against the exact 128 / n, n = 2 to 16383, in units of 1/65536:
// |v n - 2^23| / n. Rounded to the nearest it is at most half a unit; how many are a unit above rounded down is
// what SGL's rounding down changes (libsgl/scroll.c's exception).
static bool perspective_error(void) {
	double largest = 0.0;
	uint32_t above_floor = 0;
	bool half = true;
	for (int32_t n = 2; n < 16384; n++) {
		const uint32_t v = vdp2_fields_coeff_perspective((uint32_t)(n + 16384), 16384) & VDP2_FIELDS_COEFF_VALUE_MASK;
		const int64_t off = (int64_t)v * n - 0x800000;
		const int64_t size = (off < 0) ? -off : off;
		if (2 * size > n) {
			half = false;
		}
		if ((double)size / n > largest) {
			largest = (double)size / n;
		}
		above_floor += (v != (uint32_t)(0x800000 / n));
	}
	printf("     the largest error against 128 / n is %.6f of 1/65536; %u of the 16382 are above 800000H / n rounded "
	    "down\n", largest, (unsigned)above_floor);
	return half;
}

static void rotation_checks(void) {
	check("FIELDS", "vdp2_fields_reduction_step: 2^32 / scale, cut toward zero, the nearest that fits", reduction_steps());
	check("FIELDS", "vdp2_scrn_rotation_table_read: each longword's high byte first", table_read());
	check("FIELDS", "vdp2_scrn_rotation_table_init: the plane as it is, centered, KAst to dKAx kept", table_init());
	check("FIELDS", "vdp2_scrn_rotation_table_address_set: the place in words, RPTAU bits 2-0, RPTAL 15-1",
	    table_address());
	check("FIELDS", "vdp2_scrn_rotation_rp_table_set: RPTA from the word address, tables at 7FF00H, 10000H and 260H",
	    rp_table_places());
	check("FIELDS", "vdp2_scrn_rotation_matrix_set: A to F, Mx and My the translation less the center", matrix_set());
	check("FIELDS", "vdp2_scrn_rotation_matrix_center_set: A to F, Mx and My the translation less the kept center",
	    matrix_center_set());
	check("FIELDS", "vdp2_scrn_rotation_coeff_set: KTCTL's and KTAOF's fields for A and B, KAst", coeff_set());
	check("FIELDS", "vdp2_fields_coeff_perspective: transparent below 2, 128 / n, the line color", perspective_values());
	check("FIELDS", "vdp2_fields_coeff_perspective: within half a unit of the exact 128 / n", perspective_error());
}

static void fields_checks(void) {
	check("FIELDS", "vdp2_regs_field_set writes the value at the field's place", field_value());
	check("FIELDS", "vdp2_regs_field_set leaves the value's bits past the field", field_past());
	check("FIELDS", "a shift past bit 15 to vdp2_regs_field_set asserts",
	    asserts(field_shift_past, "VDP2_REGS_WORD_BITS"));
	check("FIELDS", "vdp2_regs_field_bits_set sets the field's bits named, no other", field_bits_on());
	check("FIELDS", "vdp2_regs_field_bits_set clears the field's bits named, no other", field_bits_off());
	check("FIELDS", "vdp2_regs_number_byte_bits_set writes the byte at base + number, the group's ends too",
	    number_ends());
	check("FIELDS", "vdp2_regs_number_byte_bits_set writes the byte's bits under the mask", number_mask());
	check("FIELDS", "a number outside the group to vdp2_regs_number_byte_bits_set writes nothing", number_outside());
	check("FIELDS", "an odd base to vdp2_regs_number_byte_bits_set asserts",
	    asserts(number_odd, "VDP2_REGS_WORD_OFFSET"));
	// NBG0: bits 6 to 0 of CHCTLA, bit 7 (clear in 5A) not
	check("FIELDS", "vdp2_scrn_char_control_set, NBG0: CHCTLA bits 6 to 0",
	    char_control(VDP2_SCRN_NBG0, 0xFF, REG_CHCTLA, 0x5A7F));
	// NBG1: bits 13 to 8 from the byte's 5 to 0; bit 15 (clear in 5A5A) and 14 (set) not
	check("FIELDS", "vdp2_scrn_char_control_set, NBG1: CHCTLA bits 13 to 8",
	    char_control(VDP2_SCRN_NBG1, 0xBF, REG_CHCTLA, 0x7F5A));
	// NBG2: N2CHCN (bit 1) from the color count's low bit, N2CHSZ (bit 0)
	check("FIELDS", "vdp2_scrn_char_control_set, NBG2: CHCTLB bits 1 and 0",
	    char_control(VDP2_SCRN_NBG2, 0x13, REG_CHCTLB, 0x5A5B));
	// NBG3: N3CHCN (bit 5) and N3CHSZ (bit 4)
	check("FIELDS", "vdp2_scrn_char_control_set, NBG3: CHCTLB bits 5 and 4",
	    char_control(VDP2_SCRN_NBG3, 0x10, REG_CHCTLB, 0x5A6A));
	// RBG0: bits 14 to 12 and 10 to 8 from the byte's 6 to 4 and 2 to 0; bit 15 (clear) and 11 (set) not
	check("FIELDS", "vdp2_scrn_char_control_set, RBG0: CHCTLB bits 14 to 12 and 10 to 8",
	    char_control(VDP2_SCRN_RBG0, 0xF7, REG_CHCTLB, 0x7F5A));
	check("FIELDS", "vdp2_scrn_char_control_set asserts on a screen CHCTLA and CHCTLB don't hold",
	    asserts(char_sprite, "CHCTLA and CHCTLB hold"));
	// BGON's TPON, bits 12 to 8 (ST-058-R2 4.1, Screen Display Enable Register, p. 48)
	check("FIELDS", "vdp2_fields_bgon_tpon writes bits 12 to 8, every other kept",
	    (vdp2_fields_bgon_tpon(0x5A5A, 0xFF) == 0x5F5A) && (vdp2_fields_bgon_tpon(0xFFFF, 0) == 0xE0FF));

	// The fields' bits: SPCTL's SPCCN 10 to 8 and SPCCCS 13 and 12 (ST-058-R2 9.2, p. 207); CCCTL's enables 6 to 0 and
	// modes 10 to 8 (12, p. 240); RAMCTL's CRMD 13 and 12 (3.4, p. 45); RPMD 1 and 0 (6.3, p. 162); CLOFEN's and
	// CLOFSL's 6 to 0 (13.1, p. 251-252); a color offset's 8 to 0 (13.1, p. 253).
	const struct { const char *name; uint32_t got, manual; } fields[] = {
		{ "SPCCN", (uint32_t)VDP2_FIELDS_SPCTL_SPCCN << VDP2_FIELDS_SPCTL_SPCCN_SHIFT, 0x0700 },
		{ "SPCCCS", (uint32_t)VDP2_FIELDS_SPCTL_SPCCCS << VDP2_FIELDS_SPCTL_SPCCCS_SHIFT, 0x3000 },
		{ "CCCTL's enables", VDP2_FIELDS_CCCTL_ENABLES, 0x007F },
		{ "CCCTL's enables and modes", VDP2_FIELDS_CCCTL_ENABLES_MODES, 0x077F },
		{ "CRMD", (uint32_t)VDP2_FIELDS_RAMCTL_CRMD << VDP2_FIELDS_RAMCTL_CRMD_SHIFT, 0x3000 },
		{ "RPMD", VDP2_FIELDS_RPMD, 0x0003 },
		{ "CLOFEN's and CLOFSL's", VDP2_FIELDS_CLOF_SCREENS, 0x007F },
		{ "a color offset", VDP2_FIELDS_COLOR_OFFSET, 0x01FF },
	};
	bool places = true;
	for (size_t i = 0; i < sizeof fields / sizeof fields[0]; i++) {
		if (fields[i].got != fields[i].manual) {
			printf("     %s: %04X where ST-058-R2 gives %04X\n", fields[i].name, (unsigned)fields[i].got,
			    (unsigned)fields[i].manual);
			places = false;
		}
	}
	check("FIELDS", "vdp2/fields.h's fields of #613 are where ST-058-R2 puts them", places);

	// The groups by number: PRISA's high byte to PRIR's low one, from PRINA's high byte (ST-058-R2 9.2, p. 209, and
	// 11.1, p. 225); CCRSA's high byte to CCRLB's low one, from CCRNA's (12, p. 243); ZMCTL's two (5.2, p. 129);
	// BMPNA's high byte to BMPNB's low one (4.9, p. 112).
	const struct { const char *name; int32_t base, first, last, from, to; } groups[] = {
		{ "priority", REG_PRINA, VDP2_FIELDS_PRI_FIRST, VDP2_FIELDS_PRI_LAST, REG_PRISA, REG_PRIR + 1 },
		{ "color calculation ratio", REG_CCRNA, VDP2_FIELDS_CCR_FIRST, VDP2_FIELDS_CCR_LAST, REG_CCRSA, REG_CCRLB + 1 },
		{ "reduction enable", REG_ZMCTL, VDP2_FIELDS_ZMCTL_FIRST, VDP2_FIELDS_ZMCTL_LAST, REG_ZMCTL, REG_ZMCTL + 1 },
		{ "bit map palette", REG_BMPNA, VDP2_FIELDS_BMPN_FIRST, VDP2_FIELDS_BMPN_LAST, REG_BMPNA, REG_BMPNB + 1 },
	};
	bool ends = true;
	for (size_t i = 0; i < sizeof groups / sizeof groups[0]; i++) {
		if ((groups[i].base + groups[i].first != groups[i].from) || (groups[i].base + groups[i].last != groups[i].to)) {
			printf("     %s: bytes %03X to %03X where ST-058-R2 gives %03X to %03X\n", groups[i].name,
			    (unsigned)(groups[i].base + groups[i].first), (unsigned)(groups[i].base + groups[i].last),
			    (unsigned)groups[i].from, (unsigned)groups[i].to);
			ends = false;
		}
	}
	check("FIELDS", "vdp2/fields.h's byte groups start and end at ST-058-R2's registers", ends);

	maps_checks();
	rotation_checks();
}
#endif

#ifdef VDP2_TEST_OVPNR
// -- #728, #729: RPMD's mode from mode 3 and KTCTL's coefficient fields for each parameter (vdp2_scrn_rotation.c,
// built with the screen-over pattern name's setter): every register word starts at OVPNR_START, so a bit left over,
// or a write elsewhere, shows --

#define REG_RPMD 0x0B0 // RPMD, 1800B0H (ST-058-R2 16.1, Register Map)
#define RPMD_MODE_BITS 0x0003 // RPMD's mode, bits 1 and 0 (ST-058-R2 6.3, Rotation Parameter Mode Register, p. 162)
#define REG_KTCTL 0x0B4 // KTCTL, 1800B4H (ST-058-R2 16.1)
// RxKTE bit 0, RxKDBS bit 1, RxKMD bits 3-2, RxKLCE bit 4; B's 8 bits above A's (ST-058-R2 6.4, Coefficient Table
// Control Register, p. 168-169)
#define KTCTL_A_FIELDS 0x001F
#define KTCTL_B_FIELDS 0x1F00
#define KTCTL_B_SHIFT 8

// Step 1: KTE 1 + KDBS 2 + KMD KY 8 + KLCE 10H = 0x1B; step 2: KTE 1 + KMD KX 4 = 0x05; step 3: off = 0x00.
static const uint16_t ktctl_after[3] = { 0x1B, 0x05, 0x00 };

// From mode 3, the mode given lands in RPMD's bits 1 and 0 whole, the register's other bits and every other register
// as they were.

// From mode 3, the mode given lands in RPMD's bits 1 and 0 whole, the register's other bits and every other register
// as they were.
static bool rpmd_from_3(vdp2_scrn_rp_mode_t mode) {
	ovpnr_reset();
	vdp2_ioregs_t expected;
	memcpy(&expected, &__state_vdp2.shadow_regs, sizeof expected);
	write_reg_word(&expected, REG_RPMD, (uint16_t)((OVPNR_START & ~RPMD_MODE_BITS) | (uint16_t)mode));

	vdp2_scrn_rotation_params_t params;
	memset(&params, 0, sizeof params);
	params.rp_mode = VDP2_SCRN_RP_MODE_3;
	vdp2_scrn_rotation_rp_mode_set(&params);
	params.rp_mode = mode;
	vdp2_scrn_rotation_rp_mode_set(&params);

	if (!regs_equal(&expected, &__state_vdp2.shadow_regs) ||
	    __state_vdp2.shadow_regs.rpmd != read_reg(&__state_vdp2.shadow_regs, REG_RPMD)) {
		printf("     RPMD: expected 0x%04X, got 0x%04X\n",
		    (uint16_t)((OVPNR_START & ~RPMD_MODE_BITS) | (uint16_t)mode),
		    read_reg(&__state_vdp2.shadow_regs, REG_RPMD));
		return false;
	}
	return true;
}

// The first steps calls for one parameter (mode 0 is A, 1 is B): KTCTL then holds the last call's fields in that
// parameter's bits, the other parameter's and the bits no one's as they started, and no other register changes.
static bool ktctl_steps(vdp2_scrn_rp_mode_t mode, uint16_t fields, uint32_t shift, size_t steps) {
	ovpnr_reset();
	vdp2_ioregs_t expected;
	memcpy(&expected, &__state_vdp2.shadow_regs, sizeof expected);
	write_reg_word(&expected, REG_KTCTL,
	    (uint16_t)((OVPNR_START & ~fields) | ((uint16_t)(ktctl_after[steps - 1] << shift))));

	vdp2_scrn_rotation_params_t params;
	memset(&params, 0, sizeof params);
	params.rp_mode = mode;

	for (size_t s = 0; s < steps; s++) {
		switch (s) {
		case 0:
			params.coeff_params.enable = 1;
			params.coeff_params.lncl_enable = 1;
			params.coeff_params.word_size = VDP2_SCRN_COEFF_WORD_SIZE_1;
			params.coeff_params.usage = VDP2_SCRN_COEFF_USAGE_KY;
			break;
		case 1:
			params.coeff_params.enable = 1;
			params.coeff_params.lncl_enable = 0;
			params.coeff_params.word_size = VDP2_SCRN_COEFF_WORD_SIZE_2;
			params.coeff_params.usage = VDP2_SCRN_COEFF_USAGE_KX;
			break;
		case 2:
			params.coeff_params.enable = 0;
			break;
		default:
			break;
		}
		vdp2_scrn_rotation_coeff_params_set(&params);
	}

	if (!regs_equal(&expected, &__state_vdp2.shadow_regs) ||
	    __state_vdp2.shadow_regs.ktctl != read_reg(&__state_vdp2.shadow_regs, REG_KTCTL)) {
		printf("     KTCTL: expected 0x%04X, got 0x%04X\n",
		    (uint16_t)((OVPNR_START & ~fields) | ((uint16_t)(ktctl_after[steps - 1] << shift))),
		    read_reg(&__state_vdp2.shadow_regs, REG_KTCTL));
		return false;
	}
	return true;
}

static void rotation_fix_checks(void) {
	check("RPMD", "vdp2_scrn_rotation_rp_mode_set: mode 0 after mode 3", rpmd_from_3(VDP2_SCRN_RP_MODE_0));
	check("RPMD", "vdp2_scrn_rotation_rp_mode_set: mode 1 after mode 3", rpmd_from_3(VDP2_SCRN_RP_MODE_1));
	check("RPMD", "vdp2_scrn_rotation_rp_mode_set: mode 2 after mode 3", rpmd_from_3(VDP2_SCRN_RP_MODE_2));

	check("KTCTL", "vdp2_scrn_rotation_coeff_params_set, parameter A: a table enabled",
	    ktctl_steps(VDP2_SCRN_RP_MODE_0, KTCTL_A_FIELDS, 0, 1));
	check("KTCTL", "vdp2_scrn_rotation_coeff_params_set, parameter A: its mode changed",
	    ktctl_steps(VDP2_SCRN_RP_MODE_0, KTCTL_A_FIELDS, 0, 2));
	check("KTCTL", "vdp2_scrn_rotation_coeff_params_set, parameter A: turned off",
	    ktctl_steps(VDP2_SCRN_RP_MODE_0, KTCTL_A_FIELDS, 0, 3));
	check("KTCTL", "vdp2_scrn_rotation_coeff_params_set, parameter B: a table enabled",
	    ktctl_steps(VDP2_SCRN_RP_MODE_1, KTCTL_B_FIELDS, KTCTL_B_SHIFT, 1));
	check("KTCTL", "vdp2_scrn_rotation_coeff_params_set, parameter B: its mode changed",
	    ktctl_steps(VDP2_SCRN_RP_MODE_1, KTCTL_B_FIELDS, KTCTL_B_SHIFT, 2));
	check("KTCTL", "vdp2_scrn_rotation_coeff_params_set, parameter B: turned off",
	    ktctl_steps(VDP2_SCRN_RP_MODE_1, KTCTL_B_FIELDS, KTCTL_B_SHIFT, 3));
}
#endif

// -- #731: the cycle pattern words by bank number, 0 to 7: every register word starts at CYCP_START, so the word of
// a number past 3 written past the four, or a write elsewhere, shows --

// CYCA0, CYCA1, CYCB0, CYCB1: one longword each at 180010H-18001EH (ST-058-R2 3.3, VRAM Cycle Pattern Register, p. 39)
#define CYCP_BANKS 4
#define CYCP_NO_ACCESS 0xFFFFFFFFUL // code 1111, no access, in all eight timings (p. 39)
#define CYCP_GIVEN 0x0123CDEFUL // any word that is neither the start nor no access
#define CYCP_START 0x5A5A // every register word before a call, as in the other groups
#define CYCP_NUMBERS 8 // the bank numbers tried: 0 to 3, and 4 to 7, which only their two low bits name

// Every register word at CYCP_START, as ovpnr_reset does (which is built with the rotation setters alone).
static void cycp_reset(void) {
	const uint16_t start = CYCP_START;
	reset_state();
	for (size_t offset = 0; offset < sizeof(vdp2_ioregs_t); offset += sizeof(uint16_t)) {
		memcpy((uint8_t *)&__state_vdp2.shadow_regs + offset, &start, sizeof start);
	}
}

static bool cycp_clear_case(void) {
	bool ok = true;
	for (size_t n = 0; n < CYCP_NUMBERS; n++) {
		vdp2_vram_bank_t bank = (vdp2_vram_bank_t)n;
		cycp_reset();
		vdp2_ioregs_t expected;
		memcpy(&expected, &__state_vdp2.shadow_regs, sizeof expected);
		expected.cyc[n % CYCP_BANKS] = CYCP_NO_ACCESS;
		vdp2_vram_cycp_bank_clear(bank);
		if (!regs_equal(&expected, &__state_vdp2.shadow_regs)) {
			printf("     bank %u: CYC words %08lX %08lX %08lX %08lX\n",
			    (unsigned)n,
			    (unsigned long)__state_vdp2.shadow_regs.cyc[0],
			    (unsigned long)__state_vdp2.shadow_regs.cyc[1],
			    (unsigned long)__state_vdp2.shadow_regs.cyc[2],
			    (unsigned long)__state_vdp2.shadow_regs.cyc[3]);
			ok = false;
		}
	}
	return ok;
}

static bool cycp_set_case(void) {
	bool ok = true;
	for (size_t n = 0; n < CYCP_NUMBERS; n++) {
		vdp2_vram_bank_t bank = (vdp2_vram_bank_t)n;
		cycp_reset();
		vdp2_ioregs_t expected;
		memcpy(&expected, &__state_vdp2.shadow_regs, sizeof expected);
		expected.cyc[n % CYCP_BANKS] = CYCP_GIVEN;
		vdp2_vram_cycp_bank_t given;
		memset(&given, 0, sizeof given);
		given.raw = CYCP_GIVEN;
		vdp2_vram_cycp_bank_set(bank, &given);
		if (!regs_equal(&expected, &__state_vdp2.shadow_regs)) {
			printf("     bank %u: CYC words %08lX %08lX %08lX %08lX\n",
			    (unsigned)n,
			    (unsigned long)__state_vdp2.shadow_regs.cyc[0],
			    (unsigned long)__state_vdp2.shadow_regs.cyc[1],
			    (unsigned long)__state_vdp2.shadow_regs.cyc[2],
			    (unsigned long)__state_vdp2.shadow_regs.cyc[3]);
			ok = false;
		}
	}
	return ok;
}

static bool cycp_get_case(void) {
	bool ok = true;
	for (size_t n = 0; n < CYCP_NUMBERS; n++) {
		vdp2_vram_bank_t bank = (vdp2_vram_bank_t)n;
		cycp_reset();
		vdp2_ioregs_t expected;
		memcpy(&expected, &__state_vdp2.shadow_regs, sizeof expected);
		const vdp2_vram_cycp_bank_t *got = vdp2_vram_cycp_bank_get(bank);
		if ((const void *)got != (const void *)&__state_vdp2.shadow_regs.cyc[n % CYCP_BANKS] ||
		    !regs_equal(&expected, &__state_vdp2.shadow_regs)) {
			printf("     bank %u: CYC words %08lX %08lX %08lX %08lX\n",
			    (unsigned)n,
			    (unsigned long)__state_vdp2.shadow_regs.cyc[0],
			    (unsigned long)__state_vdp2.shadow_regs.cyc[1],
			    (unsigned long)__state_vdp2.shadow_regs.cyc[2],
			    (unsigned long)__state_vdp2.shadow_regs.cyc[3]);
			ok = false;
		}
	}
	return ok;
}

static void cycp_checks(void) {
	check("CYCP", "vdp2_vram_cycp_bank_clear: bank n clears word n & 3 alone, n 0 to 7",
	    cycp_clear_case());
	check("CYCP", "vdp2_vram_cycp_bank_set: bank n writes word n & 3 alone, n 0 to 7",
	    cycp_set_case());
	check("CYCP", "vdp2_vram_cycp_bank_get: bank n is word n & 3, n 0 to 7",
	    cycp_get_case());
}

#ifdef VDP2_TEST_CRAM
// The colour RAM mode (#760). RAMCTL's CRMD is bits 13 and 12, CRKTE bit 15 (ST-058-R2 3.4, RAM Control Register,
// p. 45); CRMD's codes are 0 to 2, and 3 is a setting not allowed (RAMCTL's CRMD table, p. 333). The expected values
// are these bits, not Janus's names. vdp2_cram_mode_set shifted the mode in unmasked: past 3 it reached CRKTE and
// bit 14, and #730's VDP2_CRAM_MODE_0_SIZE (800H) was cut to nothing.
#define RAMCTL_CRMD_SHIFT	12
#define RAMCTL_CRMD_MASK	0x3000
#define CRMD_CODES		3	// 0 to 2 (p. 333)
// RAMCTL before the setter: nothing set, every bit set, and two of the bits around CRMD set and cleared (CRKTE,
// bit 14, the VRAM modes and the RDBS fields), each with a CRMD of its own, so a bit the setter moves is seen.
static const uint16_t cram_ramctl_given[] = { 0x0000, 0xFFFF, 0x8F5A, 0x4CE4, 0x90A5, 0x6333 };
#define CRAM_RAMCTL_GIVEN	(sizeof cram_ramctl_given / sizeof cram_ramctl_given[0])
// Modes past the manual's: CRMD's 3, the first past CRMD's two bits, CRKTE's bit when shifted, #730's 800H and
// every bit.
static const vdp2_cram_mode_t cram_modes_refused[] = { 3, 4, 8, 0x800, 0xFFFFFFFFu };
#define CRAM_MODES_REFUSED	(sizeof cram_modes_refused / sizeof cram_modes_refused[0])

// The VDP2's RAMCTL as the setter wrote it to the register block. By memcpy, here and in cram_reset: the block is an
// array of uint64_t, and GCC refuses it read as a vdp2_ioregs_t (-Wstrict-aliasing, #842).
static uint16_t cram_ramctl_written(void) {
	uint16_t ramctl;
	memcpy(&ramctl, (const uint8_t *)vdp2_test_ioregs + offsetof(vdp2_ioregs_t, ramctl), sizeof ramctl);
	return ramctl;
}

// A register value no case writes: a write the setter leaves out is seen, and so is one a start must not make.
#define RAMCTL_UNWRITTEN	0xDEADU

// RAMCTL given, in the shadow, and RAMCTL_UNWRITTEN in the register.
static void cram_reset(uint16_t ramctl) {
	reset_state();
	memset(vdp2_test_ioregs, 0, sizeof vdp2_test_ioregs);
	const uint16_t unwritten = RAMCTL_UNWRITTEN;
	memcpy((uint8_t *)vdp2_test_ioregs + offsetof(vdp2_ioregs_t, ramctl), &unwritten, sizeof unwritten);
	__state_vdp2.shadow_regs.ramctl = ramctl;
}

static bool cram_names_case(void) {
	const vdp2_cram_mode_t names[CRMD_CODES] = { VDP2_CRAM_MODE_0, VDP2_CRAM_MODE_1, VDP2_CRAM_MODE_2 };
	bool ok = true;
	for (uint32_t code = 0; code < CRMD_CODES; code++) {
		if (names[code] != code) {
			printf("     VDP2_CRAM_MODE_%u is %lu, CRMD's code %u\n", (unsigned)code, (unsigned long)names[code],
			    (unsigned)code);
			ok = false;
		}
	}
	return ok;
}

// Modes 0 to 2: CRMD takes the code, every other bit stays, and the register gets the shadow; no assert.
static bool cram_set_case(void) {
	bool ok = true;
	g_assert_passed_over = true;
	for (uint32_t code = 0; code < CRMD_CODES; code++) {
		for (size_t g = 0; g < CRAM_RAMCTL_GIVEN; g++) {
			cram_reset(cram_ramctl_given[g]);
			g_assert_count = 0;
			vdp2_cram_mode_set((vdp2_cram_mode_t)code);
			const uint16_t want = (uint16_t)((cram_ramctl_given[g] & ~RAMCTL_CRMD_MASK) | (code << RAMCTL_CRMD_SHIFT));
			const uint16_t got = __state_vdp2.shadow_regs.ramctl;
			if ((got != want) || (cram_ramctl_written() != want) || (g_assert_count != 0)) {
				printf("     mode %u from RAMCTL %04XH: shadow %04XH, register %04XH, expected %04XH, %d asserts\n",
				    (unsigned)code, cram_ramctl_given[g], got, cram_ramctl_written(), want, g_assert_count);
				ok = false;
			}
		}
	}
	g_assert_passed_over = false;
	return ok;
}

// The getter reads CRMD alone, whatever the other bits.
static bool cram_get_case(void) {
	bool ok = true;
	for (size_t g = 0; g < CRAM_RAMCTL_GIVEN; g++) {
		cram_reset(cram_ramctl_given[g]);
		const uint32_t want = (cram_ramctl_given[g] & RAMCTL_CRMD_MASK) >> RAMCTL_CRMD_SHIFT;
		if (vdp2_cram_mode_get() != want) {
			printf("     RAMCTL %04XH: mode %lu, expected %lu\n", cram_ramctl_given[g],
			    (unsigned long)vdp2_cram_mode_get(), (unsigned long)want);
			ok = false;
		}
	}
	return ok;
}

// A mode past 2 stops on the setter's assert, once.
static bool cram_refused_case(void) {
	bool ok = true;
	g_assert_passed_over = true;
	for (size_t m = 0; m < CRAM_MODES_REFUSED; m++) {
		cram_reset(cram_ramctl_given[0]);
		g_assert_count = 0;
		g_assert_text = NULL;
		vdp2_cram_mode_set(cram_modes_refused[m]);
		if ((g_assert_count != 1) || (g_assert_text == NULL) ||
		    (strstr(g_assert_text, "a colour RAM mode the manual gives") == NULL)) {
			printf("     mode %lXH: %d asserts\n", (unsigned long)cram_modes_refused[m], g_assert_count);
			ok = false;
		}
	}
	g_assert_passed_over = false;
	return ok;
}

// Past its assert, as without libjanus's asserts, a mode past 2 changes CRMD alone: every other bit of RAMCTL stays,
// in the shadow and in the register.
static bool cram_refused_crmd_alone_case(void) {
	bool ok = true;
	g_assert_passed_over = true;
	for (size_t m = 0; m < CRAM_MODES_REFUSED; m++) {
		for (size_t g = 0; g < CRAM_RAMCTL_GIVEN; g++) {
			cram_reset(cram_ramctl_given[g]);
			vdp2_cram_mode_set(cram_modes_refused[m]);
			const uint16_t got = __state_vdp2.shadow_regs.ramctl;
			if (((got & ~RAMCTL_CRMD_MASK) != (cram_ramctl_given[g] & ~RAMCTL_CRMD_MASK)) ||
			    (cram_ramctl_written() != got)) {
				printf("     mode %lXH from RAMCTL %04XH: shadow %04XH, register %04XH\n",
				    (unsigned long)cram_modes_refused[m], cram_ramctl_given[g], got, cram_ramctl_written());
				ok = false;
			}
		}
	}
	g_assert_passed_over = false;
	return ok;
}

// The starts set mode 1, the mode Janus starts in (vdp_init), and leave RAMCTL's other bits. The full start writes
// the register too; the kept start writes the shadow alone, and the program's first state sends RAMCTL with the
// rest of the registers (#568).
static bool cram_init_case(void (*init)(void), bool writes_register) {
	bool ok = true;
	for (size_t g = 0; g < CRAM_RAMCTL_GIVEN; g++) {
		cram_reset(cram_ramctl_given[g]);
		init();
		const uint16_t want = (uint16_t)((cram_ramctl_given[g] & ~RAMCTL_CRMD_MASK) | RAMCTL_CRAM_MODE_1);
		const uint16_t want_register = writes_register ? want : (uint16_t)RAMCTL_UNWRITTEN;
		if ((__state_vdp2.shadow_regs.ramctl != want) || (cram_ramctl_written() != want_register)) {
			printf("     from RAMCTL %04XH: shadow %04XH, register %04XH, expected %04XH and %04XH\n",
			    cram_ramctl_given[g], __state_vdp2.shadow_regs.ramctl, cram_ramctl_written(), want, want_register);
			ok = false;
		}
	}
	return ok;
}

static void cram_checks(void) {
	check("CRAM", "VDP2_CRAM_MODE_0 to 2 are CRMD's codes 0 to 2", cram_names_case());
	check("CRAM", "vdp2_cram_mode_set: modes 0 to 2 write CRMD alone, to the shadow and the register",
	    cram_set_case());
	check("CRAM", "vdp2_cram_mode_get: CRMD alone", cram_get_case());
	check("CRAM", "vdp2_cram_mode_set: a mode past 2 asserts", cram_refused_case());
	check("CRAM", "vdp2_cram_mode_set: past its assert, a mode past 2 changes CRMD alone",
	    cram_refused_crmd_alone_case());
	check("CRAM", "__vdp2_cram_init: mode 1, the other bits kept", cram_init_case(__vdp2_cram_init, true));
	check("CRAM", "__vdp2_cram_kept_init: mode 1 in the shadow alone, the other bits kept",
	    cram_init_case(__vdp2_cram_kept_init, false));
}
#endif /* VDP2_TEST_CRAM */

// ============================================================================
//   THE SPECIAL FUNCTION (#939)
// ============================================================================
// Where ST-058-R2 puts each screen's fields: the special priority and special color calculation bits in the pattern
// name control registers (NxSPR bit 9, NxSCC bit 8) and in the bitmap palette number ones (18002CH: N0BMPR bit 5,
// N0BMCC 4, N1BMPR 13, N1BMCC 12; 18002EH: R0BMPR 5, R0BMCC 4), the priority mode in SFPRMD (1800EAH, two bits a
// screen) and the code's select in SFSEL (a bit a screen). By their offsets in the manual, not by Janus's names.
#define SF_PNC_SCC		0x0100
#define SF_PNC_SPR		0x0200
#define SF_REG_BMPNA	0x2C
#define SF_REG_BMPNB	0x2E
#define SF_REG_PNCN0	0x30
#define SF_REG_SFSEL	0x24
#define SF_REG_SFPRMD	0xEA
// The special color calculation mode (#1139): SFCCMD, 1800EEH, two bits a screen (p. 247); what the manual refuses is
// told by EXTEN's EXBGEN (180002H bit 0) and the color counts, 3 and up RGB: N0CHCN in CHCTLA's bits 6 to 4, N1CHCN in
// its 13 and 12, R0CHCN in CHCTLB's 14 to 12.
#define SF_REG_SFCCMD	0xEE
#define SF_REG_EXTEN	0x02
#define SF_REG_CHCTLA	0x28
#define SF_REG_CHCTLB	0x2A
#define SF_CC_MODES	4

typedef struct {
	const char *name;
	vdp2_scrn_t screen;
	uint32_t index;			// NBG0 to NBG3, RBG0: its bit of SFSEL, its two of SFPRMD, its PNC register
	uint32_t bmp_offset;	// 0: never a bitmap
	uint16_t bmcc;
	uint16_t bmpr;
} sf_screen_t;

static const sf_screen_t sf_screens[] = {
	{ "NBG0", VDP2_SCRN_NBG0, 0, SF_REG_BMPNA, 0x0010, 0x0020 },
	{ "NBG1", VDP2_SCRN_NBG1, 1, SF_REG_BMPNA, 0x1000, 0x2000 },
	{ "NBG2", VDP2_SCRN_NBG2, 2, 0, 0, 0 },
	{ "NBG3", VDP2_SCRN_NBG3, 3, 0, 0, 0 },
	{ "RBG0", VDP2_SCRN_RBG0, 4, SF_REG_BMPNB, 0x0010, 0x0020 }
};
#define SF_SCREENS		(sizeof sf_screens / sizeof sf_screens[0])

static uint16_t *sf_reg(uint32_t offset) {
	return &__state_vdp2.shadow_regs.buffer[offset >> 1];
}

// One call from registers with every bit clear or set (fill), against the whole register block: the screen's fields
// change and nothing else does. after is the register that has the special bits.
static bool sf_case(const sf_screen_t *info, uint16_t fill, uint32_t mode, vdp2_scrn_sf_type_t type,
    vdp2_scrn_sf_code_t code, uint32_t special_offset, uint16_t special_mask, uint16_t special_bits) {
	uint16_t want[sizeof(vdp2_ioregs_t) / 2];
	for (size_t w = 0; w < sizeof want / 2; w++) {
		want[w] = fill;
		__state_vdp2.shadow_regs.buffer[w] = fill;
	}
	uint16_t *sfsel = &want[SF_REG_SFSEL >> 1];
	uint16_t *sfprmd = &want[SF_REG_SFPRMD >> 1];
	uint16_t *special = &want[special_offset >> 1];
	*sfsel = (uint16_t)((*sfsel & ~(1u << info->index)) | ((unsigned)code << info->index));
	*sfprmd = (uint16_t)((*sfprmd & ~(3u << (info->index * 2))) | (mode << (info->index * 2)));
	*special = (uint16_t)((*special & ~special_mask) | special_bits);

	vdp2_scrn_sf_set(info->screen, mode, type, code);

	bool ok = true;
	for (size_t w = 0; w < sizeof want / 2; w++) {
		const uint16_t got = *sf_reg((uint32_t)(w * 2));
		if (got != want[w]) {
			printf("     %s from %04XH, type %02XH: register %03XH is %04XH, expected %04XH\n", info->name, fill,
			    (unsigned)type, (unsigned)(w * 2), got, want[w]);
			ok = false;
		}
	}
	return ok;
}

static bool sf_format_case(const sf_screen_t *info, bool bitmap) {
	const uint32_t offset = bitmap ? info->bmp_offset : (SF_REG_PNCN0 + (info->index * 2));
	const uint16_t cc = bitmap ? info->bmcc : SF_PNC_SCC;
	const uint16_t priority = bitmap ? info->bmpr : SF_PNC_SPR;
	const vdp2_scrn_sf_type_t none = bitmap ? (vdp2_scrn_sf_type_t)0x08 : VDP2_SCRN_SF_TYPE_NONE;
	const vdp2_scrn_sf_type_t type_cc = bitmap ? VDP2_SCRN_SF_TYPE_BITMAP_CC : VDP2_SCRN_SF_TYPE_CELL_CC;
	const vdp2_scrn_sf_type_t type_priority = bitmap ? VDP2_SCRN_SF_TYPE_BITMAP_PRIORITY : VDP2_SCRN_SF_TYPE_CELL_PRIORITY;
	const uint16_t mask = (uint16_t)(cc | priority);
	bool ok = true;
	// From every bit set, so a second call with fewer bits is seen to clear the first's.
	for (uint32_t f = 0; f < 2; f++) {
		const uint16_t fill = (f == 0) ? 0x0000 : 0xFFFF;
		ok &= sf_case(info, fill, 0, none, VDP2_SCRN_SF_CODE_A, offset, mask, 0);
		ok &= sf_case(info, fill, 1, type_cc, VDP2_SCRN_SF_CODE_B, offset, mask, cc);
		ok &= sf_case(info, fill, 2, type_priority, VDP2_SCRN_SF_CODE_A, offset, mask, priority);
		ok &= sf_case(info, fill, 2, (vdp2_scrn_sf_type_t)(type_cc | type_priority), VDP2_SCRN_SF_CODE_B, offset, mask,
		    mask);
	}
	return ok;
}

// Every mode of a screen from registers with every bit clear, and by screen, by character and by the color's MSB from
// every bit set but EXBGEN (whose color counts are then RGB's): its two bits of SFCCMD change and nothing else does.
static bool sf_cc_case(const sf_screen_t *info) {
	bool ok = true;
	for (uint32_t c = 0; c < 2 * SF_CC_MODES; c++) {
		const uint16_t fill = (c < SF_CC_MODES) ? 0x0000 : 0xFFFF;
		const uint32_t mode = c % SF_CC_MODES;
		uint16_t want[sizeof(vdp2_ioregs_t) / 2];
		if (fill != 0 && mode == VDP2_SCRN_SF_CC_MODE_DOT) {
			continue;
		}
		for (size_t w = 0; w < sizeof want / 2; w++) {
			__state_vdp2.shadow_regs.buffer[w] = want[w] = (w == SF_REG_EXTEN >> 1) ? 0 : fill;
		}
		uint16_t *sfccmd = &want[SF_REG_SFCCMD >> 1];
		*sfccmd = (uint16_t)((*sfccmd & ~(3u << (info->index * 2))) | (mode << (info->index * 2)));

		vdp2_scrn_sf_cc_mode_set(info->screen, (vdp2_scrn_sf_cc_mode_t)mode);

		for (size_t w = 0; w < sizeof want / 2; w++) {
			const uint16_t got = *sf_reg((uint32_t)(w * 2));
			if (got != want[w]) {
				printf("     %s from %04XH, mode %u: register %03XH is %04XH, expected %04XH\n", info->name, fill,
				    (unsigned)mode, (unsigned)(w * 2), got, want[w]);
				ok = false;
			}
		}
	}
	return ok;
}

// The registers with one of them set, for the calls that must be refused.
static void sf_cc_with(uint32_t offset, uint16_t value) {
	reset_state();
	*sf_reg(offset) = value;
}

static void sf_cc_sprite(void) { vdp2_scrn_sf_cc_mode_set(VDP2_SCRN_SPRITE, VDP2_SCRN_SF_CC_MODE_COLOR_MSB); }
static void sf_cc_back(void) { vdp2_scrn_sf_cc_mode_set(VDP2_SCRN_BACK, VDP2_SCRN_SF_CC_MODE_SCREEN); }
static void sf_cc_mode_4(void) { vdp2_scrn_sf_cc_mode_set(VDP2_SCRN_NBG0, (vdp2_scrn_sf_cc_mode_t)4); }
static void sf_cc_nbg0_dot(void) { vdp2_scrn_sf_cc_mode_set(VDP2_SCRN_NBG0, VDP2_SCRN_SF_CC_MODE_DOT); }
static void sf_cc_nbg1_dot(void) { vdp2_scrn_sf_cc_mode_set(VDP2_SCRN_NBG1, VDP2_SCRN_SF_CC_MODE_DOT); }
static void sf_cc_rbg0_dot(void) { vdp2_scrn_sf_cc_mode_set(VDP2_SCRN_RBG0, VDP2_SCRN_SF_CC_MODE_DOT); }
static void sf_cc_nbg1_character(void) {
	vdp2_scrn_sf_cc_mode_set(VDP2_SCRN_NBG1, VDP2_SCRN_SF_CC_MODE_CHARACTER);
}

static void sf_cc_checks(void) {
	for (size_t s = 0; s < SF_SCREENS; s++) {
		check(sf_screens[s].name, "vdp2_scrn_sf_cc_mode_set: its two bits of SFCCMD, and no other",
		    sf_cc_case(&sf_screens[s]));
	}
	reset_state();
	check("SPRITE", "vdp2_scrn_sf_cc_mode_set asserts", asserts(sf_cc_sprite, "a scroll screen it doesn't take"));
	check("BACK", "vdp2_scrn_sf_cc_mode_set asserts", asserts(sf_cc_back, "a scroll screen it doesn't take"));
	check("NBG0", "vdp2_scrn_sf_cc_mode_set asserts on mode 4", asserts(sf_cc_mode_4, "no such mode"));
	sf_cc_with(SF_REG_CHCTLA, 0x0030);
	check("NBG0", "vdp2_scrn_sf_cc_mode_set asserts by dot in RGB", asserts(sf_cc_nbg0_dot, "in RGB"));
	check("NBG0", "vdp2_scrn_sf_cc_mode_set: what it refuses changes nothing", *sf_reg(SF_REG_SFCCMD) == 0);
	sf_cc_with(SF_REG_CHCTLA, 0x3000);
	check("NBG1", "vdp2_scrn_sf_cc_mode_set asserts by dot in RGB", asserts(sf_cc_nbg1_dot, "in RGB"));
	sf_cc_with(SF_REG_CHCTLB, 0x4000);
	check("RBG0", "vdp2_scrn_sf_cc_mode_set asserts by dot in RGB", asserts(sf_cc_rbg0_dot, "in RGB"));
	sf_cc_with(SF_REG_EXTEN, 0x0001);
	check("EXBG", "vdp2_scrn_sf_cc_mode_set asserts by character", asserts(sf_cc_nbg1_character, "external screen"));
	check("EXBG", "vdp2_scrn_sf_cc_mode_set asserts by dot", asserts(sf_cc_nbg1_dot, "external screen"));
	reset_state();
}

static void sf_nbg2_bitmap(void) {
	vdp2_scrn_sf_set(VDP2_SCRN_NBG2, 0, VDP2_SCRN_SF_TYPE_BITMAP_CC, VDP2_SCRN_SF_CODE_A);
}

static void sf_sprite(void) {
	vdp2_scrn_sf_set(VDP2_SCRN_SPRITE, 0, VDP2_SCRN_SF_TYPE_NONE, VDP2_SCRN_SF_CODE_A);
}

static void sf_checks(void) {
	for (size_t s = 0; s < SF_SCREENS; s++) {
		check(sf_screens[s].name, "vdp2_scrn_sf_set: its fields in cells, and no other bit",
		    sf_format_case(&sf_screens[s], false));
		if (sf_screens[s].bmp_offset != 0) {
			check(sf_screens[s].name, "vdp2_scrn_sf_set: its fields as a bitmap, and no other bit",
			    sf_format_case(&sf_screens[s], true));
		}
	}
	check("NBG2", "vdp2_scrn_sf_set asserts on a bitmap it can't be", asserts(sf_nbg2_bitmap, "never bitmaps"));
	check("SPRITE", "vdp2_scrn_sf_set asserts on a screen it doesn't list",
	    asserts(sf_sprite, "vdp2_scrn_sf_set: a scroll screen it doesn't take"));
	sf_cc_checks();
	reset_state();
}

int main(void) {
	for (size_t s = 0; s < SCREEN_COUNT; s++) {
		const screen_info_t *info = &screens[s];
		vdp2_scrn_t scrn = info->screen;

		vdp2_ioregs_t from_start;
		vdp2_ioregs_t bmap;
		vdp2_ioregs_t after_cells;
		vdp2_ioregs_t after_bmap;
		cells_from_start(scrn, &from_start);
		bitmap_alone(scrn, &bmap);
		cells_after_cells(scrn, &after_cells);
		cells_after_bitmap(scrn, &after_bmap);

		// Check 1: bitmap alone sets the bitmap bit
		uint16_t bmap_reg = info->in_chctlb ? bmap.chctlb : bmap.chctla;
		uint16_t start_reg = info->in_chctlb ? from_start.chctlb : from_start.chctla;
		bool bit_set = (bmap_reg & info->bitmap_enable) != 0;
		bool bit_clear = (start_reg & info->bitmap_enable) == 0;
		bool passed1 = bit_set && bit_clear;
		check(info->name, "bitmap alone sets the bitmap bit", passed1);
		if (!passed1) {
			printf("     bitmap 0x%04X, cells 0x%04X, mask 0x%04X\n", bmap_reg, start_reg, info->bitmap_enable);
		}

		// Check 2: cells after cells = cells from the start
		bool passed2 = regs_equal(&from_start, &after_cells);
		check(info->name, "cells after cells = cells from the start", passed2);
		if (!passed2) {
			print_reg_diffs(&from_start, &after_cells);
		}

		// Check 3: cells after bitmap = cells from the start
		bool passed3 = regs_equal(&from_start, &after_bmap);
		check(info->name, "cells after bitmap = cells from the start", passed3);
		if (!passed3) {
			print_reg_diffs(&from_start, &after_bmap);
		}

		// Check 4: a bitmap's size and colour count land where the VDP2 reads them
		int mismatches = bitmap_field_mismatches(info, false);
		check(info->name, "bitmap size and colour count as the VDP2 reads them", mismatches == 0);
		if (mismatches != 0) {
			bitmap_field_mismatches(info, true);
		}
	}

	sf_checks();

	// What a setter can't do stops with an assert (#122).
	check("SPRITE", "vdp2_scrn_char_size_set asserts on a screen it doesn't list",
	    asserts(char_size_on_sprite, "vdp2_scrn_char_size_set: a scroll screen it doesn't take"));
	check("NBG2", "2048 colours assert", asserts(nbg2_at_2048, "NBG2 and NBG3 take 16 or 256 colours"));
	check("NBG0", "planes A and B in two map offsets assert",
	    asserts(planes_apart, "a plane outside plane A's 64 pages"));
	check("NBG0", "planes A and B in one map offset don't", !asserts(planes_together, ""));
	check("NBG0", "a page at VRAM 0 has map offset 0", mpofn_of_page_at_0() == 0);
	check("NBG1", "a 16,770,000-colour bit map asserts",
	    asserts(nbg1_bitmap_at_16m, "NBG1 takes up to 32,768 colours"));
	check("NBG2", "vdp2_scrn_bitmap_size_set asserts on a screen it doesn't list",
	    asserts(bitmap_size_on_nbg2, "vdp2_scrn_bitmap_size_set: a scroll screen it doesn't take"));

	// The VRAM control the state keeps (#187).
	check("VRAM", "__vdp2_vram_init keeps the default control", vram_control_after_init());
	// Before vram_control_kept: vdp2_vram_control_set copies into the state's control, which is the default one.
	check("RAMCTL", "__vdp2_vram_init keeps colour RAM mode 1 and leaves RDBS at 0", ramctl_after_init());
	check("VRAM", "vdp2_vram_control_set keeps the control it is given", vram_control_kept());

	// RAMCTL's colour RAM mode and rotation data bank selects (#389).
	check("RAMCTL", "the coefficients in colour RAM set CRKTE and keep mode 1 and RDBS", ramctl_coeff_cram());
	check("RAMCTL", "the coefficients in VRAM keep mode 2 and RDBS", ramctl_mode_2_kept());
	check("RAMCTL", "the coefficients in colour RAM in mode 2 assert",
	    asserts(coeff_cram_in_mode_2, "takes colour RAM mode 1"));

	// Colour calculation (#69), when the setters measured have it.
#ifdef VDP2_TEST_CC
	cc_checks();
#else
	printf("skipped: the colour calculation checks (no vdp2_scrn_cc.c in VDP_DIR)\n");
#endif

	// The screen-over pattern name (#571), when the setters measured have it.
#ifdef VDP2_TEST_OVPNR
	ovpnr_checks();
#else
	printf("skipped: the screen-over pattern name checks (no vdp2_scrn_rotation_over_pattern_set in VDP_DIR)\n");
#endif

	// RPMD's mode (#728) and KTCTL's coefficient fields (#729), when vdp2_scrn_rotation.c is built (with the
	// screen-over pattern name's setter).
#ifdef VDP2_TEST_OVPNR
	rotation_fix_checks();
#endif

	// The cycle pattern words by bank number (#731).
	cycp_checks();

	// The colour RAM modes and their setter (#760), when the headers measured name the modes.
#ifdef VDP2_TEST_CRAM
	cram_checks();
#else
	printf("skipped: the colour RAM mode checks (no VDP2_CRAM_MODE_2 in VDP_DIR's vdp2/cram.h)\n");
#endif

	// The register-level calls and the tables in VRAM (#581), when the setters measured have them.
#ifdef VDP2_TEST_REGS
	regs_checks();
#else
	printf("skipped: the register-level checks (no vdp2_regs_bits_set or vdp2_vram_tables.c in VDP_DIR)\n");
#endif

	// A screen's fields and the register-level calls by field and by byte number (#613), when the setters have them.
#ifdef VDP2_TEST_FIELDS
	fields_checks();
#else
	printf("skipped: the field checks (no vdp2_scrn_fields.c in VDP_DIR)\n");
#endif

	if (g_failures == 0) {
		printf("all %d checks ok\n", g_checks);
	} else {
		printf("%d of %d checks failed\n", g_failures, g_checks);
	}
	return g_failures ? 1 : 0;
}
