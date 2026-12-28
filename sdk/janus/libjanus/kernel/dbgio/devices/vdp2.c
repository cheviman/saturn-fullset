/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include <cpu/cache.h>
#include <cpu/intc.h>

#include <dbgio/dbgio.h>

#include <vdp.h>

#include <sys/dma-queue.h>

#include <internal.h>
#include <dbgio/dbgio-internal.h>
#include <vdp-internal.h>

#include "cons/cons-internal.h"

typedef enum state_flags {
    STATE_IDLE                  = 0x00,
    STATE_INITIALIZED           = 0x01,
    STATE_BUFFER_FLUSHING       = 0x08,
    STATE_BUFFER_FORCE_FLUSHING = 0x10
} state_flags_t;

/* Both in DBGIO_VDP2_DEFAULT_BANK, the characters from its last
 * DBGIO_VDP2_DEFAULT_SIZE bytes (dbgio.h) */
#define DEFAULT_NBGX_CPD_BANK    DBGIO_VDP2_DEFAULT_BANK
#define DEFAULT_NBGX_CPD         VDP2_VRAM_ADDR(DEFAULT_NBGX_CPD_BANK, 0x1C000)

#define DEFAULT_NBGX_PND_BANK    DBGIO_VDP2_DEFAULT_BANK
#define DEFAULT_NBGX_MAP_PLANE_A VDP2_VRAM_ADDR(DEFAULT_NBGX_PND_BANK, 0x1E000)
#define DEFAULT_NBGX_MAP_PLANE_B VDP2_VRAM_ADDR(DEFAULT_NBGX_PND_BANK, 0x1E000)
#define DEFAULT_NBGX_MAP_PLANE_C VDP2_VRAM_ADDR(DEFAULT_NBGX_PND_BANK, 0x1E000)
#define DEFAULT_NBGX_MAP_PLANE_D VDP2_VRAM_ADDR(DEFAULT_NBGX_PND_BANK, 0x1E000)
/* A normal scroll screen's map is two planes by two, A and B over C and D
 * (ST-058-R2 p. 84, Figure 4.15), and dbgio's plane is one page of 64 cells of
 * 8 dots: 512 dots each way. With all four planes on the text's page, a screen
 * of 640 or 704 dots showed the text a second time from dot 512 (#444), so B
 * and D take a page of blank pattern names there. It is the page below dbgio's
 * characters, as a page of one-word names starts on a multiple of its 2000H
 * bytes (p. 83), and the last 4000H bytes have no room: DBGIO_VDP2_WIDE_SIZE */
#define DEFAULT_NBGX_BLANK_PAGE  VDP2_VRAM_ADDR(DEFAULT_NBGX_PND_BANK, 0x1A000)
#define DEFAULT_NBGX_PAGE_DOTS   512
/* The map's planes B and D, as vdp2_scrn_map_plane_set numbers them */
#define DEFAULT_PLANE_B          1
#define DEFAULT_PLANE_D          3
/* A page of one-word pattern names and 8x8 characters: 64 x 64 of them (p. 83),
 * all written, as exclusive modes show up to 480 lines */
#define DEFAULT_NBGX_PAGE_NAMES  (64 * 64)

static_assert((VDP2_VRAM_ADDR(DEFAULT_NBGX_CPD_BANK + 1, 0) - DEFAULT_NBGX_BLANK_PAGE) == DBGIO_VDP2_WIDE_SIZE,
  "the blank page is where DBGIO_VDP2_WIDE_SIZE says");

/* The entry of the default font's colours that holds the colour behind the text
 * (dbgio_vdp2_background_set, #445). The font's glyphs are drawn in entry 11 on
 * entry 0, the transparent code; entry 8 holds 0000H, as entry 0, and no dot of
 * the font reads it (font/default_font.c) */
#define DEFAULT_BACKGROUND_ENTRY 8

/* Colour RAM (ST-058-R2, 3.4 and Figures 3.9 and 3.10, pp. 43-44): 1024
 * entries in modes 0 and 2, 2048 in mode 1; a word an entry in modes 0 and 1,
 * a long word in mode 2. Mode 0 writes each word to both halves, 800H apart */
#define CRAM_ENTRIES_1024        1024
#define CRAM_ENTRIES_2048        2048
#define CRAM_ENTRY_BYTES         2
#define CRAM_ENTRY_BYTES_RGB888  4
#define CRAM_MODE_0_MIRROR       0x800
/* A pattern name's palette number counts palettes of 16 entries at 16 colours
 * (Table 4.6): 7 bits, the low 4 in the pattern name and the high 3 in the
 * supplement (PNCN3), which vdp2_scrn_cell_format_set works out by the mode */
#define PALETTE_16_ENTRIES       16
#define PALETTE_NUMBER_MASK      0x7F
#define PND_PALETTE_MASK         0x0F
#define PND_PALETTE_SHIFT        12
#define PND_CHARACTER_MASK       0x0FFF
/* An RGB1555 colour (0BBBBBGGGGGRRRRR) as mode 2's long word: CC at bit 31, 8
 * bits of blue at 23-16, green at 15-8, red at 7-0 (Figure 3.9, p. 44). A
 * 5-bit channel reaches the output with three 0 bits under it (same figure),
 * so the 8-bit channel is the 5-bit one shifted by 3: the same colour on the
 * screen as the word in modes 0 and 1 */
#define RGB1555_CHANNEL_MASK     0x1F
#define RGB1555_GREEN_SHIFT      5
#define RGB1555_BLUE_SHIFT       10
#define RGB1555_MSB              0x8000
#define RGB888_CHANNEL_SHIFT     3
#define RGB888_GREEN_SHIFT       8
#define RGB888_BLUE_SHIFT        16
#define RGB888_CC                0x80000000UL

/* The default font's glyphs, one a byte: FONT_1BPP_CPD_SIZE (2048) bytes of
 * 8 bytes a glyph (font/default_font.c) */
#define DEFAULT_FONT_GLYPH_COUNT 256

/* A glyph's VRAM: 8x8 dots at 4 bits a dot, 32 bytes */
#define DEFAULT_NBGX_CHAR_SIZE   0x20

/* The rest of these defines are the default parameters' reads (#345). The pages
 * are the VDP2 manual's (ST-058-R2). At 16 colours and no reduction, NBG3 reads
 * one pattern name and one character a cycle (Tables 3.2 and 3.3, pp. 33-34).
 * Table 3.4 limits a screen's timings only from two character reads (p. 34), so
 * either read takes any timing.
 *
 * Alone in a normal mode they are where libyaul put them: the characters in T3
 * and the pattern names in T7 (libyaul's comment said T0 and T4, #344) */
#define DEFAULT_NBGX_CYCP_PN_T   7
#define DEFAULT_NBGX_CYCP_CG_T   3
#define DEFAULT_NBGX_CYCP_PN     VDP2_VRAM_CYCP_PNDR_NBG3
#define DEFAULT_NBGX_CYCP_CG     VDP2_VRAM_CYCP_CHPNDR_NBG3

