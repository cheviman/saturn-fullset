/**
 *    Name:         sgl_internal.h
 *    Description:  What libsgl's modules share (#18): the system state slInitSystem sets and SGL's copy of VDP2's
 *                  registers, from spec/sgl/system.md
 *    Version:      0.7.2
 *    Created:      28-11-2026
 *    Modified:     07-12-2026 (0.4.0: the copy between guard words on the PC, the rotation tables' copy, #521)
 *                  07-12-2026 (0.4.1: the tv modes, from system.c, which list.c reads too, #505)
 *                  08-12-2026 (0.4.2: slIntFunction's function in the system state, #547)
 *                  08-12-2026 (0.5.0: SGL's copy is Janus's register shadow, one image, #571)
 *                  09-12-2026 (0.6.0: the frame's count, wait and V-blank steps are Janus's vdp_frame, #582)
 *                  15-12-2026 (0.7.0: _sgl_rotation_table, a table of the rotation tables' copy, #541)
 *                  19-12-2026 (0.7.1: on the PC a word past the guard after the copy lands on its last word, #19)
 *                  25-12-2026 (0.7.2: _sgl_banks_init, the banks slScrAutoDisp places the reads in, #1040)
 *    Author:       Sebastian Toyos
 *
 *    SGL keeps a copy of VDP2's registers 0x000 to 0x11E and writes it to VDP2 in the transfer after
 *    V-blank-in, once each SynchConst V-blank-ins (system.md, "One frame with nothing drawn", VDP2_RAMCTL;
 *    spec/README.md, round 2: every function that changes VDP2's registers changes this copy, never VDP2
 *    during the call). Two of its words are variables a program names: VDP2_EXTEN at 0x002 and VDP2_RAMCTL at
 *    0x00E (#257). Janus's register shadow (vdp2/map.h, vdp2_ioregs_t) is the same 144 registers in the same
 *    order. So SGL's copy is that shadow, one image (#571): libsgl and Janus's setters write the same words, the
 *    two variables are symbols inside it, and the V-blank-in after each slSynch sends it to VDP2 (system.c). Until
 *    0.5.0 libsgl kept a copy of its own and handed it to the shadow in the V-blank-in's callback, with a vdp2_sync
 *    that Janus's handler lost: nothing reached VDP2 after slInitSystem (#571, measured on the native).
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

/* The registers the frame writes: 0x000 to 0x11E (system.md), vdp2_ioregs_t's 144 words. */
#define SGL_VDP2_REG_COUNT	144

#ifdef SGL_HOST_TEST
/* sdk/tests/sgl_registers.py builds the register functions on the PC and checks them against spec/'s records. The
 * shadow sits between two guards of 200H bytes there, which the test checks after each call: libsgl writes nothing
 * outside it (#521). The test's own vdp-internal.h puts Janus's state there too, so Janus's setters write the same
 * words (#571). */
#define SGL_HOST_GUARD_WORDS	0x100
extern uint16_t _sgl_host_vdp2_memory[SGL_HOST_GUARD_WORDS + SGL_VDP2_REG_COUNT + SGL_HOST_GUARD_WORDS];
#define _sgl_vdp2_words		(&_sgl_host_vdp2_memory[SGL_HOST_GUARD_WORDS])
/* Where the Saturn's register word k is in the PC's shadow. Janus writes some registers as one 32-bit member
 * (vdp2_ioregs_t's sc0, zm0, bkta...): the PC stores its low half first, the Saturn its high one, so those pairs are
 * swapped there. The test fills the table from vdp2_ioregs_t's members, by offsetof. A word past the shadow stays
 * where it is, so a write there lands in the guard and the test sees it (#521). A word past the guard too lands on
 * the guard's last word, so the test still sees it and the PC never writes outside the array: a copy of scroll.c
 * without _sgl_byte_past's bound writes slBMPalette(0x8000)'s byte 802CH past the copy, 0x200 bytes of guard; on
 * Linux that landed in other writable memory, on macOS it stopped the program on a read-only page (Apple clang 14
 * on the Intel Mac; CI's macos-15 failed the same control, sgl_registers.py's "past 11FH written into the memory
 * after the copy", #19). */
