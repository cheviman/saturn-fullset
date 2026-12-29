/**
 *    Name:         system.c
 *    Description:  SGL's system module (#18): slInitSystem's base state, the frame and slSynch, the display on
 *                  and off, the DMA copies, from spec/sgl/system.md
 *    Version:      0.23.0
 *    Created:      28-11-2026
 *    Modified:     05-12-2026 (0.4.1: #350's table words and END's 15, #319)
 *                  05-12-2026 (0.5.0: the BIOS's exception vectors and sgl_crash_screen_set, #364)
 *                  07-12-2026 (0.5.1: the on-chip vectors are Janus's services' when asked for, #504)
 *                  07-12-2026 (0.6.0: the clock change first, as system.md gives it, #514)
 *                  07-12-2026 (0.6.1: the tv modes in sgl_internal.h, which list.c reads too, #505)
 *                  08-12-2026 (0.7.0: slIntFunction, from Janus's last V-blank-in callback, #547)
 *                  08-12-2026 (0.8.0: SGL's copy is Janus's register shadow, sent by the V-blank-in itself, #571)
 *                  08-12-2026 (0.8.1: slTVOff through Janus's register-level calls, #581)
 *                  09-12-2026 (0.9.0: the BIOS's exception vectors and the crash screen are Janus's start's
 *                  description, start.c, and sys_crash_screen_set, #583)
 *                  09-12-2026 (0.10.0: the frame's count, slSynch's wait and the V-blank steps are Janus's vdp_frame,
 *                              given SGL's choices; the registers go by an SCU DMA, #582)
 *                  09-12-2026 (0.11.0: slInitSystem's state is Janus's first state, SGL's description of it, #584)
 *                  14-12-2026 (0.12.0: the TV mode with the display off, the call's first VDP2 write, #568)
 *                  14-12-2026 (0.13.0: the transfer list's room, transfer.c's slTransferEntry, #788)
 *                  15-12-2026 (0.13.1: DMA_ScuMemCopy's write step is Janus's, the destination's, #795)
 *                  16-12-2026 (0.14.0: with slIntFunction's function, the INTBACK after it, as SGL does, #835)
 *                  21-12-2026 (0.15.0: each INTBACK fills Smpc_Peripheral and Smpc_Status, #932)
 *                  22-12-2026 (0.15.1: slDMACopy and DMA_ScuMemCopy purge the cache of what they wrote, #938)
 *                  24-12-2026 (0.16.0: the ports' registers and the first INTBACK are the call's, as SGL's; the
 *                              INTBACK a function leaves no time for goes from the V-blank-out, #486)
 *                  24-12-2026 (0.17.0: the PCM sounds' copy in the frame, #935)
 *                  24-12-2026 (0.17.1: the IST write marked as SGL's exception, #1006)
 *                  24-12-2026 (0.18.0: the registers go every SynchConst V-blank-ins, slSynch or not, #933)
 *                  25-12-2026 (0.19.0: the rotation tables go only with RBG0 or RBG1 on, #1041; the banks of
 *                              slScrAutoDisp's reads start here, #1040)
 *                  25-12-2026 (0.20.0: slDMACopy purges the whole cache and DMA_ScuMemCopy nothing, nor waits, #981)
 *                  25-12-2026 (0.21.0: slIntFunction's function may last past the V-blank-out, and slInitSystem clears
 *                              it, #1045; one INTBACK a slSynch interval, and the entries filled at it, #948)
 *                  29-12-2026 (0.21.1: DMA_ScuMemCopy's SGL exception for what Janus's DMA asserts, #1154)
 *                  29-12-2026 (0.22.0: SynchCount steps at the V-blank-out, and every slSynch leaves its list waiting,
 *                              #550)
 *                  29-12-2026 (0.23.0: FBCR at each V-blank-out by SynchConst, SynchCount, the mode and the dynamic
 *                              frame, and slDynamicFrame, #1206)
 *    Author:       Sebastian Toyos
 *
 *    slInitSystem's state is Janus's first_state_set (kernel/sys/first-state.h, #584) run with SGL's description:
 *    Janus's base state, which gen_first_state_base.py writes from system.md's "The state slInitSystem and the frames
 *    leave" (#255), and the changes system.md gives for the tv argument, in system.md's order. What it leaves open is
 *    //? at its place. Of VDP1's command tables it writes only the words system.md says slInitSystem writes (#319,
 *    #350).
 *
 *    What the BIOS left in VDP1 VRAM and color RAM is kept: a program on libsgl starts through Janus's start with
 *    SGL's description, which leaves the chips (start.c, #583), and slInitSystem starts Janus's chips without its
 *    clears (#269). SGL's own 19552 bytes of character data in VDP2 VRAM are not libsgl's to give: system.md gives
 *    them only as places, sizes and hashes. The two 9664-byte regions get Janus's cell set instead
 *    (first_state_cells, gen_first_state_cells.py, #362, #584), one block in the program that the judge can find
 *    and replace with SGL's on the spec side's machine; the two small tables are the base state's.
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
#include <cd-block.h>
#include <cpu/cache.h>
#include <cpu/dmac.h>
#include <cpu/job.h>
#include <cpu/intc.h>
#include <scu/dma.h>
#include <scu/ic.h>
#include <scu-internal.h>
#include <smpc/peripheral.h>
#include <smpc/port.h>
#include <smpc/smc.h>
#include <sys/first-state.h>
#include <vdp.h>

#include <gamemath/math3d.h>

#include "list_internal.h"
#include "math_internal.h"
#include "sgl_internal.h"

#include "include/libsgl.h"

/* Janus's chips without its clears (kernel/sys/init.c, #269). The master's CPU exceptions, vectors 4 to 12, stay
 * the BIOS's when they start, as slInitSystem and the 8 frames after it change none of the master's vector table
 * (system.md, "The exception vectors", #364): Janus's start's description, start.c's SYS_START_EXCEPTIONS_BIOS
 * (#583), and Janus's sys_crash_screen_set puts its screen there. */