/* p. 31: eight timings a cycle in the normal modes, four in hi-res and on the
 * exclusive monitor, TVMD HRESO 010B to 111B (p. 16), where T4 to T7 are outside
 * the registers' range (Figure 3.3, p. 33) */
#define CYCP_TIMINGS_NORMAL      8
#define CYCP_TIMINGS_HIRES       4
#define TVMD_HRESO_MASK          0x0007
#define TVMD_HRESO_HIRES         2

/* p. 39: a word a bank, its eight 4-bit commands, with T0 in the top bits */
#define CYCP_BANKS               4
#define CYCP_CMD_BITS            4
#define CYCP_CMD_MASK            0xFUL
#define CYCP_T0_SHIFT            28

/* Figure 3.3 (p. 33): a cycle reads pattern names from one of VRAM-A1 and
 * VRAM-B1, so this is the bank shut out by dbgio's pattern names in B1 */
#define DEFAULT_NBGX_PND_RIVAL   VDP2_VRAM_BANK_A1

/* The other half of VRAM-B. A timing it gives the CPU takes B1's read there (_cycp_beside_get) */
#define DEFAULT_NBGX_BESIDE      VDP2_VRAM_BANK_B0
/* RAMCTL's VRBMD (p. 45): VRAM-B in two halves, each with its cycle pattern */
#define RAMCTL_VRBMD             0x0200
/* No access in the eight timings (p. 39) */
#define CYCP_NO_ACCESS_ALL       0xFFFFFFFFUL

/* BGON (p. 49) */
#define BGON_NBG_MASK            0x000F
#define BGON_N0ON                0x0001
#define BGON_N1ON                0x0002
#define BGON_N3ON                0x0008
#define BGON_R0ON                0x0010
#define BGON_R1ON                0x0020

/* RAMCTL's RDBS (p. 149): two bits a bank, A0's the lowest. Other than 0, the
 * bank is RBG0's while RBG0 is displayed, and its cycle pattern is ignored */
#define RAMCTL_RDBS_BITS         2
#define RAMCTL_RDBS_MASK         0x3

/* CHCTLA's N0CHCN and N1CHCN (pp. 59-60), and ZMCTL's N1ZMHF and N1ZMQT
 * (p. 129) */
#define CHCTLA_N0CHCN_SHIFT      4
#define CHCTLA_N0CHCN_MASK       0x7
#define CHCTLA_N1CHCN_SHIFT      12
#define CHCTLA_N1CHCN_MASK       0x3
#define ZMCTL_N1ZMHF             0x0100
#define ZMCTL_N1ZMQT             0x0200

/* What keeps dbgio's reads out of the cycle beside the program's screens. Each
 * one has its assert, in _reads_fault_assert */
typedef enum reads_fault {
    READS_FAULT_NONE,
    READS_FAULT_NBG3,
    READS_FAULT_ROTATION,
    READS_FAULT_DISPLAY,
    READS_FAULT_BANKS,
    READS_FAULT_TIMINGS,
    READS_FAULT_REMOVED
} reads_fault_t;

/* What a turn of _cells_fill's loop fills: 8 longwords, 16 cells */
#define FILL_TURN_CELLS          16

/* Two cells in one store: the page's own type is uint16_t */
typedef uint32_t __attribute__ ((may_alias)) cell_pair_t;

/* The page's rows at most: 64x32 cells of one-dot characters, 32x16 of 2x2 (#952) */
#define DBGIO_ROWS_MAX 32
/* Their marks read a longword at a time, 4 rows each */
#define DBGIO_ROW_QUADS (DBGIO_ROWS_MAX / 4)

struct dev_state {
    /* state_flags_t in a byte, so that cleared sits beside it and the fields below keep their short displacements */
    uint8_t state;

    /* The buffer's cells are all blank since the last clear: a clear does nothing then. Not a flag of state: the
     * V-blank-in's callback clears state's flags, and a write's read and store of it could put one back */
    bool cleared;

    dbgio_vdp2_t params;
    bool default_params;

    FILE file;

    const dbgio_vdp2_charmap_t *font_charmap;
    uint16_t *page_ptr;
    uint16_t page_size; /* Size of split page */
    uint16_t page_stride;

    /* The page's cells from page_used on hold page_blank, two blank pattern names, since the last clear (#942) */
    uint32_t page_used;
    uint32_t page_blank;

    uint16_vec2_t tv_resolution;

    /* The colour RAM mode the colours and the pattern names were worked out
     * for (#355) */
    vdp2_cram_mode_t cram_mode;

    /* What is new goes last: the SH-2's short displacements reach the fields above */

    /* #952. The rows written since they were last sent, a byte each, set after the row's cells are written: the
     * V-blank-in's callback, which clears them, can't come between a byte's read and its write, so no row is lost.
     * A longword boundary, so that the scans read 4 rows at once */
    uint8_t row_dirty[DBGIO_ROWS_MAX] __aligned(4);
    uint16_t page_rows;

    /* The first and the last row of the async flush on its way: what its callback doesn't send again */
    uint8_t sent_first;
    uint8_t sent_last;
};

/* XXX: Move this comment to documentation */
/* The following parameter restrictions are enforced:
 *   - Screen will always be displayed
 *   - Rotational backgrounds are not supported
 *   - Screen priority is always 7
 *   - Page 0 of plane A will always be used
 *   - scroll position is reset to (0, 0) */

/* Not const: its palette_base is the colour RAM mode's, set when the default
 * parameters start (_default_palette_base, #355) */
static vdp2_scrn_cell_format_t _default_cell_format = {
    .scroll_screen = VDP2_SCRN_NBG3,
    .ccc           = VDP2_SCRN_CCC_PALETTE_16,
    .char_size     = VDP2_SCRN_CHAR_SIZE_1X1,
    .pnd_size      = 1,
    .aux_mode      = VDP2_SCRN_AUX_MODE_1,
    .plane_size    = VDP2_SCRN_PLANE_SIZE_1X1,
    .cpd_base      = DEFAULT_NBGX_CPD,
    .palette_base  = 0
};

static const vdp2_scrn_normal_map_t _default_normal_map = {
    .plane_a = DEFAULT_NBGX_MAP_PLANE_A,
    .plane_b = DEFAULT_NBGX_MAP_PLANE_B,
    .plane_c = DEFAULT_NBGX_MAP_PLANE_C,
    .plane_d = DEFAULT_NBGX_MAP_PLANE_D
};

static const dbgio_vdp2_t _default_params = {
    .font         = &__dbgio_default_font,
    .font_charmap = NULL,

    .cell_format  = &_default_cell_format,
    .normal_map   = &_default_normal_map,
};

/* The cells of the page: 64x32 at most (DBGIO_ROWS_MAX), a word each */
#define DBGIO_PAGE_CELLS (64 * DBGIO_ROWS_MAX)

/* The state, the page and the default font's character map, one device at a time: static (#1025), so a program without
 * this console has none of them */
