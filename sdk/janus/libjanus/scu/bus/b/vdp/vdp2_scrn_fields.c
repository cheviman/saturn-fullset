/**
 *    Name:         vdp2_scrn_fields.c
 *    Description:  A scroll screen's fields written alone in the shadow from values as the manual codes them
 *                  (vdp2/scrn_fields.h, #613); its maps, pattern name control and bit map from addresses, and a
 *                  bank's use (#614); the rotation parameter tables, their address and a coefficient table (#615)
 *    Version:      0.4.0
 *    Created:      09-12-2026
 *    Modified:     09-12-2026 (0.2.0: maps, pages, bit maps and the rotation banks, #614),
 *                  09-12-2026 (0.3.0: the rotation parameter tables, RPTA and the coefficient table, #615)
 *                  15-12-2026 (0.4.0: vdp2_scrn_rotation_matrix_center_set, the translation from a center kept
 *                  apart from the table, #825)
 *    Author:       Sebastian Toyos
 *
 *    Each call reads the field's place from vdp2/fields.h and writes it through the register-level calls of
 *    vdp2/map.h (vdp2_regs.c), so the PC builds it beside the shadow alone (sdk/tests/sgl_registers.py,
 *    sdk/tests/vdp2).
 */

#include <assert.h>

#include <vdp2/fields.h>
#include <vdp2/map.h>
#include <vdp2/scrn_fields.h>

#include "vdp-internal.h"

/* The screens CHCTLA and CHCTLB hold, numbered as vdp2/fields.h numbers them. //ok, 09-12-2026 */
static uint32_t
_char_screen(vdp2_scrn_t scroll_screen)
{
    switch (scroll_screen) {
    case VDP2_SCRN_NBG0:
        return 0;
    case VDP2_SCRN_NBG1:
        return 1;
    case VDP2_SCRN_NBG2:
        return 2;
    case VDP2_SCRN_NBG3:
        return 3;
    case VDP2_SCRN_RBG0:
        return VDP2_FIELDS_SCREEN_RBG0;
    default:
        assert(!"vdp2_scrn_char_control_set: CHCTLA and CHCTLB hold NBG0 to NBG3 and RBG0 (ST-058-R2 4.5, p. 60)");
        return 0;
    }
}

/* The character control register that holds a screen's fields. //ok, 09-12-2026 */
static uint32_t
_chctl(uint32_t screen)
{
    return vdp2_fields_char_control_in_b(screen) ? CHCTLB : CHCTLA;
}

void
vdp2_scrn_char_control_set(vdp2_scrn_t scroll_screen, uint32_t control)
{
    const uint32_t screen = _char_screen(scroll_screen);
    uint16_t field;
    const uint16_t value = vdp2_fields_char_control(screen, control, &field);

    vdp2_regs_bits_set(_chctl(screen), field, value);
}

/* The registers of a screen the map, pattern name and bit map calls write (#614): its number in vdp2/fields.h, its
 * pattern name control register, its first map register and how many planes it has (four for NBG0 to NBG3, 16 for
 * a rotation parameter's), and its map offset field (ST-058-R2 4.6 and 4.8, p. 76-89). VDP2_SCRN_RBG0 is rotation
 * parameter A's. //ok, 09-12-2026 */
typedef struct {
    uint32_t screen;
    uint32_t pnc;
    uint32_t map;
    uint32_t planes;
    uint32_t offset;
    uint32_t offset_shift;
} _screen_regs_t;

#define _NBG_PLANES         4
#define _ROTATION_PLANES    16
#define _NBG_MAP_BYTES      4   /* MPABNx and MPCDNx */
#define _PNC_BYTES          2   /* PNCN0 to PNCN3, one word each */

