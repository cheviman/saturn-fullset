/**
 *    Name:         main.c
 *    Description:  The first state disc (#584): Janus's first_state_set with a description of every step kind,
 *                  Janus's base state and the test's own words (first_state_test.h), for sdk/tests/first_state.py,
 *                  which checks VDP2 VRAM, VDP2's registers, VDP1 VRAM, color RAM, VDP1's registers and the clock
 *                  after it against the description. The control (FS_CONTROL) changes one thing of each after the
 *                  init and asks for the other clock: every part must fail.
 *    Version:      0.1.0
 *    Created:      09-12-2026
 *    Modified:     09-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The init runs in two calls, as a program whose chips start in between would: the clock step first, with the
 *    slave started again (Janus's start runs it), then the state between two marks, interrupts masked so that no
 *    handler of Janus's writes a chip register between them: the script reads VDP1's registers, which can't be read
 *    back, from the native's --events between the marks. Nothing else is drawn or printed: dbgio's font would be VDP2
 *    VRAM's too.
 */

#include <janus.h>
#include <sys/first-state.h>

#include "first_state_test.h"

#ifndef FS_CONTROL
#define FS_CONTROL		0
#endif

_Static_assert(FS_HRESO == VDP2_TVMD_HORZ_NORMAL_B, "352 dots is HRESO 001");
_Static_assert(FS_CONTROL_HRESO == VDP2_TVMD_HORZ_NORMAL_A, "320 dots is HRESO 000");
_Static_assert(FS_VRESO == VDP2_TVMD_VERT_240, "240 lines is VRESO 01");
_Static_assert(FS_LSMD == VDP2_TVMD_INTERLACE_NONE, "non-interlace is LSMD 00");
_Static_assert((FS_REG0_OFFSET == BKTAU) && (FS_REG1_OFFSET == BKTAL) && (FS_CONTROL_REG_OFFSET == BKTAL),
    "the test's register words are BKTAU and BKTAL");
_Static_assert(FS_CONTROL_VDP1_OFFSET == EWRR, "the control's VDP1 write is EWRR");

// The marks around the init: a read of the SCU's version register (SCU User's Manual, the register map: VER at
// 25FE00C8H; Janus's scu/map.h), which no code of Janus's reads, as sgl_system's discs mark slInitSystem (#514).
#define FS_MARK()		((void)MEMORY_READ(32, SCU(VER)))

// The interrupt mask that takes none: I3 to I0 at 15 (SH7604 hardware manual, the status register).
#define FS_MASK_ALL		15

static const first_state_reg_t _reg_words[] = {
	{ FS_REG0_OFFSET, FS_REG0_VALUE },
	{ FS_REG1_OFFSET, FS_REG1_VALUE }
};

static const first_state_bytes_t _cells[] = {
	{ FS_CELLS_ADDRESS0, first_state_cells, FIRST_STATE_CELLS_BYTES },
	{ FS_CELLS_ADDRESS1, first_state_cells, FIRST_STATE_CELLS_BYTES }
};

static void
_call_mark(void *work __unused)
{
	*(volatile uint16_t *)FS_CALL_ADDRESS = vdp2_regs_get()->tvmd;
}

static void
_tables_fill(void)
{
	volatile uint16_t * const words = (volatile uint16_t *)FS_FILL_ADDRESS;

	for (uint32_t i = 0; i < FS_FILL_WORDS; i++) {
		words[i] = (uint16_t)(FS_FILL_MARK | i);
	}
}

#if FS_CONTROL
static void
_control_after(void)
{
	*(volatile uint16_t *)FS_CONTROL_VRAM_ADDRESS = FS_CONTROL_VRAM_VALUE;

	vdp2_regs_get()->bktal = FS_CONTROL_REG_VALUE;
	MEMORY_WRITE(16, VDP2(FS_CONTROL_REG_OFFSET), FS_CONTROL_REG_VALUE);

	((volatile uint16_t *)FS_FILL_ADDRESS)[FS_CONTROL_TABLE_WORD] = FS_CONTROL_TABLE_VALUE;
	((volatile uint16_t *)first_state_base_vdp1_greys_address)[FS_CONTROL_GREY_WORD] = FS_CONTROL_GREY_VALUE;
	*(volatile uint16_t *)FS_CONTROL_CRAM_ADDRESS = FS_CONTROL_CRAM_VALUE;
}
#endif

void
main(void)
{
	const first_state_step_t clock = {
		.kind = FIRST_STATE_CLOCK,
		.clock = {
			.horizontal = (vdp2_tvmd_horz_t)(FS_CONTROL ? FS_CONTROL_HRESO : FS_HRESO),
			.slave_restart = true
		}
	};

	first_state_set(&clock, 1);

	const first_state_step_t steps[] = {
		{ .kind = FIRST_STATE_VDP2_REGS, .vdp2_regs = first_state_base_vdp2_regs },
		{ .kind = FIRST_STATE_VDP2_VRAM_CLEAR },
		{ .kind = FIRST_STATE_BYTES, .bytes = { first_state_base_vdp2_vram, first_state_base_vdp2_vram_count } },
		{ .kind = FIRST_STATE_BYTES, .bytes = { _cells, sizeof(_cells) / sizeof(_cells[0]) } },
		{ .kind = FIRST_STATE_VDP2_REG_WORDS, .regs = { _reg_words, sizeof(_reg_words) / sizeof(_reg_words[0]) } },
		{
			.kind = FIRST_STATE_TV_MODE,
			.tv_mode = {
				.interlace = (vdp2_tvmd_interlace_t)FS_LSMD,
				.horizontal = (vdp2_tvmd_horz_t)FS_HRESO,
				.vertical = (vdp2_tvmd_vert_t)FS_VRESO
			}
		},
		{ .kind = FIRST_STATE_CALL, .call = { .handler = _call_mark, .work = NULL } },
		{ .kind = FIRST_STATE_VDP2_REGS_WRITE },
		{
			.kind = FIRST_STATE_VDP1_CMDT,
			.cmdt = {
				.first = 0,
				.count = FIRST_STATE_BASE_VDP1_CMDT_COUNT,
				.words = first_state_base_vdp1_cmdt,
				.masks = first_state_base_vdp1_cmdt_masks
			}
		},
		{
			.kind = FIRST_STATE_VDP1_CMDT_DISPLAY,
			.cmdt_display = {
				.system_clip = FIRST_STATE_BASE_VDP1_SYSTEM_CLIP,
				.user_clip = FIRST_STATE_BASE_VDP1_USER_CLIP,
				.local = FIRST_STATE_BASE_VDP1_LOCAL
			}
		},
		{
			.kind = FIRST_STATE_WORDS,
			.words = {
				first_state_base_vdp1_greys_address, first_state_base_vdp1_greys,
				first_state_base_vdp1_greys_count
			}
		},
		{ .kind = FIRST_STATE_BYTES, .bytes = { first_state_base_cram, first_state_base_cram_count } },
		{ .kind = FIRST_STATE_VDP1_REGS, .regs = { first_state_base_vdp1_regs, first_state_base_vdp1_regs_count } }
	};

	_tables_fill();

	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(FS_MASK_ALL);
	FS_MARK();

	first_state_set(steps, sizeof(steps) / sizeof(steps[0]));

#if FS_CONTROL
	MEMORY_WRITE(16, VDP1(FS_CONTROL_VDP1_OFFSET), FS_CONTROL_VDP1_VALUE);
#endif
	FS_MARK();
	cpu_intc_mask_set(mask);

#if FS_CONTROL
	_control_after();
#endif

	for (;;) {
	}
}