static struct dev_state _state_memory;
static uint16_t _page_memory[DBGIO_PAGE_CELLS] __aligned(4);
static dbgio_vdp2_charmap_t _default_charmap[DEFAULT_FONT_GLYPH_COUNT];

/* Device state for both async and direct VDP2 devices: _state_memory, or NULL with none started */
static struct dev_state *_dev_state;

/* Whether NBG3 and its reads are the default parameters': from their init until
 * their deinit (dbgio_vdp2_default_started). It isn't in dev_state, because a
 * device can be initialized again without a deinit, and these reads are then its
 * own and not the program's */
static bool _reads_owned;

/* The colour RAM the libraries' palettes take, a range of CPU addresses a user
 * (dbgio_vdp2_cram_claim, #355). It isn't in dev_state: the palettes are set
 * with or without dbgio started */
static struct {
    vdp2_cram_t first;
    vdp2_cram_t end;
} _cram_claims[DBGIO_VDP2_CRAM_USERS];

/* Whether a library keeps dbgio's colours and the palettes apart itself
 * (dbgio_vdp2_cram_shared_set): the claims then stop nothing */
static bool _cram_shared;

/* The colour behind the default font's text (dbgio_vdp2_background_set, #445).
 * It isn't in dev_state: it is set before dbgio is started or after */
static struct {
    bool opaque;
    rgb1555_t colour;
} _background;

static void _buffer_clear(void);
static void _buffer_area_clear(int16_t col_start, int16_t col_end, int16_t row_start, int16_t row_end);
static void _buffer_line_clear(int16_t row);
static void _buffer_line_partial_clear(int16_t col_start, int16_t col_end, int16_t row);
static void _buffer_write(int16_t col, int16_t row, uint8_t ch);

static dbgio_vdp2_charmap_t *_default_charmap_make(const dbgio_vdp2_t *params);

static const cons_ops_t _cons_ops = {
    .clear              = _buffer_clear,
    .area_clear         = _buffer_area_clear,
    .line_clear         = _buffer_line_clear,
    .line_partial_clear = _buffer_line_partial_clear,
    .write              = _buffer_write
};

static void _shared_display_set(bool display);

static inline uint32_t __always_inline
_cycp_cmd_get(uint32_t raw, uint32_t t)
{
    return (raw >> (CYCP_T0_SHIFT - (t * CYCP_CMD_BITS))) & CYCP_CMD_MASK;
}

static inline uint32_t __always_inline
_cycp_cmd_set(uint32_t raw, uint32_t t, uint32_t cmd)
{
    const uint32_t shift = CYCP_T0_SHIFT - (t * CYCP_CMD_BITS);

    return (raw & ~(CYCP_CMD_MASK << shift)) | (cmd << shift);
}

/* VRAM-B1's cycle pattern without NBG3's reads */
static uint32_t
_cycp_strip(uint32_t raw)
{
    for (uint32_t t = 0; t < CYCP_TIMINGS_NORMAL; t++) {
        const uint32_t cmd = _cycp_cmd_get(raw, t);

        if ((cmd == DEFAULT_NBGX_CYCP_PN) || (cmd == DEFAULT_NBGX_CYCP_CG)) {
            raw = _cycp_cmd_set(raw, t, VDP2_VRAM_CYCP_NO_ACCESS);
        }
    }

    return raw;
}

static uint32_t
_cycp_timings(void)
{
    const uint16_t hreso = vdp2_regs_get()->tvmd & TVMD_HRESO_MASK;

    return (hreso >= TVMD_HRESO_HIRES) ? CYCP_TIMINGS_HIRES : CYCP_TIMINGS_NORMAL;
}

/* RAMCTL's RDBS while they count: a bank is RBG0's only while RBG0 is displayed (p. 149) */
static uint16_t
_rdbs_get(void)
{
    const vdp2_ioregs_t * const regs = vdp2_regs_get();

    return ((regs->bgon & BGON_R0ON) != 0) ? regs->ramctl : 0;
}

/* VRAM-B0's cycle pattern, whose CPU timings dbgio's reads can't share: on the console, a CPU timing in one half of
 * a divided VRAM takes the other half's read there, and the screen isn't displayed (docs/decisions.md, #348, #1039).
 * It takes nothing if VRAM-B isn't divided, or if B0 is RBG0's, whose cycle pattern the VDP2 ignores (p. 149) */
static uint32_t
_cycp_beside_get(void)
{
    if (((vdp2_regs_get()->ramctl & RAMCTL_VRBMD) == 0) ||
        (((_rdbs_get() >> (DEFAULT_NBGX_BESIDE * RAMCTL_RDBS_BITS)) & RAMCTL_RDBS_MASK) != 0)) {
        return CYCP_NO_ACCESS_ALL;
    }

    return vdp2_vram_cycp_bank_get(DEFAULT_NBGX_BESIDE)->raw;
}

/* Whether a read of dbgio's can go in B1's timing t: nothing has it, and B0 doesn't give it to the CPU */
static bool
_cycp_free(uint32_t raw, uint32_t beside, uint32_t t)
{
    return (_cycp_cmd_get(raw, t) == VDP2_VRAM_CYCP_NO_ACCESS) &&
           (_cycp_cmd_get(beside, t) != VDP2_VRAM_CYCP_CPU_RW);
}

/* What the program's screens leave no place for, with dbgio's own reads left
 * out. The timings are _reads_fit's.
 *
 * A screen is the program's if it is displayed, or if any bank has reads for it.
 * The VDP2 ignores the reads of a screen that is off (p. 49), but the program can
 * turn the screen on again with nothing to warn dbgio. An RDBS bank is only
 * RBG0's while RBG0 is displayed (p. 149), so it counts only then. An assert
 * needs that too, as __reset() turns RBG0 off and leaves RAMCTL */