static _screen_regs_t
_screen_regs(vdp2_scrn_t scroll_screen)
{
    _screen_regs_t regs = { 0, PNCN0, MPABN0, _NBG_PLANES, MPOFN, VDP2_FIELDS_MPOFN_SHIFT(0) };

    switch (scroll_screen) {
    case VDP2_SCRN_NBG3:
        regs.screen++;
        /* Falls through */
    case VDP2_SCRN_NBG2:
        regs.screen++;
        /* Falls through */
    case VDP2_SCRN_NBG1:
        regs.screen++;
        /* Falls through */
    case VDP2_SCRN_NBG0:
        regs.pnc += regs.screen * _PNC_BYTES;
        regs.map += regs.screen * _NBG_MAP_BYTES;
        regs.offset_shift = VDP2_FIELDS_MPOFN_SHIFT(regs.screen);
        break;
    case VDP2_SCRN_RBG0:
    case VDP2_SCRN_RBG0_PA:
    case VDP2_SCRN_RBG0_PB:
        regs.screen = VDP2_FIELDS_SCREEN_RBG0;
        regs.pnc = PNCR;
        regs.planes = _ROTATION_PLANES;
        regs.offset = MPOFR;
        regs.map = (scroll_screen == VDP2_SCRN_RBG0_PB) ? MPABRB : MPABRA;
        regs.offset_shift = (scroll_screen == VDP2_SCRN_RBG0_PB) ? VDP2_FIELDS_MPOFR_RB_SHIFT :
          VDP2_FIELDS_MPOFR_RA_SHIFT;
        break;
    default:
        assert(!"vdp2/scrn_fields.h: a scroll screen these calls don't take (NBG0 to NBG3, RBG0, RBG0_PA, RBG0_PB)");
        break;
    }

    return regs;
}

/* A screen's character control as the shadow holds it, laid out as NBG0's byte. */
static uint32_t
_char_control_get(uint32_t screen)
{
    return vdp2_fields_char_control_get(screen, vdp2_regs_word_get(_chctl(screen)));
}

/* The page size the shadow gives the screen: its pattern name data size and character size (Table 4.8, p. 84). */
static uint32_t
_page_shift(const _screen_regs_t *regs)
{
    return vdp2_fields_page_shift((vdp2_regs_word_get(regs->pnc) & VDP2_FIELDS_PNC_1WORD) == 0,
      (_char_control_get(regs->screen) & VDP2_FIELDS_CHCTL_CHSZ) != 0);
}

/* The planes two to a register, written whole, and the map offset of the first plane's page. */
static void
_map_pages_set(const _screen_regs_t *regs, const uint32_t *pages)
{
    for (uint32_t k = 0; k < regs->planes; k += 2) {
        vdp2_regs_word_set(regs->map + k, vdp2_fields_plane_pair(pages[k], pages[k + 1]));
    }

    vdp2_regs_field_set(regs->offset, VDP2_FIELDS_MAP_OFFSET_MASK, regs->offset_shift,
      vdp2_fields_map_offset(pages[0]));
}

void
vdp2_scrn_map_planes_set(vdp2_scrn_t scroll_screen, const vdp2_vram_t *planes)
{
    const _screen_regs_t regs = _screen_regs(scroll_screen);
    const uint32_t page_shift = _page_shift(&regs);
    uint32_t pages[_ROTATION_PLANES];

    for (uint32_t k = 0; k < regs.planes; k++) {
        pages[k] = vdp2_fields_page_number(vdp2_fields_vram_place((uint32_t)planes[k]), page_shift);
    }

    _map_pages_set(&regs, pages);
}

void
vdp2_scrn_map_units_set(vdp2_scrn_t scroll_screen, const uint8_t *units)
{
    const _screen_regs_t regs = _screen_regs(scroll_screen);
    const uint32_t page_shift = _page_shift(&regs);
    uint32_t pages[_ROTATION_PLANES];

    for (uint32_t k = 0; k < regs.planes; k++) {
        pages[k] = vdp2_fields_page_number(vdp2_fields_map_unit_place(units[k]), page_shift);
    }

    _map_pages_set(&regs, pages);
}

