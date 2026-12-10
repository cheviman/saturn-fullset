/**
 *    Name:         system.c
 *    Description:  SGL's system module (#18): slInitSystem's base state, the frame and slSynch, the display on
 *                  and off, the DMA copies, from spec/sgl/system.md
 *    Version:      0.9.0
 *    Created:      28-11-2026
 *    Modified:     05-12-2026 (0.4.1: #350's table words and END's 15, #319)
 *                  05-12-2026 (0.5.0: the BIOS's exception vectors and sgl_crash_screen_set, #364)
 *                  07-12-2026 (0.5.1: the on-chip vectors are Janus's services' when asked for, #504)
 *                  07-12-2026 (0.6.0: the clock change first, as system.md gives it, #514)
 *                  07-12-2026 (0.6.1: the tv modes in sgl_internal.h, which list.c reads too, #505)
 *                  08-12-2026 (0.7.0: slIntFunction, from Janus's last V-blank-in callback, #547)
 *                  08-12-2026 (0.8.0: SGL's copy is Janus's register shadow, sent by the V-blank-in itself, #571)
 *                  08-12-2026 (0.8.1: slTVOff through Janus's register-level calls, #581)
 *                  09-12-2026 (0.9.0: the frame's count, slSynch's wait and the V-blank steps are Janus's vdp_frame,
 *                              given SGL's choices; the registers go by an SCU DMA, #582)
 *    Author:       Sebastian Toyos
 *
 *    The base state is base_state.inc, written by gen_base_state.py from system.md's "The state slInitSystem
 *    and the frames leave" (#255). What it leaves open is //? at its place. Of VDP1's command tables it writes
 *    only the words system.md says slInitSystem writes (#319, #350).
 *
 *    What the BIOS left in VDP1 VRAM and color RAM is kept: a program on libsgl starts through libsgl's start, not
 *    Janus's, and slInitSystem starts Janus's chips without its clears (#269). SGL's own 19552 bytes of
 *    character data in VDP2 VRAM are not libsgl's to give: system.md gives them only as places, sizes and hashes.
 *    The two 9664-byte regions get libsgl's own cells instead (cells.inc, gen_cells.py, #362), one block in the
 *    program that the judge can find and replace with SGL's on the spec side's machine; the two small tables are
 *    base_state.inc's.
 *
 *    The 352 family of modes (352 and 704 dots) runs on the 352 mode's system clock, which slInitSystem sets through
 *    the boot ROM's clock change routine before Janus's chips start (#269).
 */

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <bios.h>
#include <cpu/dmac.h>
#include <cpu/dual.h>
#include <cpu/intc.h>
#include <cpu/ubc.h>
#include <scu/dma.h>
#include <scu/ic.h>
#include <smpc/smc.h>
#include <vdp.h>

#include "list_internal.h"
#include "math_internal.h"
#include "sgl_internal.h"

#include "include/libsgl.h"

#include "base_state.inc"
#include "cells.inc"

/* Janus's chips without its clears (kernel/sys/init.c, #269) */
extern void __sys_init_kept(void);

/* The master's CPU exceptions, vectors 4 to 12 (SH7604 hardware manual, table 4.3, p. 66: general illegal
 * instruction to user break, the address error 9 among them). slInitSystem and the 8 frames after it change none of
 * the master's vector table (system.md, "The exception vectors", #364), so with SGL an exception goes to the BIOS's
 * handler. Janus's chips start with its own handlers there, for its crash screen (cpu_init.c, cpu_ubc.c,
 * crash.c's NMI), and slInitSystem puts the BIOS's back unless the program asked for Janus's (sgl_crash_screen_set,
 * libsgl.h). //? The slave's table, the frames after the eighth and the console are not measured (system.md): the
 * slave keeps Janus's. The on-chip modules' interrupts (SCI, FRT, WDT, DMAC, DIVU: 0x60-0x66, 0x68, 0x6C-0x6E)
 * need nothing here: Janus's start leaves the BIOS's there, and each of Janus's services writes its own only when
 * the program asks for it (__cpu_intc_master_claim, cpu-internal.h, #504), which a program that calls only SGL
 * never does (libsgl's copies use the DMAC without its interrupt). sgl_events.py checks none changes. */
#define SGL_EXCEPTION_FIRST	4
#define SGL_EXCEPTION_LAST	12
#define SGL_EXCEPTION_COUNT	(SGL_EXCEPTION_LAST - SGL_EXCEPTION_FIRST + 1)

static bool _sgl_crash_screen;		/* the program asked for Janus's handlers */
static bool _sgl_exceptions_kept;	/* slInitSystem has kept them in _sgl_janus_exceptions */
static cpu_intc_ihr_t _sgl_janus_exceptions[SGL_EXCEPTION_COUNT];