static reads_fault_t
_reads_fault_get(void)
{
    const vdp2_ioregs_t * const regs = vdp2_regs_get();
    const uint16_t rdbs = _rdbs_get();

    uint16_t used = regs->bgon & BGON_NBG_MASK;
    bool pn_rival = false;

    if (_reads_owned) {
        used &= ~BGON_N3ON;
    }

    for (uint32_t bank = 0; bank < CYCP_BANKS; bank++) {
        if (((rdbs >> (bank * RAMCTL_RDBS_BITS)) & RAMCTL_RDBS_MASK) != 0) {
            continue;
        }

        uint32_t raw = vdp2_vram_cycp_bank_get(bank)->raw;

        if (_reads_owned && (bank == DEFAULT_NBGX_PND_BANK)) {
            raw = _cycp_strip(raw);
        }

        for (uint32_t t = 0; t < CYCP_TIMINGS_NORMAL; t++) {
            const uint32_t cmd = _cycp_cmd_get(raw, t);

            if (cmd <= VDP2_VRAM_CYCP_PNDR_NBG3) {
                used |= 1 << (cmd - VDP2_VRAM_CYCP_PNDR_NBG0);
                pn_rival = pn_rival || (bank == DEFAULT_NBGX_PND_RIVAL);
            } else if (cmd <= VDP2_VRAM_CYCP_CHPNDR_NBG3) {
                used |= 1 << (cmd - VDP2_VRAM_CYCP_CHPNDR_NBG0);
            }
        }
    }

    if ((used & BGON_N3ON) != 0) {
        return READS_FAULT_NBG3;
    }

    /* With RBG1, VRAM-B0 and VRAM-B1 are its own, and no normal scroll screen is
     * displayed (p. 31, p. 49) */
    if (((regs->bgon & BGON_R1ON) != 0) ||
        (((rdbs >> (DEFAULT_NBGX_PND_BANK * RAMCTL_RDBS_BITS)) & RAMCTL_RDBS_MASK) != 0)) {
        return READS_FAULT_ROTATION;
    }

    /* NBG3 goes off the display with NBG0 at 16,770,000 colours, and with NBG1 at
     * 2048 or 32,768 (p. 61). It does too with NBG1 reduced up to 1/4 at 16
     * colours, or up to 1/2 at 256 (Table 5.2, p. 130) */
    const uint16_t n0chcn = (regs->chctla >> CHCTLA_N0CHCN_SHIFT) & CHCTLA_N0CHCN_MASK;
    const uint16_t n1chcn = (regs->chctla >> CHCTLA_N1CHCN_SHIFT) & CHCTLA_N1CHCN_MASK;

    if (((used & BGON_N0ON) != 0) && (n0chcn == VDP2_SCRN_CCC_RGB_16770000)) {
        return READS_FAULT_DISPLAY;
    }

    if (((used & BGON_N1ON) != 0) &&
        ((n1chcn == VDP2_SCRN_CCC_PALETTE_2048) ||
         (n1chcn == VDP2_SCRN_CCC_RGB_32768) ||
         ((n1chcn == VDP2_SCRN_CCC_PALETTE_16) && ((regs->zmctl & ZMCTL_N1ZMQT) != 0)) ||
         ((n1chcn == VDP2_SCRN_CCC_PALETTE_256) && ((regs->zmctl & ZMCTL_N1ZMHF) != 0)))) {
        return READS_FAULT_DISPLAY;
    }

    return pn_rival ? READS_FAULT_BANKS : READS_FAULT_NONE;
}

/* VRAM-B1's cycle pattern with the two reads in timings nothing has, or what
 * keeps them out. A timing given to the CPU is the program's as well, in B1 and
 * in B0 (#1039) */
static reads_fault_t
_reads_fit(uint32_t *raw)
{
    const reads_fault_t fault = _reads_fault_get();

    if (fault != READS_FAULT_NONE) {
        return fault;
    }

    const uint32_t timings = _cycp_timings();
    const uint32_t beside = _cycp_beside_get();

    *raw = vdp2_vram_cycp_bank_get(DEFAULT_NBGX_PND_BANK)->raw;

    if (_reads_owned) {
        *raw = _cycp_strip(*raw);
    }

    uint32_t pn_t = DEFAULT_NBGX_CYCP_PN_T;
    uint32_t cg_t = DEFAULT_NBGX_CYCP_CG_T;

    if ((pn_t >= timings) || !_cycp_free(*raw, beside, pn_t) || !_cycp_free(*raw, beside, cg_t)) {
        for (pn_t = 0; pn_t < timings; pn_t++) {
            if (_cycp_free(*raw, beside, pn_t)) {
                break;
            }
        }

        for (cg_t = pn_t + 1; cg_t < timings; cg_t++) {
            if (_cycp_free(*raw, beside, cg_t)) {
                break;
            }
        }

        if (cg_t >= timings) {
            return READS_FAULT_TIMINGS;
        }
    }

    *raw = _cycp_cmd_set(*raw, pn_t, DEFAULT_NBGX_CYCP_PN);
    *raw = _cycp_cmd_set(*raw, cg_t, DEFAULT_NBGX_CYCP_CG);

    return READS_FAULT_NONE;
}

static void
_reads_fault_assert(reads_fault_t fault)
{
    assert((fault != READS_FAULT_NBG3) ||
      !"dbgio: NBG3 is one of the program's screens, and dbgio's text needs it");
    assert((fault != READS_FAULT_ROTATION) ||
      !"dbgio: VRAM-B1 is RBG0's or RBG1's, and the reads of dbgio's text are in it (pp. 31, 49, 149)");
    assert((fault != READS_FAULT_DISPLAY) ||
      !"dbgio: NBG0's or NBG1's colours or reduction take NBG3, dbgio's text, off the display (p. 61, Table 5.2)");
    assert((fault != READS_FAULT_BANKS) ||
      !"dbgio: pattern names are read from VRAM-A1, and dbgio's are in VRAM-B1: one of the two (Figure 3.3). Start dbgio before the planes");
    assert((fault != READS_FAULT_TIMINGS) ||
      !"dbgio: VRAM-B1 has no two timings free for dbgio's reads that VRAM-B0 doesn't give the CPU. Start dbgio before the planes");
    assert((fault != READS_FAULT_REMOVED) ||
      !"dbgio: the program's cycle patterns removed dbgio's reads from VRAM-B1");

    /* Without asserts, the fault goes no further */
    (void)fault;
}

/* Adds the two reads to the program's cycle patterns, or stops with an assert
 * that says what keeps them out. Without asserts it writes nothing and returns
 * false */
static bool
_reads_set(void)
{
    uint32_t raw;
    const reads_fault_t fault = _reads_fit(&raw);

    if (fault != READS_FAULT_NONE) {
        _reads_fault_assert(fault);

        return false;
    }

    vdp2_vram_cycp_bank_get(DEFAULT_NBGX_PND_BANK)->raw = raw;

    _reads_owned = true;

    return true;
}

/* Gives NBG3 and its two timings back to the program */
static void
_reads_release(void)
{
    if (!_reads_owned) {
        return;
    }

    vdp2_vram_cycp_bank_t * const cycp_bank =
      vdp2_vram_cycp_bank_get(DEFAULT_NBGX_PND_BANK);

    cycp_bank->raw = _cycp_strip(cycp_bank->raw);

    vdp2_scrn_display_set(vdp2_scrn_display_get() & ~VDP2_SCRN_DISPTP_NBG3);

    _reads_owned = false;
}

/* Run before each flush that writes the page. The program can write the cycle
 * patterns, the screens and the TV mode between two flushes, so this checks that
 * the text can still be displayed. If the TV mode changed to one of four
 * timings, reads past T3 aren't made (p. 31), and they move. They move too from
 * a timing VRAM-B0 has given to the CPU since (#1039) */
