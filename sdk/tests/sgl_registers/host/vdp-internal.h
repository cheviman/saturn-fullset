/**
 *    Name:         vdp-internal.h
 *    Description:  Stands in for Janus's vdp-internal.h when sgl_registers.py builds libsgl's scroll.c on the PC
 *                  with the Janus setters it calls (#571): libsgl's copy of the registers is Janus's shadow, so the
 *                  shadow here is the test's, between its guard words (sgl_internal.h), and a setter that writes
 *                  outside it is caught as libsgl's own writes are.
 *    Version:      0.2.1
 *    Created:      08-12-2026
 *    Modified:     08-12-2026 (0.2.0: Janus's register-level calls and its writes to the bus, #581)
 *                  13-12-2026 (0.2.1: vdp2_ioregs_t's layout is the Saturn's on every compiler, #742)
 *    Author:       Sebastian Toyos
 *
 *    The setters reach only the shadow, by name, as in sdk/tests/vdp2/host/vdp-internal.h, whose other stubs
 *    (assert.h, gamemath/fix16.h, scu/map.h) the test takes from there. vdp2_ioregs_t had an unnamed 16-bit field,
 *    which MinGW's and MSVC's bit-field rule laid out apart (296 bytes); since #742 it is a named field and
 *    vdp2/map.h checks the size and every offset on any compiler. The test still builds with -mno-ms-bitfields, and
 *    the size check below stays.
 */

#ifndef SGL_REGISTERS_VDP_INTERNAL_H
#define SGL_REGISTERS_VDP_INTERNAL_H

#include <stdint.h>

#include <vdp2/map.h>
#include <vdp2/scrn.h>

#include <scu/map.h>

#include "sgl_internal.h"

_Static_assert(sizeof(vdp2_ioregs_t) == SGL_VDP2_REG_COUNT * sizeof(uint16_t),
    "the PC's vdp2_ioregs_t is the Saturn's 288 bytes, the copy sgl_internal.h places between the guards");

// The shadow alone: the setters the test links reach nothing else of Janus's VDP2 state.
struct state_vdp2 {
	vdp2_ioregs_t shadow_regs;
};

// Janus's accessor: the state at the test's copy, between the guards (the memory is aligned for vdp2_ioregs_t's
// 32-bit members by the test).
static inline struct state_vdp2 *
_state_vdp2(void)
{
	return (struct state_vdp2 *)(void *)_sgl_vdp2_words;
}

// Janus's register by its offset (vdp2_regs.c, #581): the Saturn's word, which the PC keeps where sgl_internal.h's
// table says, as libsgl's own reads find it.
static inline uint16_t *
__vdp2_regs_word(uint32_t offset)
{
	return _sgl_vdp2_reg(offset);
}

// Janus's write of a word to the bus (vdp2_vram_tables.c, #581): the test's array of VDP2 VRAM, where libsgl's own
// writes go, and a difference outside it.
static inline void
__vdp2_bus_write16(uint32_t address, uint16_t value)
{
	_sgl_host_write16(address, value);
}

#endif