static void
_sgl_exceptions_set(const cpu_intc_ihr_t *handlers)
{
	/* Through the BIOS's call, as Janus writes them; only the ones that differ. */
	for (uint32_t k = 0; k < SGL_EXCEPTION_COUNT; k++) {
		const cpu_intc_interrupt_t vector = (cpu_intc_interrupt_t)(SGL_EXCEPTION_FIRST + k);

		if (cpu_intc_ihr_get(vector) != handlers[k]) {
			cpu_intc_ihr_set(vector, handlers[k]);
		}
	}
}

void
sgl_crash_screen_set(void)
{
	/* Before slInitSystem, slInitSystem keeps Janus's when its chips start; after it, they go back now with the
	 * stack guard Janus's start arms (cpu_ubc.c), whose break is vector 12. */
	_sgl_crash_screen = true;
	if (_sgl_exceptions_kept) {
		_sgl_exceptions_set(_sgl_janus_exceptions);
		cpu_ubc_stack_guard_set(cpu_dual_master_stack_end_get());
	}
}

sgl_system_t _sgl_system;

/* VDP2_EXTEN and VDP2_RAMCTL are the copy's words at 0x002 and 0x00E (system.md, #257: SGL's own sit at
 * 0x060FFCC2 and 0x060FFCCE, 2 and 14 bytes into a copy at 0x060FFCC0). The copy is Janus's register shadow
 * (sgl_internal.h, #571): symbols inside it, at EXTEN's and RAMCTL's offsets (vdp2/map.h), so a program's write to
 * one is the shadow's, which Janus's setters write too. */
#define SGL_STR(x)		#x
#define SGL_XSTR(x)		SGL_STR(x)
#define SGL_SYM(name)		SGL_XSTR(__USER_LABEL_PREFIX__) #name
#define SGL_EXTEN_OFFSET	0x002
#define SGL_RAMCTL_OFFSET	0x00E
__asm__(".global " SGL_SYM(VDP2_EXTEN) "\n"
	".set " SGL_SYM(VDP2_EXTEN) ", " SGL_SYM(vdp2_regs_shadow) " + " SGL_XSTR(SGL_EXTEN_OFFSET) "\n"
	".global " SGL_SYM(VDP2_RAMCTL) "\n"
	".set " SGL_SYM(VDP2_RAMCTL) ", " SGL_SYM(vdp2_regs_shadow) " + " SGL_XSTR(SGL_RAMCTL_OFFSET) "\n");
_Static_assert(offsetof(vdp2_ioregs_t, exten) == SGL_EXTEN_OFFSET, "VDP2_EXTEN is EXTEN's word of the shadow");
_Static_assert(offsetof(vdp2_ioregs_t, ramctl) == SGL_RAMCTL_OFFSET, "VDP2_RAMCTL is RAMCTL's word of the shadow");

/* The variables SaturnRingLib declares itself (system.md, #257): their type and size are interface.json's.
 * SynchConst and SynchCount are the frame's (_sgl_frame, below). */
FIXED MsScreenDist;

/* The system clock a mode runs on (SMPC User's Manual ST-169-R1, 1.1 and Table 1.1, p. 3): the 320 mode's,
 * 26.8741 MHz on NTSC, for HRESO's 320 and 640 dots, and the 352 mode's, 28.6364 MHz, for 352 and 704, which the
 * clock change command switches between (it toggles the horizontal resolution between 320 and 352 dot widths). The
 * console's field takes 1708 cycles a line in the first and 1820 in the second (sdk/tests/field_length, #197),
 * NTSC's 63.56 us line on both clocks; the 352 family on the 320 mode's clock gives a line of 67.72 us (14.77 kHz),
 * a field of 17.81 ms instead of 16.72. bit 2 of slInitSystem's first argument is HRESO's bit 0 (system.md's
 * sweep): set in the 352 family. Janus's bios.h names the two (CPU_CLOCK_SPEED_26MHZ and _28MHZ). */
#define SGL_CLOCK_FOR(tv)	(((tv) & SGL_TV_HRESO_352) ? CPU_CLOCK_SPEED_28MHZ : CPU_CLOCK_SPEED_26MHZ)

/* An interlaced frame's two fields (ST-058-R2, TVMD LSMD). */
#define SGL_INTERLACE_FIELDS	2

/* TVMD's fields (VDP2 User's Manual ST-058-R2, TVMD): DISP bit 15, LSMD bits 7 and 6, VRESO bits 5 and 4,
 * HRESO bits 2 to 0. */
#define TVMD_DISP		0x8000
#define TVMD_LSMD_DOUBLE	0x00C0
#define TVMD_VRESO_240		0x0010
#define TVMD_VRESO_256		0x0020
#define TVMD_HRESO_352		0x0001
#define TVMD_HRESO_640		0x0002
#define TVMD_VRESO_MASK		0x0030
#define TVMD_HRESO_MASK		0x0003

/* SPCTL with an HRESO of 640 or 704 dots, and without (system.md: m224's 0023, m704's 000C). */
#define SPCTL_NORMAL		0x0023
#define SPCTL_HIGH		0x000C