static void
_reads_check(void)
{
    if (!_reads_owned) {
        return;
    }

    const uint32_t raw = vdp2_vram_cycp_bank_get(DEFAULT_NBGX_PND_BANK)->raw;
    const uint32_t timings = _cycp_timings();
    const uint32_t beside = _cycp_beside_get();

    uint32_t pn_count = 0;
    uint32_t cg_count = 0;
    bool lost = false;

    for (uint32_t t = 0; t < CYCP_TIMINGS_NORMAL; t++) {
        const uint32_t cmd = _cycp_cmd_get(raw, t);

        if (cmd == DEFAULT_NBGX_CYCP_PN) {
            pn_count++;
        } else if (cmd == DEFAULT_NBGX_CYCP_CG) {
            cg_count++;
        } else {
            continue;
        }

        lost = lost || (t >= timings) || (_cycp_cmd_get(beside, t) == VDP2_VRAM_CYCP_CPU_RW);
    }

    if ((pn_count != 1) || (cg_count != 1)) {
        _reads_fault_assert(READS_FAULT_REMOVED);
    } else if (lost) {
        (void)_reads_set();
    } else {
        _reads_fault_assert(_reads_fault_get());
    }
}

/* Whether the screen is wider than the default parameters' page (#444) */
static bool
_wider_than_page(uint16_t width)
{
    return width > DEFAULT_NBGX_PAGE_DOTS;
}

bool
dbgio_vdp2_default_started(void)
{
    return _reads_owned;
}

uint32_t
dbgio_vdp2_default_size(void)
{
    return _wider_than_page(_state_vdp2()->tv.resolution.x) ? DBGIO_VDP2_WIDE_SIZE : DBGIO_VDP2_DEFAULT_SIZE;
}

void
dbgio_vdp2_background_set(rgb1555_t colour)
{
    _background.opaque = true;
    _background.colour = colour;
}

void
dbgio_vdp2_background_clear(void)
{
    _background.opaque = false;
}

static uint32_t
_cram_entry_bytes(vdp2_cram_mode_t mode)
{
    return (mode == VDP2_CRAM_MODE_2) ? CRAM_ENTRY_BYTES_RGB888 : CRAM_ENTRY_BYTES;
}

/* Where the default parameters' colours go: the last DBGIO_VDP2_DEFAULT_COLOURS
 * entries of the colour RAM mode (dbgio.h, #355). libyaul's were at FE0H in
 * every mode, where only mode 1 looks for palette 127, and the pattern names'
 * palette number was worked out for mode 0 */
static vdp2_cram_t
_default_palette_base(vdp2_cram_mode_t mode)
{
    const uint32_t entries = (mode == VDP2_CRAM_MODE_1) ? CRAM_ENTRIES_2048 : CRAM_ENTRIES_1024;

    return (vdp2_cram_t)VDP2_CRAM_ADDR(0) +
      ((entries - DBGIO_VDP2_DEFAULT_COLOURS) * _cram_entry_bytes(mode));
}

/* A palette base's palette number in the mode: its 16-entry palette from entry 0 */
static uint16_t
_palette_number(vdp2_cram_t palette_base, vdp2_cram_mode_t mode)
{
    const uint32_t entry = (palette_base - (vdp2_cram_t)VDP2_CRAM_ADDR(0)) / _cram_entry_bytes(mode);

    return (entry / PALETTE_16_ENTRIES) & PALETTE_NUMBER_MASK;
}

/* Whether [first, end), CPU addresses in colour RAM, takes any byte of the
 * default parameters' colours in the mode in force, or, in mode 0, of their
 * copy in the other half (Figure 3.10, p. 44) */
static bool
_cram_overlaps(vdp2_cram_t first, vdp2_cram_t end)
{
    if (first >= end) {
        return false;
    }

    const vdp2_cram_mode_t mode = vdp2_cram_mode_get();
    const vdp2_cram_t own_first = _default_palette_base(mode);
    const vdp2_cram_t own_end = own_first + (DBGIO_VDP2_DEFAULT_COLOURS * _cram_entry_bytes(mode));

    if ((first < own_end) && (end > own_first)) {
        return true;
    }

    return (mode == VDP2_CRAM_MODE_0) &&
      (first < (own_end + CRAM_MODE_0_MIRROR)) && (end > (own_first + CRAM_MODE_0_MIRROR));
}

/* Whether a library's palettes take the default parameters' colours */
static bool
_cram_taken(void)
{
    if (_cram_shared) {
        return false;
    }

    for (uint32_t user = 0; user < DBGIO_VDP2_CRAM_USERS; user++) {
        if (_cram_overlaps(_cram_claims[user].first, _cram_claims[user].end)) {
            return true;
        }
    }

    return false;
}

void
dbgio_vdp2_cram_claim(dbgio_vdp2_cram_user_t user, vdp2_cram_t first, vdp2_cram_t end)
{
    assert((user < DBGIO_VDP2_CRAM_USERS) || !"dbgio_vdp2_cram_claim: a user dbgio.h doesn't name");
    assert((first <= end) || !"dbgio_vdp2_cram_claim: the range ends before it starts");

    _cram_claims[user].first = first;
    _cram_claims[user].end = end;

    assert(!_reads_owned || _cram_shared || !_cram_overlaps(first, end) ||
      !"dbgio: these palettes take the colour RAM of dbgio's colours, its last 16 entries (dbgio.h)");
}

void
dbgio_vdp2_cram_shared_set(bool shared)
{
    _cram_shared = shared;
}

void
__dbgio_vdp2_cram_claims_clear(void)
{
    (void)memset(_cram_claims, 0, sizeof(_cram_claims));

    _cram_shared = false;
}

/* picolibc's stdio writes a stream a character at a time (#48); the console's parser keeps its escape
 * sequence state between characters */
static int
_file_put(char ch, FILE *f __unused)
{
    __cons_putc(ch);

    return (unsigned char)ch;
}

static void
_cons_dimensions_calculate(uint16_t *cols, uint16_t *rows)
{
    *cols = _dev_state->tv_resolution.x >> 3;
    *rows = _dev_state->tv_resolution.y >> 3;

    const dbgio_vdp2_t * const params = &_dev_state->params;

    const vdp2_scrn_cell_format_t * const cell_format = params->cell_format;

    if (cell_format->char_size == VDP2_SCRN_CHAR_SIZE_2X2) {
        *cols >>= 1;
        *rows >>= 1;
    }

    // No more than the page has (#345). 640 or 704 dots are 80 or 88 columns of a page of 64, which stopped
    // __cons_resize on its assert. More than 256 lines are more than the 32 rows page_ptr has, so a row past
    // them was written past its end.
    //ok, 30-11-2026
    *cols = min(*cols, _dev_state->page_stride);
    *rows = min(*rows, _dev_state->page_rows);
}

/* The first and the last row written since they were last sent; false with none */
static bool
_rows_dirty_get(uint32_t *first, uint32_t *last)
{
    /* The marks past page_rows are never set */
    const cell_pair_t * const quads = (const cell_pair_t *)_dev_state->row_dirty;

    uint32_t quad = 0;

    while ((quad < DBGIO_ROW_QUADS) && (quads[quad] == 0)) {
        quad++;
    }

    if (quad == DBGIO_ROW_QUADS) {
        return false;
    }

    uint32_t row = quad * 4;

    while (_dev_state->row_dirty[row] == 0) {
        row++;
    }

    *first = row;

    quad = DBGIO_ROW_QUADS - 1;

    while (quads[quad] == 0) {
        quad--;
    }

    row = (quad * 4) + 3;

    while (_dev_state->row_dirty[row] == 0) {
        row--;
    }

    *last = row;

    return true;
}

