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
 *                  09-12-2026 (0.9.0: slInitSystem's state is Janus's first state, SGL's description of it, #584)
 *    Author:       Sebastian Toyos
 *
 *    slInitSystem's state is Janus's first_state_set (kernel/sys/first-state.h, #584) run with SGL's description:
 *    Janus's base state, which gen_first_state_base.py writes from system.md's "The state slInitSystem and the frames
 *    leave" (#255), and the changes system.md gives for the tv argument, in system.md's order. What it leaves open is
 *    //? at its place. Of VDP1's command tables it writes only the words system.md says slInitSystem writes (#319,
 *    #350).
 *
 *    What the BIOS left in VDP1 VRAM and color RAM is kept: a program on libsgl starts through libsgl's start, not
 *    Janus's, and slInitSystem starts Janus's chips without its clears (#269). SGL's own 19552 bytes of
 *    character data in VDP2 VRAM are not libsgl's to give: system.md gives them only as places, sizes and hashes.
 *    The two 9664-byte regions get Janus's cell set instead (first_state_cells, gen_first_state_cells.py, #362,
 *    #584), one block in the program that the judge can find and replace with SGL's on the spec side's machine; the
 *    two small tables are the base state's.
 *
 *    The 352 family of modes (352 and 704 dots) runs on the 352 mode's system clock, which slInitSystem sets through
 *    the boot ROM's clock change routine before Janus's chips start (#269).
 */

#include <assert.h>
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
#include <sys/first-state.h>
#include <vdp.h>

#include <gamemath/math3d.h>

#include "list_internal.h"
#include "math_internal.h"
#include "sgl_internal.h"

#include "include/libsgl.h"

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

/* The variables SaturnRingLib declares itself (system.md, #257): their type and size are interface.json's. */
uint8_t SynchConst;
int8_t SynchCount;
FIXED MsScreenDist;

/* An interlaced frame's two fields (ST-058-R2, TVMD LSMD). */
#define SGL_INTERLACE_FIELDS	2

/* TVMD's fields (VDP2 User's Manual ST-058-R2, TVMD): DISP bit 15, LSMD bits 7 and 6. */
#define TVMD_DISP		0x8000
#define TVMD_LSMD_DOUBLE	0x00C0

/* FBCR's word at every V-blank-out (system.md, "One frame"), slInitSystem's too (Janus's base state, #584). */
#define SGL_VDP1_FBCR		0x0000

#define SGL_VDP2_VRAM_BYTES	0x00080000

/* SGL's description of the first state (Janus's first_state_set, #584): which steps, with which data, by the tv
 * argument. Each value is the base state's (first-state.h) or system.md's: libsgl only chooses among them. */

/* The tv argument's bits as a TV mode (sgl_internal.h, system.md's sweep): bits 2 and 3 are HRESO's bits 0 and 1
 * (ST-058-R2 TVMD, p. 17), 320, 352, 640 and 704 dots; bits 0 and 1 give 240 and 256 lines; bit 4 double-density
 * interlace. Bit 2 also picks the 352 mode's system clock (SMPC User's Manual ST-169-R1, 1.1 and Table 1.1, p. 3:
 * 28.6364 MHz on NTSC for 352 and 704 dots, 26.8741 MHz for 320 and 640, which the clock change switches between).
 * The console's field takes 1708 cycles a line on the first clock and 1820 on the second (sdk/tests/field_length,
 * #197), NTSC's 63.56 us line on both; the 352 family on the 320 mode's clock gives a line of 67.72 us (14.77 kHz),
 * a field of 17.81 ms instead of 16.72. //? Bits 0 and 1 together aren't measured: VRESO 11 is "Not Allowed"
 * (ST-058-R2 TVMD, p. 17), and 256 lines stand for it, as the height did before #584 (TVMD's VRESO was 11 then). */
#define SGL_TV_HRESO_SHIFT	2
#define SGL_TV_HRESO_BITS	(SGL_TV_HRESO_352 | SGL_TV_HRESO_640)
#define SGL_TV_VRESO_BITS	(SGL_TV_VRESO_240 | SGL_TV_VRESO_256)

static const vdp2_tvmd_horz_t _sgl_tv_horizontals[] = {
	VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_HORZ_NORMAL_B, VDP2_TVMD_HORZ_HIRESO_A, VDP2_TVMD_HORZ_HIRESO_B
};
static const vdp2_tvmd_vert_t _sgl_tv_verticals[] = {
	VDP2_TVMD_VERT_224, VDP2_TVMD_VERT_240, VDP2_TVMD_VERT_256, VDP2_TVMD_VERT_256
};

/* The two regions slInitSystem fills with the same 9664 bytes of 8 by 8 cells (system.md, "VDP2 VRAM":
 * 0x25E00040-0x25E025FF and 0x25E60040-0x25E625FF): Janus's cell set there (#362, #584), from its one copy in the
 * program, which the judge finds by its bytes (so it must not be built twice). Nothing in libsgl reads it back. */
#define SGL_CELLS_ADDRESS0	0x25E00040
#define SGL_CELLS_ADDRESS1	0x25E60040
#define SGL_CELLS_REGION_BYTES	9664
_Static_assert(FIRST_STATE_CELLS_BYTES == SGL_CELLS_REGION_BYTES, "the cell set must fill a region exactly");

static const first_state_bytes_t _sgl_cells[] = {
	{ SGL_CELLS_ADDRESS0, first_state_cells, FIRST_STATE_CELLS_BYTES },
	{ SGL_CELLS_ADDRESS1, first_state_cells, FIRST_STATE_CELLS_BYTES }
};

/* The base state's VDP2 VRAM block that holds the rotation parameter tables where RPTA points: its first, at
 * 25E3FF00H (first-state-base.inc). */
#define SGL_ROTATION_BLOCK	0

/* The command tables the base state writes word by word, 0 to 2; table 3, END, is list.c's (#319). */
#define SGL_CMDT_FIRST		FIRST_STATE_BASE_VDP1_SYSTEM_CLIP
#define SGL_CMDT_COUNT		FIRST_STATE_BASE_VDP1_END

/* The most steps _sgl_first_state gives. */
#define SGL_FIRST_STEPS_MAX	15

/* MsScreenDist's field of view: 90 degrees, tan 45 = 1 (system.md, MsScreenDist: half the width). */
#define SGL_SCREEN_TAN_HALF	FIX16(1.0)

/* The DMA copies: the SH-2's DMA controller, channel 0. //? Which controller and channel SGL uses is not in
 * spec/ (#255); a DMA, not a CPU copy, is what slDMACopy's records need: its destination read back as it was
 * after the copy, as a cached read gives after a transfer that bypasses the cache. */
#define SGL_DMA_CHANNEL		0
#define SGL_SCU_DMA_LEVEL	0

/* SynchCount at a V-blank-in (system.md, SynchCount): it goes down by one while above 0; at 0 it stays, or goes
 * on below 0 as a signed byte where slInitSystem's third argument was positive and SynchConst is above 1, or,
 * in the one interlaced mode measured (TV_704x480), goes back to 1. //? What decides it beyond those runs is
 * not measured (#257). */
static bool
_sgl_synch_count_goes_on(void)
{
	/* Below 0 or back to 1, rather than staying at 0 (system.md, SynchCount). */
	return ((*_sgl_vdp2_reg(TVMD) & TVMD_LSMD_DOUBLE) == TVMD_LSMD_DOUBLE) ||
	    ((_sgl_system.frames > 0) && (SynchConst > 1));
}

static void
_sgl_synch_count_step(void)
{
	if (SynchCount > 0) {
		SynchCount--;
	} else if ((*_sgl_vdp2_reg(TVMD) & TVMD_LSMD_DOUBLE) == TVMD_LSMD_DOUBLE) {
		SynchCount = 1;
	} else if (_sgl_synch_count_goes_on() && (SynchCount > INT8_MIN)) {
		SynchCount--;
	}
}

/* SGL's copy, Janus's shadow, to VDP2's registers: 144 writes of a word, 0x000 to 0x11E in order, each the value
 * the copy holds, as the frame's transfer gives them (system.md, "One frame with nothing drawn"), the read-only
 * TVSTAT, HCNT and VCNT among them, as there. */
static void
_sgl_vdp2_send(void)
{
	volatile uint16_t * const regs = (volatile uint16_t *)VDP2(0);

	for (uint32_t k = 0; k < SGL_VDP2_REG_COUNT; k++) {
		regs[k] = _sgl_vdp2_words[k];
	}
}

static void
_sgl_vblank_in(void *work __unused)
{
	/* The copy goes to VDP2 in the transfer after this V-blank-in when slSynch asked for it (system.md), sent from
	 * here and not through Janus's vdp2_sync, which can't stand for it (#571): its request, made in this callback,
	 * is lost (Janus's handler reads its flags before the callback and writes them back after it: nothing reached
	 * VDP2 after slInitSystem until 0.8.0, measured on the native), and it keeps the shadow's interlace mode for
	 * Janus's VDP1 frame, which then writes FBCR at each V-blank-out of TV_704x480, a write SGL's frame doesn't have
	 * (system.md: FBCR 0000 alone). //? SGL's transfer starts 152 master cycles after the V-blank-in (system.md);
	 * this one when Janus's handler calls this callback (sgl_handover.py prints it). */
	if (_sgl_system.commit_due) {
		_sgl_vdp2_send();
		_sgl_system.commit_due = false;
	}

	/* The rotation parameter tables go to VDP2 VRAM in every V-blank, slSynch or not (scroll.md, slRparaInitSet;
	 * scroll.c, #521). //? Where in V-blank SGL copies them isn't measured: here before Janus commits the
	 * registers. */
	_sgl_rotation_commit();

	_sgl_synch_count_step();
	_sgl_system.vblank_in_count++;
}

/* What SGL writes to the SCU's IST after slIntFunction's function: 0080 (system.md, slIntFunction, #250), the SMPC's
 * System Manager bit alone (SCU User's Manual, 3.5 Interrupt Status Register, Figure 3.22, p.58: IST7). */
#define SGL_INTF_IST		SCU_IC_IST_SYSTEM_MANAGER
/* The interrupt mask the function runs at: 0, "so any interrupt can come in" (system.md). */
#define SGL_INTF_MASK		0

/* slIntFunction's function, from the end of Janus's V-blank-in handler, after the VDP2 registers' commit: SGL's
 * order is the interrupt, its transfer of the VDP2 registers, then the function (system.md, slIntFunction, #547).
 * The function runs at interrupt mask 0, then SGL writes 0080 to the SCU's IST. //? Whether SGL writes the IST with
 * no function set, and whether its mask goes back before or after that write, aren't measured: here only after a
 * function, and the mask back after the write. What follows a function that ends past the V-blank-out (system.md:
 * the program stops) is the chips' answer to these writes, not modelled here. */
static void
_sgl_vblank_in_after(void *work __unused)
{
	void (* const function)(void) = _sgl_system.int_function;

	if (function == NULL) {
		return;
	}

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(SGL_INTF_MASK);
	function();
	scu_ic_status_set(SGL_INTF_IST);
	cpu_intc_mask_set(mask);
}

void
slIntFunction(void (*function)(void))
{
	/* Another call replaces it; NULL leaves none (system.md). */
	_sgl_system.int_function = function;
}

static void
_sgl_vblank_out(void *work __unused)
{
	/* Every V-blank-out SGL writes FBCR 0000 (system.md, "One frame", at 66745). */
	MEMORY_WRITE(16, VDP1(FBCR), SGL_VDP1_FBCR);
	/* And then its DMA (at 66767): the list slSynch closed goes to VDP1 VRAM. */
	_sgl_list_upload();
	_sgl_system.vblank_out_count++;
}

/* SGL's copy of the rotation parameter tables starts as the tables the base state just wrote where RPTA points
 * (scroll.md, slRparaInitSet, #521), between the mode's bytes and the registers' write, where system.md's order has
 * it. */
static void
_sgl_first_rotation(void *work __unused)
{
	const uint32_t address = first_state_base_vdp2_vram[SGL_ROTATION_BLOCK].address;

	_sgl_rotation_init(address, (const uint8_t *)address);
}

/* Table 3, END: its 15 words list.c's, which the frames write the same way (#319). */
static void
_sgl_first_end(void *work __unused)
{
	_sgl_list_end_write(FIRST_STATE_BASE_VDP1_END);
}

/* The clock step alone: the 352 family's clock for bit 2 (sgl_internal.h). The slave isn't started again: Janus's
 * chips aren't started yet, and their start starts it (__sys_init_kept, below in slInitSystem). */
static void
_sgl_first_clock(uint16_t tv)
{
	const first_state_step_t step = {
		.kind = FIRST_STATE_CLOCK,
		.clock = {
			.horizontal = _sgl_tv_horizontals[(tv & SGL_TV_HRESO_BITS) >> SGL_TV_HRESO_SHIFT],
			.slave_restart = false
		}
	};

	first_state_set(&step, 1);
}

/* The rest of slInitSystem's state, in system.md's order (#255, #319, #350): the base state's VDP2 registers to the
 * shadow; VDP2 VRAM cleared; the base state's rotation parameter tables; the cell set in both regions; for the tv
 * argument, SPCTL's high-resolution sprite type (bit 3: 640 or 704 dots, system.md's sweep: 000C, which is m704's
 * list) and the bytes system.md gives for the three other modes it measured; the TV mode; the rotation tables'
 * copy; the shadow to the VDP2; VDP1's command tables 0 to 2, the words system.md says slInitSystem writes, then
 * their corner and centre for the display's size; END; the 32 grey Gouraud tables; color RAM; VDP1's registers.
 * The display's corner and centre are the rule all four measured modes keep (gen_first_state_base.py checks it
 * against system.md), the measured ones' own values; //? the other modes' command tables and VDP2 VRAM bytes are
 * not measured (#255): the rule for the first and the base state for the second. */
static uint32_t
_sgl_first_state(uint16_t tv, first_state_step_t *steps)
{
	uint32_t n = 0;

	steps[n++] = (first_state_step_t){ .kind = FIRST_STATE_VDP2_REGS, .vdp2_regs = first_state_base_vdp2_regs };
	steps[n++] = (first_state_step_t){ .kind = FIRST_STATE_VDP2_VRAM_CLEAR };
	steps[n++] = (first_state_step_t){
		.kind = FIRST_STATE_BYTES,
		.bytes = { first_state_base_vdp2_vram, first_state_base_vdp2_vram_count }
	};
	steps[n++] = (first_state_step_t){
		.kind = FIRST_STATE_BYTES,
		.bytes = { _sgl_cells, sizeof(_sgl_cells) / sizeof(_sgl_cells[0]) }
	};

	if ((tv & SGL_TV_HRESO_640) != 0) {
		steps[n++] = (first_state_step_t){
			.kind = FIRST_STATE_VDP2_REG_WORDS,
			.regs = { first_state_base_vdp2_regs_704x480, first_state_base_vdp2_regs_704x480_count }
		};
	}

	switch (tv) {
	case SGL_TV_320X240:
		steps[n++] = (first_state_step_t){
			.kind = FIRST_STATE_BYTES,
			.bytes = { first_state_base_vdp2_vram_320x240, first_state_base_vdp2_vram_320x240_count }
		};
		break;
	case SGL_TV_320X256:
		steps[n++] = (first_state_step_t){
			.kind = FIRST_STATE_BYTES,
			.bytes = { first_state_base_vdp2_vram_320x256, first_state_base_vdp2_vram_320x256_count }
		};
		break;
	case SGL_TV_704X480:
		steps[n++] = (first_state_step_t){
			.kind = FIRST_STATE_BYTES,
			.bytes = { first_state_base_vdp2_vram_704x480, first_state_base_vdp2_vram_704x480_count }
		};
		break;
	default:
		break;
	}

	steps[n++] = (first_state_step_t){
		.kind = FIRST_STATE_TV_MODE,
		.tv_mode = {
			.interlace = ((tv & SGL_TV_INTERLACE) != 0) ? VDP2_TVMD_INTERLACE_DOUBLE : VDP2_TVMD_INTERLACE_NONE,
			.horizontal = _sgl_tv_horizontals[(tv & SGL_TV_HRESO_BITS) >> SGL_TV_HRESO_SHIFT],
			.vertical = _sgl_tv_verticals[tv & SGL_TV_VRESO_BITS]
		}
	};
	steps[n++] = (first_state_step_t){
		.kind = FIRST_STATE_CALL,
		.call = { .handler = _sgl_first_rotation, .work = NULL }
	};
	/* "8 of 8 variants wrote VDP2 during the call" (system.md, slInitSystem): the copy goes to VDP2 now. */
	steps[n++] = (first_state_step_t){ .kind = FIRST_STATE_VDP2_REGS_WRITE };
	/* Only the words system.md says slInitSystem writes (#319, #350): the others, table 2's that follow the IP and
	 * every table's 16th among them, keep what was in VDP1 VRAM, which libsgl's start leaves as the BIOS left it
	 * (#269). */
	steps[n++] = (first_state_step_t){
		.kind = FIRST_STATE_VDP1_CMDT,
		.cmdt = {
			.first = SGL_CMDT_FIRST,
			.count = SGL_CMDT_COUNT,
			.words = first_state_base_vdp1_cmdt,
			.masks = first_state_base_vdp1_cmdt_masks
		}
	};
	steps[n++] = (first_state_step_t){
		.kind = FIRST_STATE_VDP1_CMDT_DISPLAY,
		.cmdt_display = {
			.system_clip = FIRST_STATE_BASE_VDP1_SYSTEM_CLIP,
			.user_clip = FIRST_STATE_BASE_VDP1_USER_CLIP,
			.local = FIRST_STATE_BASE_VDP1_LOCAL
		}
	};
	steps[n++] = (first_state_step_t){
		.kind = FIRST_STATE_CALL,
		.call = { .handler = _sgl_first_end, .work = NULL }
	};
	steps[n++] = (first_state_step_t){
		.kind = FIRST_STATE_WORDS,
		.words = {
			first_state_base_vdp1_greys_address, first_state_base_vdp1_greys, first_state_base_vdp1_greys_count
		}
	};
	steps[n++] = (first_state_step_t){
		.kind = FIRST_STATE_BYTES,
		.bytes = { first_state_base_cram, first_state_base_cram_count }
	};
	steps[n++] = (first_state_step_t){
		.kind = FIRST_STATE_VDP1_REGS,
		.regs = { first_state_base_vdp1_regs, first_state_base_vdp1_regs_count }
	};

	assert(n <= SGL_FIRST_STEPS_MAX);

	return n;
}

void
slInitSystem(uint16_t tv, TEXTURE *textures, int8_t frames)
{
	/* The clock the mode runs on (_sgl_first_clock, #269), changed only through the boot ROM's routine: the manual says
	 * that applications must not issue this command themselves, and must instead use the SATURN boot ROM's clock
	 * change routine (ST-169-R1, CKCHG352 p. 30, CKCHG320 p. 31). It is the first thing slInitSystem does, before its
	 * own code writes any chip register (system.md, "TV_704x480: the clock change", #435, #514): the boot ROM's code
	 * sends RESDISA, sets the SCU's AIACK and AREF to 0 and sends CKCHG352; after the command's end it sets the SCU up
	 * again, and the BIOS's code in low work RAM masks and clears the SCU's interrupts and sends RESENAB. The routine
	 * leaves VDP1, VDP2, the SCU and the SCSP at their power-on values and the slave off (ST-169-R1, the same pages),
	 * so it goes before Janus's chips start, which __sys_init_kept does below, the slave included; __vdp_init_kept
	 * doesn't change the clock back. Without it TV_704x480 ran on the 320 mode's clock, every field 6.6% longer than
	 * NTSC's, and the sound CPU ran that much more in each (#269). Until #514 libsgl sent its RESENAB first, and the
	 * verdict had its CKCHG352 35,889 master cycles before SGL's. //? Only TV_704x480 is measured (system.md): the
	 * other modes of the 352 family, and a second slInitSystem, change the clock here too. */
	_sgl_first_clock(tv);

	_sgl_system.tv = tv;
	_sgl_system.textures = textures;
	_sgl_system.frames = frames;
	_sgl_system.dynamic_frame = false;
	_sgl_system.commit_due = false;

	/* SynchConst is the third argument's size, 1, 2, 3 for 1, 2, 3 and 1, 2 for -1, -2, and SynchCount one less
	 * (system.md, #257). TV_704x480 with 1 gave 2: the interlaced mode's two fields. //? 0, and the other
	 * interlaced modes, are not measured (#257): one, and two fields for every interlaced mode. */
	SynchConst = (frames == 0) ? 1 : (uint8_t)abs(frames);
	if ((tv & SGL_TV_INTERLACE) == SGL_TV_INTERLACE) {
		SynchConst *= SGL_INTERLACE_FIELDS;
	}
	SynchCount = (int8_t)(SynchConst - 1);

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

	first_state_step_t steps[SGL_FIRST_STEPS_MAX];

	first_state_set(steps, _sgl_first_state(tv, steps));
	vdp2_tvmd_display_res_get(&_sgl_system.width, &_sgl_system.height);

	/* Half the screen's width: 160.0 with 320 dots, 352.0 with 704 (system.md, MsScreenDist), the distance of a
	 * field of view of 90 degrees, whose half's tangent is 1. //? The other widths are not measured (#257): half of
	 * them too. */
	_sgl_system.screen_dist = math3d_view_distance_tan_calc((int16_t)_sgl_system.width, SGL_SCREEN_TAN_HALF);
	MsScreenDist = _sgl_system.screen_dist;

	_sgl_list_init(_sgl_system.width, _sgl_system.height);

	vdp_sync_vblank_in_set(_sgl_vblank_in, NULL);
	vdp_sync_vblank_in_after_set(_sgl_vblank_in_after, NULL);
	vdp_sync_vblank_out_set(_sgl_vblank_out, NULL);
}

void
slSynch(void)
{
	/* system.md, SynchCount, checked there on 110 calls: with SynchCount at c (a signed byte) and SynchConst at
	 * k, c of 0 or more waits c + 1 V-blank-ins and returns after the V-blank-out that follows the last, leaving
	 * k - 1; c below 0 returns at once, leaving c + k. The copy of the registers goes to VDP2 at the first
	 * V-blank-in. Called inside the vertical blank (after a V-blank-in, before its V-blank-out) with c at 0, in
	 * the runs where SynchCount stays at 0, it returns at that V-blank-out with no V-blank-in (system.md, 9
	 * runs). //? The same call where SynchCount goes below 0 or back to 1, and which V-blank-in carries the copy
	 * against the slSynch, are not measured (#257): those wait a V-blank-in. */
	const int8_t c = SynchCount;
	const uint8_t k = SynchConst;

	/* First, so that the registers and the list are one frame's. */
	_sgl_list_close();

	_sgl_system.commit_due = true;

	/* MsScreenDist written by the program does not last: slSynch puts back slPerspective's (#257). */
	MsScreenDist = _sgl_system.screen_dist;

	/* A slSynch that returns at once leaves its list unsent: only one that waits for a V-blank gets its frame's
	 * list to the VDP1 (system.md, slSynch, "A slSynch that returns at once", #510). //? Measured with the next
	 * slSynch made before any V-blank; that a V-blank-out between the two sends nothing is the spec's sentence. */
	if (c < 0) {
		SynchCount = (int8_t)(c + k);
		return;
	}

	_sgl_list_send();

	const bool stays_at_zero = !_sgl_synch_count_goes_on();

	if (!((c == 0) && stays_at_zero && vdp2_tvmd_vblank_in())) {
		const uint32_t target = _sgl_system.vblank_in_count + (uint32_t)c + 1;

		while ((int32_t)(_sgl_system.vblank_in_count - target) < 0) {
		}
	}

	const uint32_t out = _sgl_system.vblank_out_count;

	while (_sgl_system.vblank_out_count == out) {
	}

	SynchCount = (int8_t)(k - 1);
}

bool
slDynamicFrame(uint16_t on)
{
	/* Every value returned 1 (system.md, round 2). //? What ON changes in the frames' pacing is not measured
	 * (#255): kept, not used. */
	_sgl_system.dynamic_frame = (on != OFF);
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
