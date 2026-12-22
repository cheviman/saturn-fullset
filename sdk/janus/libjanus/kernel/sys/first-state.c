/**
 *    Name:         first-state.c
 *    Description:  first_state_set: a system's first state as the program describes it, step by step in its order
 *                  (#584, first-state.h)
 *    Version:      0.3.0
 *    Created:      09-12-2026
 *    Modified:     22-12-2026 (0.3.0: the rotation parameter tables' screen start by the display's size, #677)
 *                  09-12-2026 (0.1.1: the registers' write is Janus's frame's, vdp_frame_regs_send, #582)
 *                  13-12-2026 (0.1.2: the TV mode and the clock are vdp2_tvmd.c's one code, #676)
 *                  14-12-2026 (0.2.0: the TV mode's display_off_write, #568)
 *    Author:       Sebastian Toyos
 *
 *    Each step is what first-state.h says of its kind, written by the CPU during the call. The writes of each are the
 *    ones libsgl's slInitSystem made before #584 (system.c 0.8.1): memset and memcpy for VDP2 VRAM and color RAM, a
 *    16-bit write a word for VDP1 VRAM, VDP1's registers and VDP2's, in the same order; so a program that described
 *    libsgl's state gets the same bus writes.
 */

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <vdp-internal.h>

#include <scu/map.h>
#include <vdp1/map.h>
#include <vdp1/vram.h>
#include <vdp2/vram.h>
#include <vdp_frame.h>
#include <vdp2/map.h>
#include <vdp2/fields.h>

/* TVMD's DISP, bit 15 (ST-058-R2 TVMD, p. 17); vdp2/map.h names the register, not its bits. */
#define FIRST_STATE_TVMD_DISP	0x8000U

#include <sys/first-state.h>

/* A command table's place: 32 bytes from VDP1 VRAM's start (ST-013-R3 5.4, p. 66); its words CMDXA (+0CH), CMDYA
 * (+0EH), CMDXC (+14H) and CMDYC (+16H) (6.7, p. 105). */
#define FIRST_STATE_CMDT_BYTES          32
#define FIRST_STATE_CMDT_XA             6
#define FIRST_STATE_CMDT_YA             7
#define FIRST_STATE_CMDT_XC             10
#define FIRST_STATE_CMDT_YC             11

/* A rotation parameter table's Xst and Yst integer words (ST-058-R2 chapter 6, p. 153: longwords at +00H and
 * +04H, the integer part in their upper word), and their rule over the display's size, the four modes'
 * spec/sgl/system.md measured (first-state.h, FIRST_STATE_VDP2_ROTATION_START). */
#define FIRST_STATE_ROTATION_TABLES     2
#define FIRST_STATE_ROTATION_XST        0
#define FIRST_STATE_ROTATION_YST        4
#define FIRST_STATE_ROTATION_BASE       256
#define FIRST_STATE_ROTATION_DIVISOR    4

/* The register blocks' sizes: VDP2's 180000H to 18011EH (ST-058-R2 16.1), VDP1's 100000H to 100016H (ST-013-R3
 * 2.1, System Registers, p. 23). */
#define FIRST_STATE_VDP2_REGS_BYTES     (FIRST_STATE_VDP2_REG_COUNT * sizeof(uint16_t))
#define FIRST_STATE_VDP1_REGS_BYTES     0x18

/* vdp_frame_regs_send's SCU DMA level, which its CPU write doesn't use: level 0's. */
#define FIRST_STATE_REGS_LEVEL          0

_Static_assert(sizeof(vdp2_ioregs_t) == FIRST_STATE_VDP2_REGS_BYTES, "the shadow is VDP2's 144 registers");

static void
_clock_set(const first_state_step_t *step)
{
	__vdp2_tvmd_clock_set(step->clock.horizontal, step->clock.slave_restart);
}

static void
_bytes_copy(const first_state_step_t *step)
{
	for (uint32_t k = 0; k < step->bytes.count; k++) {
		const first_state_bytes_t * const block = &step->bytes.list[k];

		(void)memcpy((void *)block->address, block->bytes, block->size);
	}
}

static void
_words_write(const first_state_step_t *step)
{
	volatile uint16_t * const to = (volatile uint16_t *)step->words.address;

	for (uint32_t k = 0; k < step->words.count; k++) {
		to[k] = step->words.words[k];
	}
}

static void
_vdp2_reg_words_set(const first_state_step_t *step)
{
	for (uint32_t k = 0; k < step->regs.count; k++) {
		const first_state_reg_t * const reg = &step->regs.list[k];

		assert(((reg->offset & 1) == 0) && (reg->offset < FIRST_STATE_VDP2_REGS_BYTES));

		*__vdp2_regs_word(reg->offset) = reg->value;
	}
}

static void
_tv_mode_set(const first_state_step_t *step)
{
	/* Janus's one code for TVMD's fields and the display's size (#676): the mode as the program describes it, 256
	 * lines on whatever standard. */
	__vdp2_tvmd_mode_set(step->tv_mode.interlace, step->tv_mode.horizontal, step->tv_mode.vertical);

	if (step->tv_mode.display_off_write) {
		/* TVMD's DISP is bit 15 (ST-058-R2 TVMD, p. 17); the shadow keeps the program's DISP for the registers'
		 * write. */
		MEMORY_WRITE(16, VDP2(TVMD), _state_vdp2()->shadow_regs.tvmd & (uint16_t)~FIRST_STATE_TVMD_DISP);
	}
}