/* The display's sizes by HRESO (320, 352, 640, 704 dots) and VRESO (224, 240, 256 lines), ST-058-R2 TVMD. */
static const uint16_t _sgl_widths[] = { 320, 352, 640, 704 };
static const uint16_t _sgl_heights[] = { 224, 240, 256, 256 };

/* VDP1's registers slInitSystem writes (system.md, "What slInitSystem writes", m224): TVMR 0000, FBCR 0000,
 * PTMR 0002 (draw at the frame change), EWDR 0000, EWLR 0000, EWRR 58FF. //? EWRR for the other modes is
 * not in spec/ (#255): m224's here. */
#define SGL_VDP1_TVMR		0x0000
#define SGL_VDP1_FBCR		0x0000
#define SGL_VDP1_PTMR		0x0002
#define SGL_VDP1_EWDR		0x0000
#define SGL_VDP1_EWLR		0x0000
#define SGL_VDP1_EWRR		0x58FF

/* The command tables' place and size: 32 bytes each from VDP1 VRAM's start (ST-013-R3, chapter 6). */
#define SGL_VDP1_TABLE_BYTES	32
#define SGL_VDP1_TABLE_COUNT	4
#define SGL_VDP1_TABLE_WORDS	15
#define SGL_VDP1_CMDXC		10
#define SGL_VDP1_CMDYC		11
#define SGL_VDP1_CMDXA		6
#define SGL_VDP1_CMDYA		7
#define SGL_VDP1_SYSTEM_CLIP	0
#define SGL_VDP1_USER_CLIP	1
#define SGL_VDP1_LOCAL		2

/* The grey ramp at VDP1 VRAM 0x7FF00: 32 groups of 4 words (system.md). */
#define SGL_GREY_ADDRESS	0x0007FF00
#define SGL_GREY_GROUP_WORDS	4

#define SGL_VDP2_VRAM_BYTES	0x00080000

/* The two regions slInitSystem fills with the same 9664 bytes of 8 by 8 cells (system.md, "VDP2 VRAM":
 * 0x25E00040-0x25E025FF and 0x25E60040-0x25E625FF): libsgl's own cells there (#362). */
#define SGL_CELLS_ADDRESS0	0x25E00040
#define SGL_CELLS_ADDRESS1	0x25E60040
#define SGL_CELLS_REGION_BYTES	9664
_Static_assert(SGL_CELLS_BYTES == SGL_CELLS_REGION_BYTES, "cells.inc must fill a region exactly (gen_cells.py)");

/* The DMA copies: the SH-2's DMA controller, channel 0. //? Which controller and channel SGL uses is not in
 * spec/ (#255); a DMA, not a CPU copy, is what slDMACopy's records need: its destination read back as it was
 * after the copy, as a cached read gives after a transfer that bypasses the cache. */
#define SGL_DMA_CHANNEL		0
#define SGL_SCU_DMA_LEVEL	0

/* The frame (#582): Janus's vdp_frame (vdp_frame.h), given SGL's choices below (_sgl_frame_init). SynchConst and
 * SynchCount (system.md, #257; interface.json's uint8_t and int8_t) are its fields and its count: symbols inside it,
 * as VDP2_EXTEN and VDP2_RAMCTL are inside the shadow above, so a program's write to one is the frame's. The asm's
 * reference to _sgl_frame is one LTO doesn't see: externally_visible keeps the name it refers to. */
vdp_frame_t _sgl_frame __attribute__((used, externally_visible));
#define SGL_SYNCH_CONST_OFFSET	0
#define SGL_SYNCH_COUNT_OFFSET	1
__asm__(".global " SGL_SYM(SynchConst) "\n"
	".set " SGL_SYM(SynchConst) ", " SGL_SYM(_sgl_frame) " + " SGL_XSTR(SGL_SYNCH_CONST_OFFSET) "\n"
	".global " SGL_SYM(SynchCount) "\n"
	".set " SGL_SYM(SynchCount) ", " SGL_SYM(_sgl_frame) " + " SGL_XSTR(SGL_SYNCH_COUNT_OFFSET) "\n");
_Static_assert(offsetof(vdp_frame_t, fields) == SGL_SYNCH_CONST_OFFSET, "SynchConst is the frame's fields");
_Static_assert(offsetof(vdp_frame_t, count) == SGL_SYNCH_COUNT_OFFSET, "SynchCount is the frame's count");
_Static_assert(sizeof(_sgl_frame.fields) == sizeof(uint8_t), "SynchConst is a uint8_t");
_Static_assert(sizeof(_sgl_frame.count) == sizeof(int8_t), "SynchCount is an int8_t");