extern void __sys_init_kept(void);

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

/* The asm's references to vdp2_regs_shadow are ones LTO doesn't see, and Janus's name for the shadow is an alias
 * (vdp-internal.c): with no reference of C's to it, a program that calls nothing else naming the shadow links
 * without the name, and VDP2_EXTEN and VDP2_RAMCTL are undefined (sgl_handover's exten and ramctl discs, #584).
 * Until #584 slInitSystem's copy of the base state into the shadow was that reference. */
static vdp2_ioregs_t * const _sgl_shadow_named __attribute__((used)) = &vdp2_regs_shadow;

/* The variables SaturnRingLib declares itself (system.md, #257): their type and size are interface.json's.
 * SynchConst and SynchCount are the frame's (_sgl_frame, below). */
FIXED MsScreenDist;

/* An interlaced frame's two fields (ST-058-R2, TVMD LSMD). */
#define SGL_INTERLACE_FIELDS	2

/* TVMD's fields (VDP2 User's Manual ST-058-R2, TVMD): DISP bit 15, LSMD bits 7 and 6. */
#define TVMD_DISP		0x8000
#define TVMD_LSMD_DOUBLE	0x00C0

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

/* Smpc_Peripheral and Smpc_Status filled from each INTBACK (peripheral.c, #932): named weakly, so a program that reads
 * neither links nothing of it and its INTBACKs stay as they were. */
extern void _sgl_peripheral_frame(void) __weak;
extern void _sgl_peripheral_status(const uint8_t *oregs) __weak;

/* Whether this V-blank-in has the INTBACK: one for each slSynch interval, in the V-blank-in that sends its registers
 * (peripheral.md, "When they change"; system.md, slIntFunction), which is the one that finds SynchCount at 0 or below
 * (it steps at the V-blank-out, so a frame's last V-blank-in finds it at 0).
 * Smpc_Peripheral gets what the INTBACK before it read. */
static bool _sgl_intback_due(void);

/* SGL's INTBACK at every frame (system.md, "One frame with nothing drawn": IREG0 00, IREG1 08, IREG2 F0, #486): no
 * SMPC status (IREG0's bit 0 at 0), and IREG1 08, PEN with OPE 0, the acquisition time optimized, and both ports in
 * 15-byte mode (P1MD and P2MD 00; ST-169-R1 figure 3.8, Janus's smpc_peripheral.c's IREG1 layout). */
static const smpc_peripheral_intback_t _sgl_intback = {
	.status = false,
	.optimized = true,
	.ports_15byte = true,
	.deferred = false,
	.due = _sgl_intback_due,
	.status_ready = _sgl_peripheral_status
};

/* With slIntFunction's function, SGL's INTBACK goes after it, from its V-blank-in work (#835): Janus's
 * after_callbacks, which keeps it in ST-169-R1's window (p.17; p.56) and sends none where the function runs past
 * V-BLANK-OUT, or ends in its last 50 us.
 * SGL exception: there SGL sends it anyway, past V-BLANK-OUT: in every field of intf_f1_6800, 7726 to 7867 master
 * cycles after it (system.md, slIntFunction, #1000); missed sends ours there too, after the V-BLANK-OUT's interrupt,
 * which after_pass (_sgl_frame_init) lets through at the function's end.
 * Where it ends in the last 50 us before V-BLANK-OUT ours goes past it too, as SGL's does (intf_f1_6200): from the
 * V-BLANK-OUT's own work (_sgl_intback_owed). Sent at once it would keep the V-blank-in's handler past the
 * V-BLANK-OUT's interrupt (#486). */
static bool _sgl_intback_owed;

/* VCNT in the blank's last line, where the V-BLANK-OUT's interrupt comes (#899; #604's 3-604 fieldsctl, on the
 * console). */
