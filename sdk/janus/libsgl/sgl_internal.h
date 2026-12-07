/**
 *    Name:         sgl_internal.h
 *    Description:  What libsgl's modules share (#18): the system state slInitSystem sets and SGL's copy of VDP2's
 *                  registers, from spec/sgl/system.md
 *    Version:      0.4.0
 *    Created:      28-11-2026
 *    Modified:     07-12-2026 (0.4.0: the copy between guard words on the PC, the rotation tables' copy, #521)
 *    Author:       Sebastian Toyos
 *
 *    SGL keeps a copy of VDP2's registers 0x000 to 0x11E and writes it to VDP2 in the transfer after
 *    V-blank-in, once each SynchConst V-blank-ins (system.md, "One frame with nothing drawn", VDP2_RAMCTL;
 *    spec/README.md, round 2: every function that changes VDP2's registers changes this copy, never VDP2
 *    during the call). Two of its words are variables a program names: VDP2_EXTEN at 0x002 and VDP2_RAMCTL at
 *    0x00E (#257). So the copy is libsgl's own object, and the V-blank-in after each slSynch hands it to
 *    Janus's shadow of the registers, which Janus's handler commits in that same V-blank-in (system.c).
 */

#ifndef _JANUS_SGL_INTERNAL_H_
#define _JANUS_SGL_INTERNAL_H_

#include <stdbool.h>
#include <stdint.h>

#include "include/sl_def.h"

/* The registers the frame writes: 0x000 to 0x11E (system.md). */
#define SGL_VDP2_REG_COUNT	144

#ifdef SGL_HOST_TEST
/* sdk/tests/sgl_registers.py builds the register functions on the PC and checks them against spec/'s records. The
 * copy sits between two guards of 200H bytes there, which the test checks after each call: libsgl writes nothing
 * outside its copy (#521). */
#define SGL_HOST_GUARD_WORDS	0x100
extern uint16_t _sgl_host_vdp2_memory[SGL_HOST_GUARD_WORDS + SGL_VDP2_REG_COUNT + SGL_HOST_GUARD_WORDS];
#define _sgl_vdp2_copy		(&_sgl_host_vdp2_memory[SGL_HOST_GUARD_WORDS])
#else
extern uint16_t _sgl_vdp2_copy[SGL_VDP2_REG_COUNT];
#endif

/* SGL's copy of the two rotation parameter tables, which every V-blank-in takes to VDP2 VRAM (scroll.md,
 * slRparaInitSet): scroll.c. slInitSystem starts it from the 0xE0 bytes it left at address, where RPTA points (table
 * A at 0 and B at 80H, big-endian as in VRAM); _sgl_rotation_commit writes both tables where they go. */
void _sgl_rotation_init(uint32_t address, const uint8_t *tables);
void _sgl_rotation_commit(void);

#ifdef SGL_HOST_TEST
#include "sgl_host_map.h"	/* the register offsets of Janus's vdp2/map.h, written by the test */

/* A word written to the bus at a Saturn address: the test's array there, the address itself on the Saturn. */
void _sgl_host_write16(uint32_t address, uint16_t value);

static inline void
_sgl_bus_write16(uint32_t address, uint16_t value)
{
	_sgl_host_write16(address, value);
}
#else
#include <vdp.h>

static inline void
_sgl_bus_write16(uint32_t address, uint16_t value)
{
	*(volatile uint16_t *)address = value;
}
#endif

/* A register of SGL's copy by its byte offset (Janus's vdp2/map.h names: TVMD, BGON...). */
static inline uint16_t *
_sgl_vdp2_reg(uint32_t offset)
{
	return &_sgl_vdp2_copy[offset >> 1];
}

typedef struct {
	uint16_t tv;			/* slInitSystem's first argument */
	TEXTURE *textures;		/* its second: kept, not copied (system.md, "The texture table") */
	int8_t frames;			/* its third */
	bool dynamic_frame;		/* slDynamicFrame's last argument */
	uint16_t width;			/* the display's size the tv mode gives */
	uint16_t height;
	FIXED screen_dist;		/* the distance slPerspective last left, which slSynch puts back (#257) */
	volatile bool commit_due;	/* slSynch asked for the copy at the next V-blank-in */
	volatile uint32_t vblank_in_count;
	volatile uint32_t vblank_out_count;
} sgl_system_t;

extern sgl_system_t _sgl_system;

/* The variables SaturnRingLib declares itself (system.md, #257). */
extern uint8_t SynchConst;
extern int8_t SynchCount;
extern FIXED MsScreenDist;

#endif /* _JANUS_SGL_INTERNAL_H_ */