/* SynchCount at a V-blank-in (system.md, SynchCount): it goes down by one while above 0; at 0 it stays
 * (VDP_FRAME_LATE_KEPT), or goes on below 0 as a signed byte where slInitSystem's third argument was positive and
 * SynchConst is above 1 (VDP_FRAME_LATE_MADE_UP in frames of SGL_LATE_FIELDS or more), or, in the one interlaced mode
 * measured (TV_704x480), goes back to 1 (VDP_FRAME_LATE_RELOAD to SGL_INTERLACE_RELOAD). //? What decides it beyond
 * those runs is not measured (#257). */
#define SGL_LATE_FIELDS		2
#define SGL_INTERLACE_RELOAD	1

/* The copy, Janus's shadow, goes to VDP2 in the transfer after the V-blank-in that follows a slSynch: 144 writes of a
 * word, 0x000 to 0x11E in order, each the value the copy holds, the read-only TVSTAT, HCNT and VCNT among them,
 * starting 152 master cycles after the V-blank-in (system.md, "One frame with nothing drawn"), and SGL's last ends
 * 155 to 176 cycles after it (#551's comment on #582). 144 CPU writes in Janus's handler kept it some 1200 cycles
 * longer and slIntFunction's function as late (#551): an SCU DMA (vdp_frame.h), on level 2, not waited for, ends
 * as SGL's do, the 144 writes going on beside the handler. //? Which transfer SGL's own is isn't in system.md, whose
 * trace writes no SCU DMA register at the V-blank-in: the DMA's own register writes are this one's. Before #571 it
 * went through Janus's vdp2_sync, whose request made in the callback Janus's handler loses (nothing reached VDP2
 * after slInitSystem, measured on the native; sgl_handover.py's control lost). */
#define SGL_REGS		VDP_FRAME_REGS_DMA
#define SGL_REGS_LEVEL		2
#define SGL_REGS_WAIT		false

/* What SGL writes to the SCU's IST after slIntFunction's function: 0080 (system.md, slIntFunction, #250), the SMPC's
 * System Manager bit alone (SCU User's Manual, 3.5 Interrupt Status Register, Figure 3.22, p.58: IST7). */
#define SGL_INTF_IST		SCU_IC_IST_SYSTEM_MANAGER
/* The interrupt mask the function runs at: 0, "so any interrupt can come in" (system.md). */
#define SGL_INTF_MASK		0
/* Every interrupt but the NMI held (SR's I3-I0, SH7604 Hardware Manual 2.1.2, p. 16): slIntFunction's change. */
#define SGL_MASK_ALL		15

/* slIntFunction's function, or NULL: Janus's callback takes a work pointer, SGL's function nothing. */
static void (*_sgl_int_function)(void);

static void
_sgl_int_function_call(void *work __unused)
{
	_sgl_int_function();
}

/* slSynch's work at the frame's end, before the registers are asked for: the list closed in this frame's half, so
 * that the registers and the list are one frame's; and MsScreenDist written by the program does not last, slSynch
 * puts back slPerspective's (#257). */
static void
_sgl_frame_close(void *work __unused)
{
	_sgl_list_close();
	MsScreenDist = _sgl_system.screen_dist;
}

/* At the V-blank-out after a slSynch that waited, after FBCR (system.md, "One frame", at 66767): the list slSynch
 * closed goes to VDP1 VRAM. A slSynch that returns at once leaves its list unsent (system.md, slSynch, "A slSynch
 * that returns at once", #510): the frame asks for this step only after a wait. list.c's ready flag is set and taken
 * at once: the frame says when. //? Measured with the next slSynch made before any V-blank; that a V-blank-out
 * between the two sends nothing is the spec's sentence. */
static void
_sgl_frame_list(void *work __unused)
{
	_sgl_list_send();
	_sgl_list_upload();
}

/* SGL's frame, each choice an option of Janus's vdp_frame:
 * - SynchConst is the third argument's size, 1, 2, 3 for 1, 2, 3 and 1, 2 for -1, -2, and SynchCount one less
 *   (system.md, #257). TV_704x480 with 1 gave 2: the interlaced mode's two fields. //? 0, and the other interlaced
 *   modes, are not measured (#257): one, and two fields for every interlaced mode.
 * - the late rules above;
 * - the registers by the DMA above, and the rotation parameter tables to VDP2 VRAM at every V-blank-in, slSynch or
 *   not (scroll.md, slRparaInitSet; scroll.c, #521). //? Where in V-blank SGL copies them isn't measured: here after
 *   the registers' transfer starts;
 * - slIntFunction's function at the end of Janus's V-blank-in handler, after the registers: SGL's order is the
 *   interrupt, its transfer of the VDP2 registers, then the function (system.md, slIntFunction, #547), at interrupt
 *   mask 0, then 0080 written to the SCU's IST, then the mask put back. //? Whether SGL writes the IST with no function
 *   set, and whether its mask goes back before or after that write, aren't measured: here only after a function, and
 *   the mask back after the write. What follows a function that ends past the V-blank-out (system.md: the program
 *   stops) is the chips' answer to these writes, not modelled here;
 * - every V-blank-out writes FBCR 0000 (system.md, "One frame", at 66745), and then the list.
 * slIntFunction's function lasts across slInitSystem. */