#define SGL_VCNT_LAST_LINE	511

static void
_sgl_intback_missed(void)
{
	/* //? With DISP at 0 TVSTAT's VBLANK reads 1 all the time (ST-058-R2, TVSTAT, p. 21): an INTBACK past the
	 * V-BLANK-OUT then waits for the next one. */
	if (vdp2_tvmd_vblank_in()) {
		vdp2_tvmd_extern_latch();
		if (vdp2_tvmd_vcount_get() != SGL_VCNT_LAST_LINE) {
			_sgl_intback_owed = true;
			return;
		}
	}
	smpc_peripheral_intback_issue();
}

/* The PCM sounds' copy, in every V-blank-out (sound.md, slPCMOn: SGL's is in the V-blank-in, by DMA). It's set by the first
 * slPCMOn (pcm.c), so a program without one doesn't link the sound driver's calls. */
void (*volatile _sgl_pcm_frame)(void) = NULL;

static void
_sgl_frame_out(void *work __unused)
{
	void (* const pcm_frame)(void) = _sgl_pcm_frame;

	if (_sgl_intback_owed) {
		_sgl_intback_owed = false;
		smpc_peripheral_intback_issue();
	}
	if (pcm_frame != NULL) {
		pcm_frame();
	}
}

static const smpc_peripheral_intback_t _sgl_intback_after_function = {
	.status = false,
	.optimized = true,
	.ports_15byte = true,
	.deferred = false,
	.after_callbacks = true,
	.missed = _sgl_intback_missed,
	.due = _sgl_intback_due,
	.status_ready = _sgl_peripheral_status
};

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

/* The DMA copies: slDMACopy's by the SH-2's DMA controller, channel 0, and DMA_ScuMemCopy's by the SCU's level 0, as
 * SGL's (system.md, slDMACopy, #981, and DMA_ScuMemCopy, #251). */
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

/* Aligned to the cache's line: it runs before slIntFunction's function at every V-blank-in, from a cold cache (#1001). */
static bool __aligned(16)
_sgl_intback_due(void)
{
	/* This field's V-blank-out, which steps the count, is still to come */
	if (_sgl_frame.count > 0) {
		return false;
	}

	if (_sgl_peripheral_frame != NULL) {
		_sgl_peripheral_frame();
	}

	return true;
}

/* SynchCount at a V-blank-out (system.md, SynchCount, #550: not at the V-blank-in): it goes down by one while above 0; at 0 it stays
 * (VDP_FRAME_LATE_KEPT), or goes on below 0 as a signed byte where slInitSystem's third argument was positive and
 * SynchConst is above 1 (VDP_FRAME_LATE_MADE_UP in frames of SGL_LATE_FIELDS or more), or, in the one interlaced mode
 * measured (TV_704x480), goes back to 1 (VDP_FRAME_LATE_RELOAD to SGL_INTERLACE_RELOAD). //? What decides it beyond
 * those runs is not measured (#257). */
#define SGL_LATE_FIELDS		2
#define SGL_INTERLACE_RELOAD	1

/* The copy, Janus's shadow, goes to VDP2 in the transfer after a V-blank-in: 144 writes of a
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

/* What slIntFunction's function lets through at its end: a V-blank-out that came during it (system.md, slIntFunction,
 * #1000), which the BIOS keeps masked in IMS while the V-blank-in's handler runs. */
#define SGL_INTF_PASS		SCU_IC_MASK_VBLANK_OUT
/* The interrupt mask the function runs at: 0, "so any interrupt can come in" (system.md). */
#define SGL_INTF_MASK		0
/* Every interrupt but the NMI held (SR's I3-I0, SH7604 Hardware Manual 2.1.2, p. 16): slIntFunction's change. */
#define SGL_MASK_ALL		15
/* What SynchCount reads while slDynamicFrame's call waits for the VDP1 (system.md, slDynamicFrame, #1206). */
#define SGL_DYNAMIC_HELD_COUNT	3
/* slDynamicFrame's OFF (SGL's sl_def.h). //? system.md gives ON and OFF; every other value returned 1 and what it does
 * to the frames isn't measured: ON here. */
#define SGL_DYNAMIC_OFF		0
/* The steps slInitSystem moves SGL's generator (sprite.md, "The generator", #509). */
#define SGL_RANDOM_INIT_STEPS	5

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

/* At the V-blank-out that finds SynchCount at 0 or below, after FBCR (system.md, "One frame", at 66767, and "When a
 * frame's list goes to the VDP1", #550): the list the last slSynch closed goes to VDP1 VRAM, whether that slSynch
 * waited or returned at once. list.c's ready flag is set and taken at once: the frame says when. //? A V-blank-out
 * that comes while the slave still makes the list's polygons isn't measured: our slSynch draws the models before the
 * list waits, so none goes until it has. */