void
vdp2_scrn_pnc_set(vdp2_scrn_t scroll_screen, uint16_t control, vdp2_vram_t cells, vdp2_cram_t colors)
{
    const _screen_regs_t regs = _screen_regs(scroll_screen);
    uint16_t pnc = (uint16_t)(control & VDP2_FIELDS_PNC_CONTROL);

    if ((control & VDP2_FIELDS_PNC_1WORD) != 0) {
        const uint32_t chctl = _char_control_get(regs.screen);
        const bool four_bytes = vdp2_fields_crmd_four_bytes(vdp2_regs_word_get(RAMCTL));

        pnc |= vdp2_fields_pnc_supplement(vdp2_fields_character_number(vdp2_fields_vram_place((uint32_t)cells)),
          vdp2_fields_palette_number((uint32_t)colors, four_bytes), (chctl & VDP2_FIELDS_CHCTL_CHSZ) != 0,
          (control & VDP2_FIELDS_PNC_CNSM) != 0, (chctl & VDP2_FIELDS_CHCTL_CHCN) == 0);
    }

    vdp2_regs_word_set(regs.pnc, pnc);
}

/* The screens with bit maps: NBG0, NBG1 and RBG0 (ST-058-R2 4.9, p. 93). */
static _screen_regs_t
_bitmap_regs(vdp2_scrn_t scroll_screen)
{
    assert(((scroll_screen & (VDP2_SCRN_NBG2 | VDP2_SCRN_NBG3)) == 0) &&
      "vdp2/scrn_fields.h: NBG0, NBG1 and RBG0 have bit maps (ST-058-R2 4.9, p. 93)");

    return _screen_regs(scroll_screen);
}

void
vdp2_scrn_bitmap_control_set(vdp2_scrn_t scroll_screen, uint32_t control)
{
    const _screen_regs_t regs = _bitmap_regs(scroll_screen);
    uint16_t field;
    const uint16_t bits = vdp2_fields_char_control(regs.screen, VDP2_FIELDS_CHCTL_BITMAP, &field);
    const uint16_t value = vdp2_fields_char_control(regs.screen, control, &field);

    vdp2_regs_bits_set(_chctl(regs.screen), bits, value);
}

void
vdp2_scrn_bitmap_map_offset_set(vdp2_scrn_t scroll_screen, vdp2_vram_t bitmap)
{
    const _screen_regs_t regs = _bitmap_regs(scroll_screen);

    vdp2_regs_field_set(regs.offset, VDP2_FIELDS_MAP_OFFSET_MASK, regs.offset_shift,
      vdp2_fields_bitmap_map_offset(vdp2_fields_vram_place((uint32_t)bitmap)));
}

void
vdp2_scrn_rotation_bank_set(vdp2_vram_t address, vdp2_vram_usage_type_t usage, vdp2_scrn_bank_policy_t policy)
{
    uint16_t ramctl = vdp2_regs_word_get(RAMCTL);

    if (policy == VDP2_SCRN_BANK_MOVE) {
        for (uint32_t bank = 0; bank < VDP2_FIELDS_BANK_COUNT; bank++) {
            if (vdp2_fields_rdbs_get(ramctl, bank) == (uint32_t)usage) {
                ramctl = vdp2_fields_rdbs_set(ramctl, bank, VDP2_FIELDS_RDBS_UNUSED);
            }
        }
    }

    vdp2_regs_word_set(RAMCTL, vdp2_fields_rdbs_set(ramctl,
      vdp2_fields_vram_bank(vdp2_fields_vram_place((uint32_t)address)), (uint32_t)usage));
}

#define _BYTE_BITS          8
#define _LONG_BYTES         4
#define _FIX16_ONE          0x00010000  /* 1.0 */

void
vdp2_scrn_rotation_table_read(vdp2_scrn_rotation_table_t table, const uint8_t *bytes)
{
    for (uint32_t k = 0; k < VDP2_FIELDS_RPT_LONGS; k++) {
        uint32_t value = 0;

        for (uint32_t b = 0; b < _LONG_BYTES; b++) {
            value = (value << _BYTE_BITS) | bytes[(k * _LONG_BYTES) + b];
        }
        table[k] = value;
    }
}