extern uint8_t _sgl_host_word[SGL_VDP2_REG_COUNT];
#define SGL_HOST_GUARD_LAST	(SGL_VDP2_REG_COUNT + SGL_HOST_GUARD_WORDS - 1)
#define SGL_HOST_WORD(k)	(((uint32_t)(k) < SGL_VDP2_REG_COUNT) ? (uint32_t)_sgl_host_word[k] : \
	(((uint32_t)(k) <= SGL_HOST_GUARD_LAST) ? (uint32_t)(k) : (uint32_t)SGL_HOST_GUARD_LAST))
#else
#include <vdp.h>

/* Janus's register shadow, word by word (#571), in the registers' order. */
#define _sgl_vdp2_words		(vdp2_regs_shadow.buffer)
#define SGL_HOST_WORD(k)	(k)

/* The frame: Janus's vdp_frame with SGL's choices (system.c, #582). SynchConst and SynchCount are its fields and
 * count. */
extern vdp_frame_t _sgl_frame;

/* The transfer list's room and write step, SGL's, given to Janus's frame list (transfer.c, #788). */
void _sgl_transfer_init(void);
#endif

/* SGL's copy of the two rotation parameter tables, which a V-blank-in with RBG0 or RBG1 on takes to VRAM (scroll.md,
 * slRparaInitSet): scroll.c. slInitSystem starts it from the 0xE0 bytes it left at address, where RPTA points (table
 * A at 0 and B at 80H, big-endian as in VRAM); _sgl_rotation_commit writes both tables where they go. */
void _sgl_rotation_init(uint32_t address, const uint8_t *tables);
void _sgl_rotation_commit(void);
/* Table which (0 A, 1 B) of that copy, SGL's work area: a program may write it, as scroll.md's slScrMatSet (#541)
 * wrote Cx and Cy there, and VDP2 gets what it holds at the next V-blank; sgl_registers.py writes it the same way. */
uint32_t *_sgl_rotation_table(uint32_t which);
/* The banks slScrAutoDisp puts the normal screens' reads in, as slInitSystem leaves them (scroll.md, "Where the reads
 * go", #1040): scroll.c. */
void _sgl_banks_init(void);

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
static inline void
_sgl_bus_write16(uint32_t address, uint16_t value)
{
	*(volatile uint16_t *)address = value;
}
#endif

/* A register of SGL's copy, Janus's shadow, by its byte offset (Janus's vdp2/map.h names: TVMD, BGON...). */
static inline uint16_t *
_sgl_vdp2_reg(uint32_t offset)
{
	return &_sgl_vdp2_words[SGL_HOST_WORD(offset >> 1)];
}

typedef struct {
	uint16_t tv;			/* slInitSystem's first argument */
	TEXTURE *textures;		/* its second: kept, not copied (system.md, "The texture table") */
	int8_t frames;			/* its third */
	uint16_t width;			/* the display's size the tv mode gives */
	uint16_t height;
	FIXED screen_dist;		/* the distance slPerspective last left, which slSynch puts back (#257) */
} sgl_system_t;

extern sgl_system_t _sgl_system;
/* system.c's: what the PCM functions (pcm.c) do in every V-blank, or NULL. */
extern void (*volatile _sgl_pcm_frame)(void);

/* The palette slCurColor chose for what slPrint writes (print.c). */
extern uint16_t _sgl_print_palette;

/* The variables SaturnRingLib declares itself (system.md, #257). */
extern uint8_t SynchConst;
extern int8_t SynchCount;
extern FIXED MsScreenDist;

#endif /* _JANUS_SGL_INTERNAL_H_ */