static void
_sgl_frame_list(void *work __unused)
{
	_sgl_list_send();
	_sgl_list_upload();
}

/* The frame's change and late rules by the dynamic frame (system.md, SynchCount and "What FBCR gets at each
 * V-blank-out", #1206): with it the count stays at 0 and a late frame isn't made up; without it the count goes on
 * below 0 where SynchConst is above 1 (_sgl_frame.late_fields). Each is a byte, which a V-blank-out between the two
 * finds old or new. */
static void
_sgl_frame_dynamic_set(bool dynamic)
{
	_sgl_frame.change = dynamic ? VDP_FRAME_CHANGE_DRAWN : VDP_FRAME_CHANGE_FIELDS;
	_sgl_frame.late = dynamic ? VDP_FRAME_LATE_KEPT : VDP_FRAME_LATE_MADE_UP;
}

/* SGL's frame, each choice an option of Janus's vdp_frame:
 * - SynchConst is the third argument's size, 1, 2, 3 for 1, 2, 3 and 1, 2 for -1, -2, and SynchCount one less
 *   (system.md, #257). TV_704x480 with 1 gave 2: the interlaced mode's two fields. //? 0, and the other interlaced
 *   modes, are not measured (#257): one, and two fields for every interlaced mode.
 * - the late rules above;
 * - the count stepped at the V-blank-out, and every slSynch leaving its list waiting in place of the one that waited,
 *   which goes at the V-blank-out that finds the count at 0 or below, before taking its 1 from it (system.md, "When
 *   a frame's list goes to the VDP1", #550; with SynchConst 1, where the count stays at 0, records/synch_late.txt's
 *   run f1). //? A late frame with a negative third argument, where the count stays at 0 too, is not measured: the
 *   same rule here;
 * - the registers by the DMA above, once each SynchConst V-blank-ins, slSynch or not: "once each SynchConst
 *   V-blank-ins" (system.md, #257), and in the program whose slSynch never returned "SGL's VDP2 transfer ... went on
 *   too" (slIntFunction). SaturnRingLib's "CD - Folders" turns the display on, prints and calls no slSynch: asked for
 *   by slSynch, its screen stayed black (#933). //? Which V-blank-in of the SynchConst carries them isn't measured:
 *   here the last, whose V-blank-out takes the list;
 * - the rotation parameter tables to VDP2 VRAM at every V-blank-in, slSynch or
 *   not, in which SGL's copy of BGON has RBG0 or RBG1 on (scroll.md, slRparaInitSet, #934; scroll.c, #521, #1041),
 *   Janus's VDP_FRAME_ROTATION_SHOWN. //? Where in V-blank SGL copies them isn't measured: here after
 *   the registers' transfer starts;
 * - slIntFunction's function at the end of Janus's V-blank-in handler, after the registers: SGL's order is the
 *   interrupt, its transfer of the VDP2 registers, then the function (system.md, slIntFunction, #547), at interrupt
 *   mask 0; then the mask goes to 15, 0080 is written to the SCU's IMS and IST, and at mask 0 again a V-blank-out that
 *   came during the function is taken, before the INTBACK (#562, #1000). Here the same order with after_pass, which lets
 *   that one through.
 *   Not written: SGL's IST 0080, nor IMS 0080, with a function or without one (docs/decisions.md, #1045). Its IMS
 *   write opens every source but the SMPC's, whose interrupt Janus's INTBACK needs, so its IST write finds waiting only
 *   what hadn't gone to the CPU. The BIOS keeps the program's other sources masked until this handler ends, so an IST
 *   write here would drop their requests: a timer's, a sprite end's;
 * - FBCR at each V-blank-out as system.md's "What FBCR gets at each V-blank-out" (#1206): without interlace by
 *   SynchConst and SynchCount (VDP_FRAME_CHANGE_FIELDS), or, with the dynamic frame (a negative third argument, or
 *   slDynamicFrame(ON)), when the VDP1 has drawn (VDP_FRAME_CHANGE_DRAWN); with interlace by the field
 *   (VDP_FRAME_CHANGE_FIELD). Then the list. //? SGL sends the list that was sent again at every V-blank-out of a late
 *   frame; here VDP1 VRAM keeps it and it isn't sent again. //? The four frames slInitSystem itself runs, and the FBCR
 *   word they leave (0003 where SynchConst is above 1), aren't run here: FBCR stays at 0000 until the frame's first
 *   write.
 * No slIntFunction function: slInitSystem clears it (below). */