static void
_sgl_frame_init(uint16_t tv, int8_t frames)
{
	uint8_t fields = (frames == 0) ? 1 : (uint8_t)abs(frames);

	if ((tv & SGL_TV_INTERLACE) == SGL_TV_INTERLACE) {
		fields *= SGL_INTERLACE_FIELDS;
	}

	vdp_frame_init(&_sgl_frame, fields);

	_sgl_frame.late = (frames > 0) ? VDP_FRAME_LATE_MADE_UP : VDP_FRAME_LATE_KEPT;
	_sgl_frame.late_interlaced = VDP_FRAME_LATE_RELOAD;
	_sgl_frame.late_fields = SGL_LATE_FIELDS;
	_sgl_frame.reload = SGL_INTERLACE_RELOAD;
	_sgl_frame.regs = SGL_REGS;
	_sgl_frame.regs_level = SGL_REGS_LEVEL;
	_sgl_frame.regs_wait = SGL_REGS_WAIT;
	_sgl_frame.rotation = VDP_FRAME_ROTATION_EACH;
	_sgl_frame.after_mask = SGL_INTF_MASK;
	_sgl_frame.after_ist_write = true;
	_sgl_frame.after_ist = SGL_INTF_IST;
	_sgl_frame.fbcr_write = true;
	_sgl_frame.fbcr = SGL_VDP1_FBCR;

	vdp_frame_close_set(&_sgl_frame, _sgl_frame_close, NULL);
	vdp_frame_after_set(&_sgl_frame, (_sgl_int_function != NULL) ? _sgl_int_function_call : NULL, NULL);
	vdp_frame_list_set(&_sgl_frame, _sgl_frame_list, NULL);
}

void
slIntFunction(void (*function)(void))
{
	/* Another call replaces it; NULL leaves none (system.md). Both under the mask, so no V-blank-in calls the handler
	 * without its function. */
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(SGL_MASK_ALL);
	_sgl_int_function = function;
	vdp_frame_after_set(&_sgl_frame, (function != NULL) ? _sgl_int_function_call : NULL, NULL);
	cpu_intc_mask_set(mask);
}

/* SGL's copy, Janus's shadow, to VDP2's registers now: 144 CPU writes of a word, 0x000 to 0x11E in order, as
 * slInitSystem's own (system.md, slInitSystem). */
static void
_sgl_vdp2_send(void)
{
	vdp_frame_regs_send(VDP_FRAME_REGS_CPU, SGL_REGS_LEVEL, false);
}

static void
_sgl_apply_regs(const sgl_base_reg_t *regs, uint32_t count)
{
	for (uint32_t k = 0; k < count; k++) {
		*_sgl_vdp2_reg(regs[k].offset) = regs[k].value;
	}
}

static void
_sgl_apply_cmdt(uint16_t tables[SGL_VDP1_TABLE_COUNT][SGL_VDP1_TABLE_WORDS], const sgl_base_cmdt_t *d,
    uint32_t count)
{
	for (uint32_t k = 0; k < count; k++) {
		tables[d[k].table][d[k].word] = d[k].value;
	}
}

static void
_sgl_apply_vram(const sgl_base_vram_t *d, uint32_t count)
{
	for (uint32_t k = 0; k < count; k++) {
		memcpy((void *)d[k].address, d[k].bytes, d[k].count);
	}
}

/* TVMD and SPCTL from the tv argument, by the bits system.md's sweep gives. */
static void
_sgl_tv_regs(uint16_t tv)
{
	uint16_t tvmd = *_sgl_vdp2_reg(TVMD) & ~(TVMD_LSMD_DOUBLE | TVMD_VRESO_MASK | TVMD_HRESO_MASK);

	tvmd |= (tv & SGL_TV_VRESO_240) ? TVMD_VRESO_240 : 0;
	tvmd |= (tv & SGL_TV_VRESO_256) ? TVMD_VRESO_256 : 0;
	tvmd |= (tv & SGL_TV_HRESO_352) ? TVMD_HRESO_352 : 0;
	tvmd |= (tv & SGL_TV_HRESO_640) ? TVMD_HRESO_640 : 0;
	tvmd |= (tv & SGL_TV_INTERLACE) ? TVMD_LSMD_DOUBLE : 0;
	*_sgl_vdp2_reg(TVMD) = tvmd;
	*_sgl_vdp2_reg(SPCTL) = (tv & SGL_TV_HRESO_640) ? SPCTL_HIGH : SPCTL_NORMAL;

	_sgl_system.width = _sgl_widths[tvmd & TVMD_HRESO_MASK];
	_sgl_system.height = _sgl_heights[(tvmd & TVMD_VRESO_MASK) >> 4] << ((tv & SGL_TV_INTERLACE) ? 1 : 0);
}

