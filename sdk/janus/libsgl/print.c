/**
 *    Name:         print.c
 *    Description:  SGL's print module (#933), from spec/sgl/print.md: slCurColor and slDec2Hex, the two functions of it
 *                  spec/sgl/interface.json has
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    slDec2Hex is gamemath's uint32_digits_decimal (gamemath/uint32.h). slCurColor chooses the palette of what slPrint
 *    writes, and slPrint isn't in the interface (no sample of SaturnRingLib's calls it, and print.md has no rule for
 *    it), so what it chooses is kept for it here and nothing reads it. That is all SGL's does: "It changes no register
 *    and nothing in VDP2 VRAM itself" (print.md, slCurColor, #250).
 */

#include <stdint.h>

#include <gamemath/uint32.h>

#include "sgl_internal.h"

#include "include/sl_def.h"

/* The 4 low bits are the palette number of slPrint's pattern names (print.md: 15 and FFFFH gave F082, 10H and 100H
 * 0082). */
#define SGL_PRINT_PALETTE_MASK	0x000F

uint16_t _sgl_print_palette;

void
slCurColor(uint16_t color)
{
	_sgl_print_palette = color & SGL_PRINT_PALETTE_MASK;
}

/* The argument's hexadecimal digits read as decimal ones, those above 9 too: 7BH gives 51H (7 * 10 + 11), FFH A5H and
 * 80000000H 04C4B400H (print.md's 20 values). //? Bits 16 to 30 weren't in print.md's sweep: the same rule. */
uint32_t
slDec2Hex(uint32_t digits)
{
	return uint32_digits_decimal(digits);
}