static void
_rows_clean(uint32_t first, uint32_t last)
{
    (void)memset(&_dev_state->row_dirty[first], 0, last - first + 1);
}

static inline void __always_inline
_pnd_write(int16_t col, int16_t row, uint16_t value)
{
    struct dev_state * const dev_state = _dev_state;
    const uint32_t offset = col + (row * dev_state->page_stride);

    dev_state->page_ptr[offset] = value;

    if (offset >= dev_state->page_used) {
        dev_state->page_used = offset + 1;
    }

    /* After the cell: a V-blank-in between the two leaves the row marked for the next flush */
    dev_state->row_dirty[row] = 1;
}

/* Fills cells with two blank pattern names, from any cell: by longwords, 8 a turn while there are, and a cell alone at
 * either end (#942). A cell at a time, the compiler read the page's address, its stride and the blank again at each
 * one, since the store of a cell could have changed them */
static void
_cells_fill(uint16_t *cell, int32_t count, uint32_t blank)
{
    if ((((uintptr_t)cell & 2) != 0) && (count > 0)) {
        *cell++ = blank;
        count--;
    }

    cell_pair_t *p = (cell_pair_t *)cell;

    for (; count >= FILL_TURN_CELLS; count -= FILL_TURN_CELLS) {
        p[0] = blank;
        p[1] = blank;
        p[2] = blank;
        p[3] = blank;
        p[4] = blank;
        p[5] = blank;
        p[6] = blank;
        p[7] = blank;
        p += FILL_TURN_CELLS / 2;
    }

    for (; count >= 2; count -= 2) {
        *p++ = blank;
    }

    if (count > 0) {
        *(uint16_t *)p = blank;
    }
}

/* The page's empty cell, twice */
static inline uint32_t __always_inline
_blank_get(void)
{
    const uint32_t pnd_value = _dev_state->font_charmap['\0'].pnd;

    return (pnd_value << 16) | pnd_value;
}

/* Cells col_start to col_end - 1 of a row */
static void
_pnd_row_clear(int16_t col_start, int16_t col_end, int16_t row)
{
    _cells_fill(&_dev_state->page_ptr[col_start + (row * _dev_state->page_stride)], col_end - col_start, _blank_get());

    _dev_state->row_dirty[row] = 1;
}

static void
_buffer_clear(void)
{
    /* Don't try to clear the buffer again if it's already been cleared */
    if (_dev_state->cleared) {
        return;
    }

    /* Only the cells written since the last clear, unless the blank is another (#942). And by the CPU, a store a
     * longword: the CPU-DMAC, which filled the whole page with the CPU waiting for it, reads the value from memory for
     * each longword it writes (cpu_dmac_memset()'s source is fixed and uncached) */
    const uint32_t blank = _blank_get();

    const uint32_t cells = (_dev_state->page_blank == blank) ?
      _dev_state->page_used : (_dev_state->page_size / sizeof(*_dev_state->page_ptr));

    _cells_fill(_dev_state->page_ptr, cells, blank);

    /* The rows of the cells filled (#952): the rest were blank. The stride is 64 cells or 32, and each branch divides
     * by a shift */
    const uint32_t rows = (_dev_state->page_stride == 64) ? ((cells + 63) / 64) : ((cells + 31) / 32);

    (void)memset(_dev_state->row_dirty, 1, rows);

    _dev_state->page_used = 0;
    _dev_state->page_blank = blank;

    _dev_state->cleared = true;
}

static void
_buffer_area_clear(int16_t col_start, int16_t col_end, int16_t row_start,
  int16_t row_end)
{
    for (int16_t row = row_start; row < row_end; row++) {
        _pnd_row_clear(col_start, col_end, row);
    }
}

static void
_buffer_line_clear(int16_t row)
{
    _pnd_row_clear(0, _dev_state->page_stride, row);
}

static void
_buffer_line_partial_clear(int16_t col_start, int16_t col_end, int16_t row)
{
    _pnd_row_clear(col_start, col_end, row);
}

static void
_buffer_write(int16_t col, int16_t row, uint8_t ch)
{
    _dev_state->cleared = false;

    _pnd_write(col, row, _dev_state->font_charmap[ch].pnd);
}

static void
_dev_state_init(const dbgio_vdp2_t *params)
{
    assert(params != NULL);

    _dev_state = &_state_memory;

    (void)memset(_dev_state, 0, sizeof(struct dev_state));

    _dev_state->state = STATE_IDLE;
    _dev_state->params = *params;
    _dev_state->default_params = (params == &_default_params);
    _dev_state->cram_mode = vdp2_cram_mode_get();

#ifdef DEBUG
    if (!_dev_state->default_params) {
        assert(params->font != NULL);
        assert(params->font_charmap != NULL);
        assert(params->cell_format != NULL);
        assert(params->normal_map != NULL);
    }
#endif /* DEBUG */

    _dev_state->font_charmap = params->font_charmap;

    // The default font's charmap is made here, before _shared_init's __cons_init clears the page with
    // glyph '\0''s PND (#38). It was made in _scroll_screen_init, after that clear, which read a NULL
    // charmap, the halfword at address 0 (the BIOS ROM), and left every empty cell on VRAM's character 0
    // instead of the font's blank glyph: measured by sdk/tests/dbgio_utf8, the cells past each case read
    // character number 0.
    //ok, 24-11-2026
    if (_dev_state->default_params) {
        _dev_state->font_charmap = _default_charmap_make(params);
    }

    /* Nothing else is needed. Use a FILE to direct all writes via vfprintf() */
    _dev_state->file = (FILE)FDEV_SETUP_STREAM(_file_put, NULL, NULL, _FDEV_SETUP_WRITE);

    const vdp2_scrn_cell_format_t * const cell_format =
      params->cell_format;

    _dev_state->page_size = VDP2_SCRN_PAGE_SIZE_CALCULATE(cell_format);
    _dev_state->page_stride = VDP2_SCRN_PAGE_WIDTH_CALCULATE(cell_format);

    /* Restricting the page to 64x32 avoids wasting space */
    _dev_state->page_size >>= 1;

    assert(_dev_state->page_size <= sizeof(_page_memory));

    _dev_state->page_ptr = _page_memory;
    _dev_state->page_used = _dev_state->page_size / sizeof(*_dev_state->page_ptr);

    _dev_state->page_rows = _dev_state->page_size / (_dev_state->page_stride * sizeof(*_dev_state->page_ptr));
    assert((_dev_state->page_rows > 0) && (_dev_state->page_rows <= DBGIO_ROWS_MAX));

    /* The first flush sends the whole page, whatever the program did to VRAM since the start */
    (void)memset(_dev_state->row_dirty, 1, _dev_state->page_rows);

    _dev_state->tv_resolution = _state_vdp2()->tv.resolution;
}