/* The base state, the mode's changes against m224 where system.md measured the mode, and for the others the
 * clipping corner (width - 1, height - 1) and the local origin (width / 2, height / 2), which all four
 * measured modes keep. //? The other modes' tables and VDP2 VRAM bytes are not measured (#255). */
static void
_sgl_base_state(uint16_t tv)
{
	uint16_t tables[SGL_VDP1_TABLE_COUNT][SGL_VDP1_TABLE_WORDS];

	_Static_assert(sizeof(_sgl_base_vdp2_regs) == sizeof(vdp2_ioregs_t), "the base state is the whole shadow");
	memcpy(_sgl_vdp2_words, _sgl_base_vdp2_regs, sizeof(_sgl_base_vdp2_regs));
	memcpy(tables, _sgl_base_vdp1_tables, sizeof(tables));

	(void)memset((void *)VDP2_VRAM(0), 0, SGL_VDP2_VRAM_BYTES);
	memcpy((void *)SGL_BASE_VRAM0_ADDRESS, _sgl_base_vram0, sizeof(_sgl_base_vram0));
	memcpy((void *)SGL_BASE_VRAM1_ADDRESS, _sgl_base_vram1, sizeof(_sgl_base_vram1));
	/* The same block to both regions, from its one copy in the program (#362): the judge finds it there by its
	 * bytes, so it must not be built twice. Nothing in libsgl reads it back. */
	memcpy((void *)SGL_CELLS_ADDRESS0, _sgl_cells, sizeof(_sgl_cells));
	memcpy((void *)SGL_CELLS_ADDRESS1, _sgl_cells, sizeof(_sgl_cells));

	switch (tv) {
	case SGL_TV_320X224:
		break;
	case SGL_TV_320X240:
		_sgl_apply_regs(_sgl_base_regs_tv_320x240, SGL_BASE_REGS_TV_320X240_COUNT);
		_sgl_apply_cmdt(tables, _sgl_base_cmdt_tv_320x240, SGL_BASE_CMDT_TV_320X240_COUNT);
		_sgl_apply_vram(_sgl_base_vram_tv_320x240, SGL_BASE_VRAM_TV_320X240_COUNT);
		break;
	case SGL_TV_320X256:
		_sgl_apply_regs(_sgl_base_regs_tv_320x256, SGL_BASE_REGS_TV_320X256_COUNT);
		_sgl_apply_cmdt(tables, _sgl_base_cmdt_tv_320x256, SGL_BASE_CMDT_TV_320X256_COUNT);
		_sgl_apply_vram(_sgl_base_vram_tv_320x256, SGL_BASE_VRAM_TV_320X256_COUNT);
		break;
	case SGL_TV_704X480:
		_sgl_apply_regs(_sgl_base_regs_tv_704x480, SGL_BASE_REGS_TV_704X480_COUNT);
		_sgl_apply_cmdt(tables, _sgl_base_cmdt_tv_704x480, SGL_BASE_CMDT_TV_704X480_COUNT);
		_sgl_apply_vram(_sgl_base_vram_tv_704x480, SGL_BASE_VRAM_TV_704X480_COUNT);
		break;
	default:
		break;
	}

	_sgl_tv_regs(tv);

	/* SGL's copy of the rotation parameter tables starts as the tables just written where RPTA points (scroll.md,
	 * slRparaInitSet, #521). */
	_sgl_rotation_init(SGL_BASE_VRAM0_ADDRESS, (const uint8_t *)SGL_BASE_VRAM0_ADDRESS);

	if ((tv != SGL_TV_320X224) && (tv != SGL_TV_320X240) && (tv != SGL_TV_320X256) && (tv != SGL_TV_704X480)) {
		const uint16_t right = _sgl_system.width - 1;
		const uint16_t bottom = _sgl_system.height - 1;

		tables[SGL_VDP1_SYSTEM_CLIP][SGL_VDP1_CMDXC] = right;
		tables[SGL_VDP1_SYSTEM_CLIP][SGL_VDP1_CMDYC] = bottom;
		tables[SGL_VDP1_USER_CLIP][SGL_VDP1_CMDXC] = right;
		tables[SGL_VDP1_USER_CLIP][SGL_VDP1_CMDYC] = bottom;
		tables[SGL_VDP1_LOCAL][SGL_VDP1_CMDXA] = _sgl_system.width / 2;
		tables[SGL_VDP1_LOCAL][SGL_VDP1_CMDYA] = _sgl_system.height / 2;
	}

	/* "8 of 8 variants wrote VDP2 during the call" (system.md, slInitSystem): the copy goes to VDP2 now. */
	_sgl_vdp2_send();

	/* Only the words system.md says slInitSystem writes (#319, #350): the others, table 2's that follow the IP and
	 * every table's 16th among them, keep what was in VDP1 VRAM, which libsgl's start leaves as the BIOS left it
	 * (#269). Table 3 is END, its 15 words list.c's, which the frames write the same way. */
	for (uint32_t t = 0; t < SGL_VDP1_TABLE_COUNT; t++) {
		volatile uint16_t * const table = (volatile uint16_t *)VDP1_VRAM(t * SGL_VDP1_TABLE_BYTES);

		if (t == SGL_BASE_END_TABLE) {
			_sgl_list_end_write(t);
			continue;
		}

		for (uint32_t w = 0; w < SGL_VDP1_TABLE_WORDS; w++) {
			if ((_sgl_base_vdp1_written[t] & (1U << w)) != 0) {
				table[w] = tables[t][w];
			}
		}
	}

	volatile uint16_t * const grey = (volatile uint16_t *)VDP1_VRAM(SGL_GREY_ADDRESS);

	for (uint32_t k = 0; k < SGL_BASE_GREY_COUNT; k++) {
		for (uint32_t w = 0; w < SGL_GREY_GROUP_WORDS; w++) {
			grey[k * SGL_GREY_GROUP_WORDS + w] = (uint16_t)(k * SGL_BASE_GREY_STEP);
		}
	}

	memcpy((void *)SGL_BASE_CRAM_ADDRESS, _sgl_base_cram, sizeof(_sgl_base_cram));

	MEMORY_WRITE(16, VDP1(TVMR), SGL_VDP1_TVMR);
	MEMORY_WRITE(16, VDP1(FBCR), SGL_VDP1_FBCR);
	MEMORY_WRITE(16, VDP1(PTMR), SGL_VDP1_PTMR);
	MEMORY_WRITE(16, VDP1(EWDR), SGL_VDP1_EWDR);
	MEMORY_WRITE(16, VDP1(EWLR), SGL_VDP1_EWLR);
	MEMORY_WRITE(16, VDP1(EWRR), SGL_VDP1_EWRR);
}

