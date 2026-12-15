/**
 *    Name:         vdp2_vram_tables.c
 *    Description:  The tables the VDP2 reads from its VRAM, written by the CPU from the caller's values: the two
 *                  rotation parameter tables kept in the caller's memory, a coefficient table, and the back
 *                  screen's single colour at an address with BKTA pointing at it (#581)
 *    Version:      0.2.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *                  15-12-2026 (0.2.0: __vdp2_scrn_rotation_tables_get, for vdp_frame's transfer, #804)
 *    Author:       Sebastian Toyos
 *
 *    Each value of these tables is a longword the VDP2 reads (ST-058-R2 6.3, Figures 6.2 and 6.3; 6.4, Figure 6.7),
 *    and each goes to VRAM as two word writes, its high word first: VRAM takes the CPU's word writes (ST-058-R2 1.2,
 *    p. 3), and a table at an address that is a multiple of 2 but not of 4 is written whole, where one longword
 *    write would stop the SH-2 with an address error (SH7604 Hardware Manual 2.2.2, p. 18: a longword at a multiple
 *    of 4). What the values are is the caller's: these calls write them as given, and when.
 *
 *    The rotation parameter tables are kept in the caller's memory, and copied to VRAM when the caller asks
 *    (vdp2_scrn_rotation_tables_sync), as Janus's back screen buffer is (vdp2_scrn_back_sync): a caller that
 *    changes its tables every frame asks at each V-blank-in. Their place is kept in this file, not in Janus's VDP2
 *    state (vdp-internal.h), so the PC builds it beside the shadow alone (sdk/tests/sgl_registers.py). vdp_frame's
 *    V-blank-in reads them here and has the SCU copy them in the registers' transfer instead (#804).
 */

#include <assert.h>
#include <stddef.h>

#include <gamemath/color/rgb1555.h>

#include <vdp2/fields.h>
#include <vdp2/scrn.h>

#include "vdp-internal.h"

#define VDP2_VRAM_TABLES_LONG_BYTES     4
#define VDP2_VRAM_TABLES_WORD_BYTES     2
#define VDP2_VRAM_TABLES_COUNT          2   /* rotation parameters A and B */
#define VDP2_VRAM_TABLES_WORD_MASK      0xFFFFUL
#define VDP2_VRAM_TABLES_HIGH_SHIFT     16  /* a longword's high word, or a register pair's first */

static vdp2_vram_t _rotation_vram;
static const vdp2_scrn_rotation_table_t *_rotation_tables;

static void
_longs_write(uint32_t address, const uint32_t *longs, uint32_t count)
{
    for (uint32_t k = 0; k < count; k++) {
        const uint32_t value = longs[k];

        __vdp2_bus_write16(address, (uint16_t)(value >> VDP2_VRAM_TABLES_HIGH_SHIFT));
        __vdp2_bus_write16(address + VDP2_VRAM_TABLES_WORD_BYTES, (uint16_t)(value & VDP2_VRAM_TABLES_WORD_MASK));
        address += VDP2_VRAM_TABLES_LONG_BYTES;
    }
}

void
vdp2_scrn_rotation_tables_set(vdp2_vram_t vram, const vdp2_scrn_rotation_table_t *tables)
{
    _rotation_vram = vram;
    _rotation_tables = tables;
}

/* The tables and their place, for vdp_frame.c's transfer at the V-blank-in (#804): NULL when there are none. */
const vdp2_scrn_rotation_table_t *
__vdp2_scrn_rotation_tables_get(vdp2_vram_t *vram)
{
    *vram = _rotation_vram;

    return _rotation_tables;
}

void
vdp2_scrn_rotation_tables_sync(void)
{
    if (_rotation_tables == NULL) {
        return;
    }

    for (uint32_t t = 0; t < VDP2_VRAM_TABLES_COUNT; t++) {
        _longs_write((uint32_t)_rotation_vram + t * VDP2_FIELDS_RPT_B_OFFSET, _rotation_tables[t],
          VDP2_FIELDS_RPT_LONGS);
    }
}

void
vdp2_scrn_coeff_table_write(vdp2_vram_t vram, const uint32_t *coefficients, uint32_t count)
{
    assert((coefficients != NULL) || (count == 0));

    _longs_write((uint32_t)vram, coefficients, count);
}

void
vdp2_scrn_back_color_address_set(uint32_t address, rgb1555_t color)
{
    const uint32_t words = vdp2_fields_word_address(address);

    /* BKTAU's bit 15 is BKCLMD, 0 for one colour (ST-058-R2 7.2, p. 176): the address in words is a logical shift,
     * so its bit 31 is always 0. */
    __vdp2_bus_write16(address, color.raw);
    vdp2_regs_word_set(BKTAU, (uint16_t)(words >> VDP2_VRAM_TABLES_HIGH_SHIFT));
    vdp2_regs_word_set(BKTAL, (uint16_t)(words & VDP2_VRAM_TABLES_WORD_MASK));
}