static void
_sgl_frame_init(uint16_t tv, int8_t frames)
{
	uint8_t fields = (frames == 0) ? 1 : (uint8_t)abs(frames);

	if ((tv & SGL_TV_INTERLACE) == SGL_TV_INTERLACE) {
		fields *= SGL_INTERLACE_FIELDS;
	}

	vdp_frame_init(&_sgl_frame, fields);

	_sgl_frame_dynamic_set(frames < 0);
	_sgl_frame.change_interlaced = VDP_FRAME_CHANGE_FIELD;
	_sgl_frame.late_interlaced = VDP_FRAME_LATE_RELOAD;
	_sgl_frame.late_fields = SGL_LATE_FIELDS;
	_sgl_frame.reload = SGL_INTERLACE_RELOAD;
	_sgl_frame.count_at = VDP_FRAME_COUNT_VBLANK_OUT;
	_sgl_frame.list_each_wait = true;
	_sgl_frame.regs = SGL_REGS;
	_sgl_frame.regs_level = SGL_REGS_LEVEL;
	_sgl_frame.regs_wait = SGL_REGS_WAIT;
	_sgl_frame.regs_each = true;
	_sgl_frame.rotation = VDP_FRAME_ROTATION_SHOWN;
	_sgl_frame.after_mask = SGL_INTF_MASK;
	_sgl_frame.after_pass = SGL_INTF_PASS;

	vdp_frame_close_set(&_sgl_frame, _sgl_frame_close, NULL);
	vdp_frame_list_set(&_sgl_frame, _sgl_frame_list, NULL);
	vdp_frame_out_set(&_sgl_frame, _sgl_frame_out, NULL);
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
	smpc_peripheral_intback_set((function != NULL) ? &_sgl_intback_after_function : &_sgl_intback);
	cpu_intc_mask_set(mask);
}

/* SGL's copy of the rotation parameter tables starts as the tables the base state just wrote where RPTA points
 * (scroll.md, slRparaInitSet, #521), between the mode's bytes and the registers' write, where system.md's order has
 * it. */