void
slInitSystem(uint16_t tv, TEXTURE *textures, int8_t frames)
{
	/* The clock the mode runs on (SGL_CLOCK_FOR, #269), changed only through the boot ROM's routine: an application
	 * may not issue this command itself; the SATURN boot ROM's clock change routine must be called instead (ST-169-R1,
	 * CKCHG352 p. 30, CKCHG320 p. 31). It is the first thing slInitSystem does, before its own code writes any chip
	 * register (system.md, "TV_704x480: the clock change", #435, #514): the boot ROM's code sends RESDISA, sets the
	 * SCU's AIACK and AREF to 0 and sends CKCHG352; after the command's end it sets the SCU up again, and the BIOS's
	 * code in low work RAM masks and clears the SCU's interrupts and sends RESENAB. The routine leaves VDP1, VDP2, the
	 * SCU and the SCSP at their power-on values and the slave off (ST-169-R1, the same pages), so it goes before
	 * Janus's chips start, which __sys_init_kept does below, the slave included; __vdp_init_kept doesn't change the
	 * clock back. Without it TV_704x480 ran on the 320 mode's clock, every field 6.6% longer than NTSC's, and the sound
	 * CPU ran that much more in each (#269). Until #514 libsgl sent its RESENAB first, and the verdict had its
	 * CKCHG352 35,889 master cycles before SGL's. //? Only TV_704x480 is measured (system.md): the other modes of the
	 * 352 family, and a second slInitSystem, change the clock here too. */
	const uint32_t clock = SGL_CLOCK_FOR(tv);

	if (bios_clock_speed_get() != clock) {
		bios_clock_speed_chg((uint8_t)clock);
	}

	_sgl_system.tv = tv;
	_sgl_system.textures = textures;
	_sgl_system.frames = frames;

	/* SynchConst and SynchCount, and the frame's other options: SGL's (_sgl_frame_init). */
	_sgl_frame_init(tv, frames);

	/* The stack holds only the current matrix, the unit one (system.md, "The matrix stack"). */
	_sgl_matrix_reset();

	/* RESENAB, the first SMPC command slInitSystem's own code sends (system.md): after the clock change, whose
	 * routine sends one of its own at its end. */
	smpc_smc_resenab_call();

	/* Janus's chips start here, not before main (#269): libsgl's start ran in place of __sys_init, as SGL's does
	 * (start.sx, sgl-crt0.sx), so the CPU, the SCU, the V-blank handlers and the VDPs' state start now, without
	 * __sys_init's clears of VDP1 VRAM, the frame buffers and color RAM, which SGL keeps as the BIOS left them.
	 * That start sends SSHOFF and SSHON, slInitSystem's next SMPC commands, to start Janus's slave (cpu_dual.c).
	 * //? SGL's slave runs SGL's own code, which spec/ doesn't describe: Janus's slave loop stands for it (#238).
	 * The master's exception vectors stay the BIOS's (SGL_EXCEPTION_FIRST, #364): Janus's start writes its own,
	 * which are kept for sgl_crash_screen_set, and the BIOS's go back unless the program asked for Janus's. */
	cpu_intc_ihr_t bios_exceptions[SGL_EXCEPTION_COUNT];

	for (uint32_t k = 0; k < SGL_EXCEPTION_COUNT; k++) {
		bios_exceptions[k] = cpu_intc_ihr_get((cpu_intc_interrupt_t)(SGL_EXCEPTION_FIRST + k));
	}

	__sys_init_kept();

	for (uint32_t k = 0; k < SGL_EXCEPTION_COUNT; k++) {
		_sgl_janus_exceptions[k] = cpu_intc_ihr_get((cpu_intc_interrupt_t)(SGL_EXCEPTION_FIRST + k));
	}
	_sgl_exceptions_kept = true;
	if (!_sgl_crash_screen) {
		_sgl_exceptions_set(bios_exceptions);
		/* Janus's stack guard breaks to vector 12, the BIOS's now: off, as SGL arms none (system.md, "What
		 * slInitSystem writes to the chips' registers" names no UBC register). */
		cpu_ubc_stack_guard_clear();
	}

	_sgl_base_state(tv);

	/* Half the screen's width: 160.0 with 320 dots, 352.0 with 704 (system.md, MsScreenDist). //? The other
	 * widths are not measured (#257): half of them too. */
	_sgl_system.screen_dist = (FIXED)(_sgl_system.width / 2) << SGL_FIXED_SHIFT;
	MsScreenDist = _sgl_system.screen_dist;

	_sgl_list_init(_sgl_system.width, _sgl_system.height);

	vdp_frame_start(&_sgl_frame);
}

