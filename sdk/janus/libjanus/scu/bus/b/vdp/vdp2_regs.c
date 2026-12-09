/*
 * Copyright (c) Israel Jacquez
 * See LICENSE for details.
 *
 * Israel Jacquez <mrkotfw@gmail.com>
 */

#include <assert.h>

#include "vdp-internal.h"

vdp2_ioregs_t *
vdp2_regs_get(void)
{
    return &_state_vdp2()->shadow_regs;
}

vdp2_ioregs_t
vdp2_regs_copy_get(void)
{
    return _state_vdp2()->shadow_regs;
}

/* Register-level access to the shadow (#581, Sebastian Toyos, 08-12-2026): vdp2/map.h says what each call does. The
 * registers are write-only 16-bit words at 180000H to 18011EH (ST-058-R2 16.1, p. 296-314), so a change under a
 * mask is the shadow's, which holds the whole word. //ok, 08-12-2026 */

#define VDP2_REGS_BYTE_BITS         8
#define VDP2_REGS_BYTE_MASK         0x00FFU
#define VDP2_REGS_WORD_BITS         16

/* A register's offset: even, in the block. */
#define VDP2_REGS_WORD_OFFSET(offset) ((((offset) & 1) == 0) && ((offset) < VDP2_REGS_BYTES))

uint16_t
vdp2_regs_word_get(uint32_t offset)
{
    assert(VDP2_REGS_WORD_OFFSET(offset));

    return *__vdp2_regs_word(offset);
}

void
vdp2_regs_word_set(uint32_t offset, uint16_t value)
{
    assert(VDP2_REGS_WORD_OFFSET(offset));

    *__vdp2_regs_word(offset) = value;
}

void
vdp2_regs_bits_set(uint32_t offset, uint16_t mask, uint16_t value)
{
    assert(VDP2_REGS_WORD_OFFSET(offset));

    uint16_t * const word = __vdp2_regs_word(offset);

    *word = (uint16_t)((*word & ~mask) | (value & mask));
}

void
vdp2_regs_byte_bits_set(uint32_t offset, uint8_t mask, uint8_t value)
{
    assert(offset < VDP2_REGS_BYTES);

    /* The even byte is the word's high one: the SH-2 is big-endian (SH7604 Hardware Manual 2.2.2, p. 18). */
    const uint32_t shift = ((offset & 1) == 0) ? VDP2_REGS_BYTE_BITS : 0;

    vdp2_regs_bits_set(offset & ~1UL, (uint16_t)(((uint32_t)mask & VDP2_REGS_BYTE_MASK) << shift),
      (uint16_t)(((uint32_t)value & VDP2_REGS_BYTE_MASK) << shift));
}

void
vdp2_regs_byte_set(uint32_t offset, uint8_t value)
{
    vdp2_regs_byte_bits_set(offset, (uint8_t)VDP2_REGS_BYTE_MASK, value);
}

/* A field from its value (#613, Sebastian Toyos, 09-12-2026): the field's bits moved to its place are the mask, and
 * the value's bits past them aren't written. //ok, 09-12-2026 */
void
vdp2_regs_field_set(uint32_t offset, uint16_t field, uint32_t shift, uint32_t value)
{
    assert(shift < VDP2_REGS_WORD_BITS);

    vdp2_regs_bits_set(offset, (uint16_t)((uint32_t)field << shift), (uint16_t)(value << shift));
}

void
vdp2_regs_field_bits_set(uint32_t offset, uint16_t field, uint16_t bits, uint16_t value)
{
    vdp2_regs_bits_set(offset, (uint16_t)(field & bits), value);
}

bool
vdp2_regs_number_byte_bits_set(uint32_t base, int32_t first, int32_t last, int32_t number, uint8_t mask,
  uint8_t value)
{
    assert(VDP2_REGS_WORD_OFFSET(base));

    if ((number < first) || (number > last)) {
        return false;
    }

    vdp2_regs_byte_bits_set((uint32_t)((int32_t)base + number), mask, value);

    return true;
}

void
vdp2_regs_write_now(uint32_t offset)
{
    assert(VDP2_REGS_WORD_OFFSET(offset));

    volatile uint16_t * const vdp2_regs = (volatile uint16_t *)VDP2_IOREG_BASE;

    vdp2_regs[offset >> 1] = *__vdp2_regs_word(offset);
}