static void
_sgl_first_rotation(void *work __unused)
{
	const uint32_t address = first_state_base_vdp2_vram[SGL_ROTATION_BLOCK].address;

	_sgl_rotation_init(address, (const uint8_t *)address);
	/* The scroll module's other state, where slScrAutoDisp puts the reads (#1040). */
	_sgl_banks_init();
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
 * shadow; the TV mode, written to TVMD at once with the display off, slInitSystem's first VDP2 register write
 * (system.md, "The first VDP2 write", #568: 0100 in m224, 01D3 in m704, before the call's next V-blank-in; DISP comes
 * on after one, with the shadow's write below); VDP2 VRAM cleared; the base state's rotation parameter tables; the
 * cell set in both regions; for the tv argument, SPCTL's high-resolution sprite type (bit 3: 640 or 704 dots,
 * system.md's sweep: 000C, which is m704's list) and the bytes system.md gives for the three other modes it
 * measured, the rotation tables' screen start by the display's size for the others (FIRST_STATE_VDP2_ROTATION_START,
 * #677); the rotation tables' copy; the shadow to the VDP2; VDP1's command tables 0 to 2, the words system.md says
 * slInitSystem writes, then their corner and centre for the display's size; END; the 32 grey Gouraud tables; color
 * RAM; VDP1's registers.
 * The display's corner and centre are the rule all four measured modes keep (gen_first_state_base.py checks it
 * against system.md), the measured ones' own values, and so is the rotation tables' screen start, which the other
 * modes take by the same rule (gen_first_state_base.py checks it too); //? the other modes' command tables and
 * rotation tables are our choice until measured (#255, #677). */
static uint32_t
_sgl_first_state(uint16_t tv, first_state_step_t *steps)
{
	uint32_t n = 0;

	steps[n++] = (first_state_step_t){ .kind = FIRST_STATE_VDP2_REGS, .vdp2_regs = first_state_base_vdp2_regs };
	/* After the registers' shadow, whose TVMD gives BDCLMD (bit 8 of 0100 and 01D3), and before VDP2 VRAM's clear,
	 * which lasts past the first V-blank-in. The 704 by 480 words below don't hold TVMD. */
	steps[n++] = (first_state_step_t){
		.kind = FIRST_STATE_TV_MODE,
		.tv_mode = {
			.interlace = ((tv & SGL_TV_INTERLACE) != 0) ? VDP2_TVMD_INTERLACE_DOUBLE : VDP2_TVMD_INTERLACE_NONE,
			.horizontal = _sgl_tv_horizontals[(tv & SGL_TV_HRESO_BITS) >> SGL_TV_HRESO_SHIFT],
			.vertical = _sgl_tv_verticals[tv & SGL_TV_VRESO_BITS],
			.display_off_write = true
		}
	};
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
	case TV_320x224:
		break;
	case TV_320x240:
		steps[n++] = (first_state_step_t){
			.kind = FIRST_STATE_BYTES,
			.bytes = { first_state_base_vdp2_vram_320x240, first_state_base_vdp2_vram_320x240_count }
		};
		break;
	case TV_320x256:
		steps[n++] = (first_state_step_t){
			.kind = FIRST_STATE_BYTES,
			.bytes = { first_state_base_vdp2_vram_320x256, first_state_base_vdp2_vram_320x256_count }
		};
		break;
	case TV_704x480:
		steps[n++] = (first_state_step_t){
			.kind = FIRST_STATE_BYTES,
			.bytes = { first_state_base_vdp2_vram_704x480, first_state_base_vdp2_vram_704x480_count }
		};
		break;
	default:
		steps[n++] = (first_state_step_t){
			.kind = FIRST_STATE_VDP2_ROTATION_START,
			.rotation_start = { first_state_base_vdp2_vram[SGL_ROTATION_BLOCK].address }
		};
		break;
	}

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
	/* Before it, no model of an earlier call left to the slave, which the routine stops (#1043). */
	_sgl_list_finish();
	_sgl_first_clock(tv);

	_sgl_system.tv = tv;
	_sgl_system.textures = textures;
	_sgl_system.frames = frames;

	/* A function given to slIntFunction before slInitSystem is lost: neither the call nor the frames after it call it
	 * (system.md, slIntFunction, #562). */
	slIntFunction(NULL);

	/* SynchConst and SynchCount, and the frame's other options: SGL's (_sgl_frame_init). */
	_sgl_frame_init(tv, frames);

	/* The stack holds only the current matrix, the unit one (system.md, "The matrix stack"). */
	_sgl_matrix_reset();

	/* Both ports the SMPC's before any command: their pins inputs, IOSEL and EXLE at 0 (system.md, "What slInitSystem
	 * writes to the chips' registers": DDR1 00, DDR2 00, IOSEL 00 and EXLE 00 twice each, then RESENAB, #486). A
	 * program that had a port in SH-2 direct mode gets it back read by INTBACK (ST-169-R1 figure 3.2). */
	for (uint8_t port = 1; port <= MAX_PORTS; port++) {
		smpc_port_direction_set(port, 0x00);
	}

	for (uint8_t port = 1; port <= MAX_PORTS; port++) {
		smpc_port_direct_set(port, false);
	}

	for (uint8_t port = 1; port <= MAX_PORTS; port++) {
		smpc_port_latch_set(port, false);
	}

	/* RESENAB, the first SMPC command slInitSystem's own code sends (system.md): after the clock change, whose
	 * routine sends one of its own at its end. */
	smpc_smc_resenab_call();

	/* Janus's chips start here, not before main (#269): Janus's start left them, as SGL's does (start.c's
	 * SYS_START_CHIPS_LEFT, #583), so the CPU, the SCU, the V-blank handlers and the VDPs' state start now, without
	 * __sys_init's clears of VDP1 VRAM, the frame buffers and color RAM, which SGL keeps as the BIOS left them.
	 * That start sends SSHOFF and SSHON, slInitSystem's next SMPC commands, to start Janus's slave (cpu_dual.c).
	 * //? SGL's slave runs SGL's own code, which spec/ doesn't describe: Janus's slave loop stands for it (#238).
	 * The master's exception vectors stay the BIOS's, and Janus's stack guard off, as SGL arms none (system.md,
	 * "What slInitSystem writes to the chips' registers" names no UBC register): start.c's description (#583). */
	__sys_init_kept();

	first_state_step_t steps[SGL_FIRST_STEPS_MAX];

	first_state_set(steps, _sgl_first_state(tv, steps));
	/* Five steps of SGL's generator, which slInitSystem doesn't set (sprite.md, "The generator", #509, #774:
	 * the same five in TV_704x480 and with frame counts of 2 and -1). //? Where in the call isn't measured. */
	lcg_steps(&_sgl_random, SGL_RANDOM_INIT_STEPS);
	vdp2_tvmd_display_res_get(&_sgl_system.width, &_sgl_system.height);

	/* The peripherals, read with INTBACK after every V-blank-in from here on (#486; system.md, "One frame with
	 * nothing drawn" and slCheckIntBackSet): Janus's collection with SGL's parameters, IREG0 00, IREG1 08 and IREG2
	 * F0 (_sgl_intback). After the first state, so that TVMD stays the call's first VDP2 write before its next
	 * V-blank-in in m704 too (#568). */
	smpc_peripheral_init();
	/* The guns of the ports are the program's, which slSetPortSelect1 makes direct (peripheral.md, "The Stunner"), and
	 * no INTBACK but the first asks for the status until SMPC_GETSTS. */
	smpc_peripheral_guns_auto_set(false);
	smpc_peripheral_intback_status_every_set(false);
	smpc_peripheral_intback_set(&_sgl_intback);

	/* The first one with the status, IREG0 01 and then the continue, 80, as SGL's first is (system.md, "What
	 * slInitSystem writes to the chips' registers", #486): Smpc_Status's (#932), and Janus's clock and SMEM. */
	smpc_peripheral_intback_status_request();

	/* Half the screen's width: 160.0 with 320 dots, 352.0 with 704 (system.md, MsScreenDist), the distance of a
	 * field of view of 90 degrees, whose half's tangent is 1. //? The other widths are not measured (#257): half of
	 * them too. */
	_sgl_system.screen_dist = math3d_view_distance_tan_calc((int16_t)_sgl_system.width, SGL_SCREEN_TAN_HALF);
	MsScreenDist = _sgl_system.screen_dist;

	_sgl_list_init(_sgl_system.width, _sgl_system.height);

	/* The transfer list's 20 copies a frame, empty (slTransferEntry, transfer.c, #788): Janus's frame list, which
	 * Janus's chips' start above made with its own room. */
	_sgl_transfer_init();

	vdp_frame_start(&_sgl_frame);
}

void
slSynch(void)
{
	/* Janus's frame end with SGL's choices (_sgl_frame_init), against system.md's SynchCount, checked there on 110
	 * calls: with SynchCount at c (a signed byte) and SynchConst at k, c of 0 or more waits c + 1 V-blank-outs and
	 * returns after the last, leaving k - 1; c below 0 returns at once, leaving c + k. Called in the active display
	 * those are c + 1 V-blank-ins; called inside the vertical blank (after a V-blank-in, before its V-blank-out) with
	 * c at 0 it returns at that V-blank-out with no V-blank-in, and with SynchConst 2 and 3 and c at 1 and 2 it lasts
	 * 1 and 2 (system.md, SynchCount, #550). Either way its list waits (_sgl_frame_init). The copy of
	 * the registers goes to VDP2 at the last V-blank-in of the frame. //? The same call where SynchCount goes back to
	 * 1, and which V-blank-in carries the copy against the slSynch, are not measured (#257). */
	/* One step of SGL's generator for each slSynch (sprite.md, "The generator", #509; list.c's _sgl_random). //? Where
	 * in the call isn't measured: nothing in it reads the state. */
	lcg_step(&_sgl_random);
	(void)vdp_frame_wait(&_sgl_frame);

	/* "It also waits for the functions given to slSlaveFunc before it" (system.md, slSynch, #561): every job posted
	 * is done when it returns. //? Whether SGL waits for them before the frame's end or after it is not measured:
	 * after it here, so the frame's pacing doesn't move. */
	if (cpu_jobs_started()) {
		cpu_jobs_wait();
	}
}

void
slSlaveFunc(void (*function)(void *), void *work)
{
	/* The function on the slave with its argument, the call returning without waiting; the functions in the order
	 * given, one after another (system.md, slSlaveFunc, #561). Janus's job system: jobs only the slave takes, which
	 * the master hands it in the order they were posted (cpu/job.h). Started here unless the program or libmic3d's
	 * split already did. //? How many functions can wait is not measured: past CPU_JOBS_MAX the call waits for the
	 * ones posted before. //? SGL's slave's cache is not measured: the function purges what it reads of the
	 * master's, as cpu/job.h says of any job's. */
	if (!cpu_jobs_started()) {
		cpu_jobs_init();
	}

	const cpu_job_t job = {
		.run = function,
		.arg = work,
		.arg_size = 0,
		.where = CPU_JOB_SLAVE
	};

	while (cpu_jobs_post(&job) == CPU_JOB_NONE) {
		cpu_jobs_wait();
	}
}

/* SGL's SYS_CheckTrack: the pickup at the track when the disc has it as audio, the BIOS's CD player when it hasn't
 * (system.md, SYS_CheckTrack, #251, #561), both Janus's (cd-block.h): cd_block_cdda_track_cue() sends the commands
 * system.md lists, 75H, 06H, 02H, 06H and 11H, and cd_block_cd_player_exit() SYS_Exit's. //? An argument outside 1 to
 * 99 is not measured: no disc has that track, so it leaves as an absent one does. */
void
SYS_CheckTrack(int32_t track)
{
	if ((track < CD_BLOCK_TOC_TRACK_FIRST) || (track > CD_BLOCK_TOC_TRACK_LAST) ||
	    (cd_block_cdda_track_cue((uint8_t)track) != 0)) {
		cd_block_cd_player_exit();
	}
}

/* SGL's SYS_Exit: the BIOS's CD player, not coming back (system.md, SYS_Exit, #251, #561). 0 and 1 end in the same
 * picture there. //? What the argument means to the BIOS is not measured: it is not passed on. */
void
SYS_Exit(int32_t code __unused)
{
	cd_block_cd_player_exit();
}

bool
slDynamicFrame(uint16_t on)
{
	/* Every value returned 1 (system.md, round 2). Before slInitSystem there is no frame to change. //? What SGL does
	 * then isn't measured. */
	if (_sgl_frame.out == NULL) {
		return true;
	}

	const bool dynamic = (on != SGL_DYNAMIC_OFF);

	_sgl_frame_dynamic_set(dynamic);

	/* With ON and no interlace, a VDP1 still drawing gets FBCR 0003 once and the call returns when it has ended
	 * (system.md, slDynamicFrame, #1206). With interlace, and with OFF, no VDP1 register is read or written.
	 *
	 * SGL exception: with SynchConst 1 and the dynamic frame off, a call right after the slSynch that sent a list
	 * longer than a field still reads the end of the list before, writes nothing and leaves FBCR at 0000, where the
	 * list begins again at every field and never ends: SGL's next slSynch doesn't return (85 V-blank-outs watched).
	 * Ours returns: the first V-blank-out that finds that drawing unfinished writes FBCR 0003
	 * (VDP_FRAME_CHANGE_DRAWN), one change that SGL doesn't write, and the list is drawn to its end. */
	if (dynamic && ((_sgl_system.tv & SGL_TV_INTERLACE) != SGL_TV_INTERLACE)) {
		(void)vdp_frame_change_wait(&_sgl_frame, SGL_DYNAMIC_HELD_COUNT);
	}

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
	/* The first argument is the source, and the count is exact, a multiple of 4 or not (system.md, slDMACopy, #934:
	 * Janus's cpu_dmac_transfer, #1042). //? 0x80000000 changed nothing the records show (round 2), and what SGL does
	 * with it isn't measured: no transfer for a size past work RAM. //? Nor is an address that isn't a multiple of 4:
	 * the DMAC's longwords stop on it with an address error. */
	if (size > SGL_VDP2_VRAM_BYTES * 2) {
		return;
	}
	cpu_dmac_transfer(SGL_DMA_CHANNEL, dst, src, size);

	/* A DMA writes memory and not the cache (SH7604 Hardware Manual 8.5.2, p. 227), so what the cache held of the
	 * destination is old. SGL purges the whole cache here, after the start, and nothing in slDMAWait (system.md,
	 * slDMACopy, #981): a program made for it may count on the rest of the cache too. //? On a console a line of the
	 * destination read before the copy has reached it is cached old, as SGL's would be: the native makes the transfer
	 * whole at its start. */
	cpu_cache_purge();
}

void
slDMAWait(void)
{
	cpu_dmac_transfer_wait(SGL_DMA_CHANNEL);
}

void
DMA_ScuMemCopy(void *dst, void *src, uint32_t size)
{
	/* The first argument is the destination. As SGL's, the call doesn't wait for the transfer's end and purges nothing
	 * (system.md, DMA_ScuMemCopy, #251 and #981): the program waits for the SCU's level 0 and purges, or reads the
	 * destination around the cache. The next copy waits for this one (scu_dma_transfer). The write step is Janus's,
	 * the destination's (#795): 4 bytes into work RAM-H, as SGL's D0AD 0102 there, and 2 into the B-bus. //? SGL's
	 * step into the B-bus is not measured (system.md gives work RAM-H only): no SGL exception is kept for a value not
	 * known. */
	/* SGL exception: what Janus's call asserts (#1154), SGL's call hands to the SCU. A count of 0 or past 1 MB keeps
	 * its low 20 bits, as D0C does (SCU User's Manual, Figure 3.3, p. 42). Both ends in work RAM-H, or a pair the SCU
	 * doesn't take: nothing is copied and the program goes on (system.md, DMA_ScuMemCopy), here without the
	 * DMA-illegal interrupt. */
	size = ((size - 1U) & (SCU_DMA_DIRECT_LEN_MAX_LEVEL_0 - 1U)) + 1U;
	/* The one check of this copy, and the start that makes no other (#1154, sgl_dma's cache) */
	if (__scu_dma_refusal((uintptr_t)dst, (uintptr_t)src, size, SCU_DMA_DIRECT_LEN_MAX_LEVEL_0) !=
	    SCU_DMA_REFUSAL_NONE) {
		scu_dma_transfer_wait(SGL_SCU_DMA_LEVEL);
		return;
	}
	__scu_dma_transfer_checked(SGL_SCU_DMA_LEVEL, dst, src, size);
}

bool
slCheckIntBackSet(void)
{
	/* Whether the INTBACK goes out at every V-blank-in (system.md: true as slInitSystem leaves it, false after
	 * slIntBackCancel); it reads and writes no SMPC register. SGL's true is FFFFFFFF, all of R0 (records/smpc_ports.txt),
	 * this one a C bool's 1: the same bool, the prototype interface.json gives. //? A program that reads R0 as a
	 * longword through another prototype sees the difference. */
	return smpc_peripheral_intback_enabled();
}

bool
slIntBackCancel(void)
{
	/* No INTBACK from the next frame on, and 0 returned, every call (system.md, #561). It writes no SMPC register:
	 * an INTBACK already issued ends as it would. //? Not measured with an INTBACK already started (system.md). */
	smpc_peripheral_intback_enable(false);

	return false;
}