void
slSynch(void)
{
	/* Janus's frame end with SGL's choices (_sgl_frame_init), against system.md's SynchCount, checked there on 110
	 * calls: with SynchCount at c (a signed byte) and SynchConst at k, c of 0 or more waits c + 1 V-blank-ins and
	 * returns after the V-blank-out that follows the last, leaving k - 1; c below 0 returns at once, leaving c + k,
	 * its list unsent. The copy of the registers goes to VDP2 at the first V-blank-in. Called inside the vertical
	 * blank (after a V-blank-in, before its V-blank-out) with c at 0, in the runs where SynchCount stays at 0, it
	 * returns at that V-blank-out with no V-blank-in (system.md, 9 runs). //? The same call where SynchCount goes below
	 * 0 or back to 1, and which V-blank-in carries the copy against the slSynch, are not measured (#257): those wait a
	 * V-blank-in. */
	(void)vdp_frame_wait(&_sgl_frame);
}

bool
slDynamicFrame(uint16_t on __unused)
{
	/* Every value returned 1 (system.md, round 2). //? What ON changes in the frames' pacing is not measured
	 * (#255): nothing here. */
	return true;
}

/* DISP cleared in the copy, and TVMD written with it during the call: "Each slTVOff has one write of 0100 to TVMD
 * (0x25F80000) inside the call", the display already off too, and the transfers after it write the copy's value
 * (system.md, slTVOff, #250: 8100 becomes 0100 with TV_320x224). Nothing else changes: BDCLMD, bit 8, stays, where
 * Janus's vdp2_tvmd_display_clear clears it too (sgl_handover.py's control). Janus's register-level calls (#581):
 * DISP alone under the mask in the shadow, then TVMD from the shadow to the VDP2 during the call. */
void
slTVOff(void)
{
	vdp2_regs_bits_set(TVMD, TVMD_DISP, 0);
	vdp2_regs_write_now(TVMD);
}

/* DISP set in the shadow and no write during the call (system.md, slTVOn, #250): Janus's vdp2_tvmd_display_set,
 * the same bit of the same shadow (sgl_handover.py). */
void
slTVOn(void)
{
	vdp2_tvmd_display_set();
}

void
slDMACopy(void *src, void *dst, uint32_t size)
{
	/* The first argument is the source (system.md: slDMAWait's case copies src to dst). //? Sizes 0 and
	 * 0x80000000 changed nothing the records show (round 2), and what SGL does with them is not measured: no
	 * transfer for 0, and none for a size past work RAM. */
	if ((size == 0) || (size > SGL_VDP2_VRAM_BYTES * 2)) {
		return;
	}
	cpu_dmac_transfer(SGL_DMA_CHANNEL, dst, src, size);
}

void
slDMAWait(void)
{
	cpu_dmac_transfer_wait(SGL_DMA_CHANNEL);
}

void
DMA_ScuMemCopy(void *dst, void *src, uint32_t size)
{
	/* The first argument is the destination (system.md). //? Whether the copy is complete at the return is not
	 * measured: it waits here. */
	scu_dma_transfer(SGL_SCU_DMA_LEVEL, dst, src, size);
	scu_dma_transfer_wait(SGL_SCU_DMA_LEVEL);
}

bool
slIntBackCancel(void)
{
	/* Returned 0 three times (system.md). //? What it cancels is not measured (#252). */
	return false;
}
