/**
 *    Name:         sgl_internal.h
 *    Description:  What libsgl's modules share (#18): the system state slInitSystem sets and SGL's copy of VDP2's
 *                  registers, from spec/sgl/system.md
 *    Version:      0.4.2
 *    Created:      28-11-2026
 *    Modified:     07-12-2026 (0.4.0: the copy between guard words on the PC, the rotation tables' copy, #521)
 *                  07-12-2026 (0.4.1: the tv modes, from system.c, which list.c reads too, #505)
 *                  08-12-2026 (0.4.2: slIntFunction's function in the system state, #547)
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

/* slInitSystem's first argument, bit by bit (system.md's sweep): bit 0 sets TVMD's VRESO 240 lines (TVMD
 * 0010), bit 1 VRESO 256 (0020), bit 2 HRESO 352 (0001), bit 3 HRESO 640 (0002, and SPCTL 000C), bit 4 LSMD
 * double interlace (00C0); bits 5 to 11 change no register. */
#define SGL_TV_VRESO_240	0x0001
#define SGL_TV_VRESO_256	0x0002
#define SGL_TV_HRESO_352	0x0004
#define SGL_TV_HRESO_640	0x0008
#define SGL_TV_INTERLACE	0x0010

/* The modes system.md measured whole (its runs m224, m240tex, m256 and m704), as SaturnRingLib passes them:
 * the bits above. */
#define SGL_TV_320X224		0x0000
#define SGL_TV_320X240		(SGL_TV_VRESO_240)
#define SGL_TV_320X256		(SGL_TV_VRESO_256)
#define SGL_TV_704X480		(SGL_TV_VRESO_240 | SGL_TV_HRESO_352 | SGL_TV_HRESO_640 | SGL_TV_INTERLACE)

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
	void (*volatile int_function)(void);	/* slIntFunction's, or NULL (system.md, #547) */
} sgl_system_t;

extern sgl_system_t _sgl_system;

/* The variables SaturnRingLib declares itself (system.md, #257). */
extern uint8_t SynchConst;
extern int8_t SynchCount;
extern FIXED MsScreenDist;

#endif /* _JANUS_SGL_INTERNAL_H_ */