void
vdp2_scrn_rotation_table_init(vdp2_scrn_rotation_table_t table, uint32_t width, uint32_t height, fix16_t distance)
{
    const uint32_t middle = vdp2_fields_rpt_pair(width / 2, height / 2);
    const uint32_t depth = vdp2_fields_rpt_pair((uint32_t)distance >> VDP2_FIELDS_RPT_HIGH_SHIFT, 0);

    for (uint32_t k = 0; k < VDP2_FIELDS_RPT_KAST; k++) {
        table[k] = 0;
    }
    table[VDP2_FIELDS_RPT_DYST] = _FIX16_ONE;
    table[VDP2_FIELDS_RPT_DX] = _FIX16_ONE;
    table[VDP2_FIELDS_RPT_A] = _FIX16_ONE;
    table[VDP2_FIELDS_RPT_E] = _FIX16_ONE;
    table[VDP2_FIELDS_RPT_KX] = _FIX16_ONE;
    table[VDP2_FIELDS_RPT_KY] = _FIX16_ONE;
    table[VDP2_FIELDS_RPT_PX_PY] = middle;
    table[VDP2_FIELDS_RPT_CX_CY] = middle;
    table[VDP2_FIELDS_RPT_PZ] = depth;
    table[VDP2_FIELDS_RPT_CZ] = depth;
}

void
vdp2_scrn_rotation_table_address_set(vdp2_vram_t address)
{
    const uint32_t words = vdp2_fields_word_address(vdp2_fields_vram_place((uint32_t)address));

    vdp2_regs_bits_set(RPTAU, VDP2_FIELDS_RPTAU_MASK, (uint16_t)(words >> VDP2_FIELDS_RPT_HIGH_SHIFT));
    vdp2_regs_bits_set(RPTAL, VDP2_FIELDS_RPTAL_MASK, (uint16_t)words);
}

void
vdp2_scrn_rotation_matrix_set(vdp2_scrn_rotation_table_t table, const fix16_t rows[2][3], fix16_t x, fix16_t y)
{
    vdp2_scrn_rotation_matrix_center_set(table, rows, x, y, table[VDP2_FIELDS_RPT_CX_CY]);
}

void
vdp2_scrn_rotation_matrix_center_set(vdp2_scrn_rotation_table_t table, const fix16_t rows[2][3], fix16_t x,
    fix16_t y, uint32_t center)
{
    const int32_t cx = (int16_t)(center >> VDP2_FIELDS_RPT_HIGH_SHIFT);
    const int32_t cy = (int16_t)(center & VDP2_FIELDS_RPT_WORD_MASK);

    table[VDP2_FIELDS_RPT_A] = (uint32_t)rows[0][0];
    table[VDP2_FIELDS_RPT_B] = (uint32_t)rows[0][1];
    table[VDP2_FIELDS_RPT_C] = (uint32_t)rows[0][2];
    table[VDP2_FIELDS_RPT_D] = (uint32_t)rows[1][0];
    table[VDP2_FIELDS_RPT_E] = (uint32_t)rows[1][1];
    table[VDP2_FIELDS_RPT_F] = (uint32_t)rows[1][2];
    table[VDP2_FIELDS_RPT_MX] = (uint32_t)x - ((uint32_t)cx << VDP2_FIELDS_RPT_HIGH_SHIFT);
    table[VDP2_FIELDS_RPT_MY] = (uint32_t)y - ((uint32_t)cy << VDP2_FIELDS_RPT_HIGH_SHIFT);
}

uint32_t
vdp2_scrn_rotation_coeff_set(vdp2_scrn_t scroll_screen, vdp2_vram_t address, uint16_t control)
{
    const bool b = (scroll_screen == VDP2_SCRN_RBG0_PB);
    const uint32_t ktctl_shift = b ? VDP2_FIELDS_KTCTL_RB_SHIFT : 0;
    const uint32_t ktaof_shift = b ? VDP2_FIELDS_KTAOF_RB_SHIFT : 0;
    const uint32_t number = vdp2_fields_coefficient_number(vdp2_fields_vram_place((uint32_t)address),
      (control & VDP2_FIELDS_KTCTL_KDBS) != 0);

    vdp2_regs_bits_set(KTCTL, (uint16_t)(VDP2_FIELDS_KTCTL_FIELDS << ktctl_shift),
      (uint16_t)((control & VDP2_FIELDS_KTCTL_FIELDS) << ktctl_shift));
    vdp2_regs_bits_set(KTAOF, (uint16_t)(VDP2_FIELDS_KTAOS_MASK << ktaof_shift),
      (uint16_t)(vdp2_fields_ktaos(number) << ktaof_shift));

    return vdp2_fields_kast(number);
}