/* The blank page in VRAM before the screen is shown (#1110). It went there at the first flush, and until then the page's
 * names were what VRAM had: a program that starts dbgio and prints nothing showed character 0 in every cell, whatever
 * its own planes keep at that bank's start. By the CPU: no transfer of the program's is waited for or joined. The rows
 * stay marked, so the first flush sends the page as before, over anything the program wrote there in between. */
static void
_page_send(void)
{
    volatile cell_pair_t * const plane = (volatile cell_pair_t *)_dev_state->params.normal_map->plane_a;
    const cell_pair_t * const page = (const cell_pair_t *)_dev_state->page_ptr;

    for (uint32_t i = 0; i < (_dev_state->page_size / sizeof(*page)); i++) {
        plane[i] = page[i];
    }
}

//ok, 04-12-2026
/* The default parameters' map for the screen's width: on a wide one, the blank
 * page is written first and planes B and D take it. Called at the start, and
 * when the resolution changes.
 *
 * Also the rows below the ones a flush sends, as far as the screen shows (#1110): dbgio sends 32 of its plane's 64,
 * and a screen of more than 256 lines showed VRAM's names below them, character 0 with nothing there. They are in
 * dbgio's DBGIO_VDP2_DEFAULT_SIZE bytes. Not past the last line, where a program can keep a table: the back screen's
 * colour in the bank's last word, as after __reset.
 */
//? A switch to a taller screen after the start leaves them as they were until the next print: nothing calls this.
static void
_default_map_set(void)
{
    if (!_dev_state->default_params) {
        return;
    }

    const uint16_t blank = _dev_state->font_charmap['\0'].pnd;

    uint16_t * const below = (uint16_t *)DEFAULT_NBGX_MAP_PLANE_A + (_dev_state->page_rows * _dev_state->page_stride);
    const int32_t rows_below = ((_dev_state->tv_resolution.y + 7) >> 3) - _dev_state->page_rows;

    _cells_fill(below, rows_below * _dev_state->page_stride, _blank_get());

    const bool wide = _wider_than_page(_dev_state->tv_resolution.x);

    if (wide) {
        volatile uint16_t * const page = (volatile uint16_t *)DEFAULT_NBGX_BLANK_PAGE;

        for (uint32_t i = 0; i < DEFAULT_NBGX_PAGE_NAMES; i++) {
            page[i] = blank;
        }
    }

    const vdp2_scrn_cell_format_t * const cell_format = _dev_state->params.cell_format;

    vdp2_scrn_map_plane_set(cell_format, DEFAULT_PLANE_B,
      wide ? DEFAULT_NBGX_BLANK_PAGE : DEFAULT_NBGX_MAP_PLANE_B);
    vdp2_scrn_map_plane_set(cell_format, DEFAULT_PLANE_D,
      wide ? DEFAULT_NBGX_BLANK_PAGE : DEFAULT_NBGX_MAP_PLANE_D);
}

static inline void __always_inline
_scroll_screen_init(const dbgio_vdp2_t *params)
{
    assert(params != NULL);
    assert(_dev_state != NULL);

    const vdp2_scrn_cell_format_t * const cell_format =
      params->cell_format;

    const vdp2_scrn_normal_map_t * const normal_map =
      params->normal_map;

    vdp2_scrn_cell_format_set(cell_format, normal_map);

    // The default parameters' planes B and D depend on the screen's width (#444).
    _default_map_set();

    // The pattern names' palette numbers count from colour RAM entry 0, so the screen's colour RAM address offset
    // (CRAOFA, p. 217) is 0. A plane on this screen before dbgio could have left its own (#355).
    vdp2_cram_offset_set(cell_format->scroll_screen, (vdp2_cram_t)VDP2_CRAM_ADDR(0));

    vdp2_scrn_priority_set(cell_format->scroll_screen, 7);
    vdp2_scrn_scroll_x_set(cell_format->scroll_screen, FIX16(0.0f));
    vdp2_scrn_scroll_y_set(cell_format->scroll_screen, FIX16(0.0f));

    _shared_display_set(true);
}

// The default font's charmap: one PND a glyph, all DEFAULT_FONT_GLYPH_COUNT of them, the glyphs one
// after another from the cell format's character base. It had UINT8_MAX (255) entries, so glyph 0xFF,
// code page 437's no-break space, read past the block (#38: sdk/tests/dbgio_utf8's nbsp case drew
// character 0xD80 of the page's numbering instead of the font's 0xFF).
//ok, 24-11-2026
static dbgio_vdp2_charmap_t *
_default_charmap_make(const dbgio_vdp2_t *params)
{
    dbgio_vdp2_charmap_t * const font_charmap = _default_charmap;

    vdp2_vram_t vram;
    vram = params->cell_format->cpd_base;

    // The palette number in the mode dbgio starts in (#355): libyaul's macro took mode 0's, a word an entry,
    // which in mode 2 named the palette before dbgio's.
    const uint16_t palette = _palette_number(params->cell_format->palette_base, _dev_state->cram_mode);

    for (uint32_t i = 0; i < DEFAULT_FONT_GLYPH_COUNT; i++) {
        font_charmap[i].pnd = (uint16_t)(((palette & PND_PALETTE_MASK) << PND_PALETTE_SHIFT) |
          (VDP2_SCRN_PND_CP_NUM(vram) & PND_CHARACTER_MASK));

        vram += DEFAULT_NBGX_CHAR_SIZE;
    }

    return font_charmap;
}

static void
_shared_init(const dbgio_vdp2_t *params)
{
    // The default parameters' reads come first (#345). They replaced whatever the program had in T3 and T7 of
    // VRAM-B1. Now they take timings that are free, or nothing is started. An assert's screen or an exception's
    // always has them free, because __reset turns the screens off and clears the patterns (#344).
    //ok, 30-11-2026
    if (params == &_default_params) {
        // Its colours are the colour RAM mode's last 16 entries, and a library's palettes there stop it (#355).
        // Without asserts it starts nothing, as with its reads.
        _default_cell_format.palette_base = _default_palette_base(vdp2_cram_mode_get());

        if (_cram_taken()) {
            assert(!"dbgio: a library's palettes take the colour RAM of dbgio's colours, its last 16 entries "
              "(dbgio.h). Start dbgio before the planes, or leave those entries free");

            return;
        }

        if (!_reads_set()) {
            return;
        }
    } else {
        _reads_release();
    }

    _dev_state_init(params);

    uint16_t cols;
    uint16_t rows;

    _cons_dimensions_calculate(&cols, &rows);

    __cons_init(&_cons_ops, cols, rows);

    _page_send();

    _scroll_screen_init(params);
}

static void
_shared_deinit(void)
{
    if (_dev_state == NULL) {
        return;
    }

    if ((_dev_state->state & STATE_INITIALIZED) != STATE_INITIALIZED) {
        return;
    }

    if (_dev_state->default_params) {
        _reads_release();
    }

    _dev_state = NULL;
}