static void
_vdp1_cmdt_write(const first_state_step_t *step)
{
	for (uint32_t t = 0; t < step->cmdt.count; t++) {
		volatile uint16_t * const table =
		    (volatile uint16_t *)VDP1_VRAM((step->cmdt.first + t) * FIRST_STATE_CMDT_BYTES);
		const uint16_t mask = step->cmdt.masks[t];

		for (uint32_t w = 0; w < FIRST_STATE_VDP1_CMDT_WORDS; w++) {
			if ((mask & (1U << w)) != 0) {
				table[w] = step->cmdt.words[t][w];
			}
		}
	}
}

static void
_vdp1_cmdt_display_write(const first_state_step_t *step)
{
	const uint16_t width = _state_vdp2()->tv.resolution.x;
	const uint16_t height = _state_vdp2()->tv.resolution.y;

	volatile uint16_t * const system_clip =
	    (volatile uint16_t *)VDP1_VRAM(step->cmdt_display.system_clip * FIRST_STATE_CMDT_BYTES);
	volatile uint16_t * const user_clip =
	    (volatile uint16_t *)VDP1_VRAM(step->cmdt_display.user_clip * FIRST_STATE_CMDT_BYTES);
	volatile uint16_t * const local =
	    (volatile uint16_t *)VDP1_VRAM(step->cmdt_display.local * FIRST_STATE_CMDT_BYTES);

	system_clip[FIRST_STATE_CMDT_XC] = width - 1;
	system_clip[FIRST_STATE_CMDT_YC] = height - 1;
	user_clip[FIRST_STATE_CMDT_XC] = width - 1;
	user_clip[FIRST_STATE_CMDT_YC] = height - 1;
	local[FIRST_STATE_CMDT_XA] = width / 2;
	local[FIRST_STATE_CMDT_YA] = height / 2;
}

static void
_vdp2_rotation_start_write(const first_state_step_t *step)
{
	const uint16_t width = _state_vdp2()->tv.resolution.x;
	const uint16_t height = _state_vdp2()->tv.resolution.y;
	const uint16_t xst = FIRST_STATE_ROTATION_BASE - (width / FIRST_STATE_ROTATION_DIVISOR);
	const uint16_t yst = FIRST_STATE_ROTATION_BASE - (height / FIRST_STATE_ROTATION_DIVISOR);

	for (uint32_t t = 0; t < FIRST_STATE_ROTATION_TABLES; t++) {
		const uint32_t table = step->rotation_start.address + (t * VDP2_FIELDS_RPT_B_OFFSET);

		MEMORY_WRITE(16, table + FIRST_STATE_ROTATION_XST, xst);
		MEMORY_WRITE(16, table + FIRST_STATE_ROTATION_YST, yst);
	}
}

static void
_vdp1_regs_write(const first_state_step_t *step)
{
	for (uint32_t k = 0; k < step->regs.count; k++) {
		const first_state_reg_t * const reg = &step->regs.list[k];

		assert(((reg->offset & 1) == 0) && (reg->offset < FIRST_STATE_VDP1_REGS_BYTES));

		MEMORY_WRITE(16, VDP1(reg->offset), reg->value);
	}
}

void
first_state_set(const first_state_step_t *steps, uint32_t count)
{
	assert((steps != NULL) || (count == 0));

	for (uint32_t k = 0; k < count; k++) {
		const first_state_step_t * const step = &steps[k];

		switch (step->kind) {
		case FIRST_STATE_CLOCK:
			_clock_set(step);
			break;
		case FIRST_STATE_VDP2_VRAM_CLEAR:
			(void)memset((void *)VDP2_VRAM(0), 0, VDP2_VRAM_SIZE);
			break;
		case FIRST_STATE_BYTES:
			_bytes_copy(step);
			break;
		case FIRST_STATE_WORDS:
			_words_write(step);
			break;
		case FIRST_STATE_VDP2_REGS:
			(void)memcpy(&_state_vdp2()->shadow_regs, step->vdp2_regs, FIRST_STATE_VDP2_REGS_BYTES);
			break;
		case FIRST_STATE_VDP2_REG_WORDS:
			_vdp2_reg_words_set(step);
			break;
		case FIRST_STATE_TV_MODE:
			_tv_mode_set(step);
			break;
		case FIRST_STATE_VDP2_REGS_WRITE:
			/* Janus's frame's write of the shadow by the CPU (vdp_frame.h, #582), which takes no DMA level. */
			vdp_frame_regs_send(VDP_FRAME_REGS_CPU, FIRST_STATE_REGS_LEVEL, false);
			break;
		case FIRST_STATE_VDP1_CMDT:
			_vdp1_cmdt_write(step);
			break;
		case FIRST_STATE_VDP1_CMDT_DISPLAY:
			_vdp1_cmdt_display_write(step);
			break;
		case FIRST_STATE_VDP1_REGS:
			_vdp1_regs_write(step);
			break;
		case FIRST_STATE_CALL:
			callback_call(&step->call);
			break;
		case FIRST_STATE_VDP2_ROTATION_START:
			_vdp2_rotation_start_write(step);
			break;
		default:
			assert(false);
			break;
		}
	}
}