static void
_shared_test(void)
{
    /* It's the best we can do for now. If the current buffer is marked for
     * flushing, we have to silently drop any calls to write to the buffer */
    const uint8_t state_mask =
      STATE_BUFFER_FLUSHING | STATE_BUFFER_FORCE_FLUSHING;

    if ((_dev_state->state & state_mask) == STATE_BUFFER_FLUSHING) {
        return;
    }

    uint16_vec2_t * const tv_resolution =
      &_dev_state->tv_resolution;
    const uint16_vec2_t * const vdp2_tv_resolution =
      &_state_vdp2()->tv.resolution;

    if ((tv_resolution->x != vdp2_tv_resolution->x) ||
        (tv_resolution->y != vdp2_tv_resolution->y)) {
        *tv_resolution = *vdp2_tv_resolution;

        uint16_t cols;
        uint16_t rows;

        _cons_dimensions_calculate(&cols, &rows);

        __cons_resize(cols, rows);

        _default_map_set();
    }
}

static void
_shared_puts(const char *buffer)
{
    if (_dev_state == NULL) {
        return;
    }

    if ((_dev_state->state & STATE_INITIALIZED) != STATE_INITIALIZED) {
        return;
    }

    _shared_test();

    /* Straight to the console: fputs() gave it the same characters, one call through the FILE each (#942) */
    __cons_puts(buffer);
}

static void
_shared_printf(const char *format, va_list ap)
{
    if (_dev_state == NULL) {
        return;
    }

    if ((_dev_state->state & STATE_INITIALIZED) != STATE_INITIALIZED) {
        return;
    }

    _shared_test();

    (void)vfprintf(&_dev_state->file, format, ap);
}

static void
_shared_font_load(void)
{
    if (_dev_state == NULL) {
        return;
    }

    if ((_dev_state->state & STATE_INITIALIZED) != STATE_INITIALIZED) {
        return;
    }

    const dbgio_vdp2_t * const params = &_dev_state->params;

    const vdp2_scrn_cell_format_t * const cell_format =
      params->cell_format;

    // The default font with a colour behind its text (#445) is its glyphs' 0 bits on DEFAULT_BACKGROUND_ENTRY in
    // place of entry 0, the transparent code (p. 57), and that entry holding the colour. Glyph '\0', every cell
    // nothing was written to, stays transparent.
    const bool background = _dev_state->default_params && _background.opaque;

    dbgio_font_t font = *params->font;

    if (background) {
        font.bg_pal = DEFAULT_BACKGROUND_ENTRY;
    }

    __dbgio_font_1bpp_4bpp_decompress(&font, (void *)cell_format->cpd_base);
    //ok, 04-12-2026

    // The colours and the pattern names were worked out for the mode dbgio started in (#355).
    assert((vdp2_cram_mode_get() == _dev_state->cram_mode) ||
      !"dbgio: the colour RAM mode changed after dbgio started: set the mode first (dbgio.h)");

    if (_dev_state->cram_mode == VDP2_CRAM_MODE_2) {
        // A long word an entry in mode 2 (Figure 3.9, p. 44): libyaul copied the words as they are, two to an
        // entry, so NBG3's colours were the words' pairs.
        volatile uint32_t * const cram = (volatile uint32_t *)cell_format->palette_base;

        for (size_t i = 0; i < (params->font->pal_size / sizeof(uint16_t)); i++) {
            const uint16_t colour = (background && (i == DEFAULT_BACKGROUND_ENTRY)) ?
              _background.colour.raw : params->font->pal[i];
            const uint32_t red = colour & RGB1555_CHANNEL_MASK;
            const uint32_t green = (colour >> RGB1555_GREEN_SHIFT) & RGB1555_CHANNEL_MASK;
            const uint32_t blue = (colour >> RGB1555_BLUE_SHIFT) & RGB1555_CHANNEL_MASK;

            cram[i] = (((colour & RGB1555_MSB) != 0) ? RGB888_CC : 0) |
              (blue << (RGB888_BLUE_SHIFT + RGB888_CHANNEL_SHIFT)) |
              (green << (RGB888_GREEN_SHIFT + RGB888_CHANNEL_SHIFT)) |
              (red << RGB888_CHANNEL_SHIFT);
        }
    } else {
        (void)memcpy((void *)cell_format->palette_base, params->font->pal,
          params->font->pal_size);

        if (background) {
            volatile uint16_t * const cram = (volatile uint16_t *)cell_format->palette_base;

            cram[DEFAULT_BACKGROUND_ENTRY] = _background.colour.raw;
        }
    }
}

static void
_shared_display_set(bool display)
{
    if (_dev_state == NULL) {
        return;
    }

    vdp2_scrn_disp_t disp;

    switch (_dev_state->params.cell_format->scroll_screen) {
    case VDP2_SCRN_NBG1:
        disp = VDP2_SCRN_DISPTP_NBG1;
        break;
    case VDP2_SCRN_NBG2:
        disp = VDP2_SCRN_DISPTP_NBG2;
        break;
    case VDP2_SCRN_NBG3:
        disp = VDP2_SCRN_DISPTP_NBG3;
        break;
    default:
    case VDP2_SCRN_NBG0:
        disp = VDP2_SCRN_DISPTP_NBG0;
        break;
    }

    vdp2_scrn_disp_t disp_mask;
    disp_mask = vdp2_scrn_display_get();

    if (display) {
        disp_mask |= disp;
    } else {
        disp_mask &= ~disp;
    }

    vdp2_scrn_display_set(disp_mask);
}

#include "vdp2.inc"
#include "vdp2-async.inc"

/* For vdp2/usage.h (#388): the VDP2 VRAM the default parameters take while
 * they are started, [first, end) as CPU addresses, DBGIO_VDP2_DEFAULT_BANK's
 * last dbgio_vdp2_default_size() bytes. false when they aren't */
bool
__dbgio_vdp2_default_vram_get(uintptr_t *first, uintptr_t *end)
{
    if (!_reads_owned) {
        return false;
    }

    *end = VDP2_VRAM_ADDR(DBGIO_VDP2_DEFAULT_BANK + 1, 0);
    *first = *end - dbgio_vdp2_default_size();

    return true;
}

/* For vdp2/usage.h (#388): the default parameters' colours while they are
 * started, in the colour RAM mode in force, as _cram_overlaps looks for them.
 * false when they aren't */
bool
__dbgio_vdp2_default_cram_get(vdp2_cram_t *first, vdp2_cram_t *end)
{
    if (!_reads_owned) {
        return false;
    }

    const vdp2_cram_mode_t mode = vdp2_cram_mode_get();

    *first = _default_palette_base(mode);
    *end = *first + (DBGIO_VDP2_DEFAULT_COLOURS * _cram_entry_bytes(mode));

    return true;
}

/* For vdp2/usage.h (#388): what a library told dbgio_vdp2_cram_claim last,
 * empty when it told nothing */
void
__dbgio_vdp2_cram_claim_get(dbgio_vdp2_cram_user_t user, vdp2_cram_t *first, vdp2_cram_t *end)
{
    assert(user < DBGIO_VDP2_CRAM_USERS);

    *first = _cram_claims[user].first;
    *end = _cram_claims[user].end;
}
