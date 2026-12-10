/**
 *    Name:         first-state.c
 *    Description:  first_state_set: a system's first state as the program describes it, step by step in its order
 *                  (#584, first-state.h)
 *    Version:      0.1.1
 *    Created:      09-12-2026
 *    Modified:     09-12-2026 (0.1.1: the registers' write is Janus's frame's, vdp_frame_regs_send, #582)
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

#include <bios.h>

#include <cpu-internal.h>
#include <vdp-internal.h>

#include <scu/map.h>
#include <vdp1/map.h>
#include <vdp1/vram.h>
#include <vdp2/vram.h>
#include <vdp_frame.h>

#include <sys/first-state.h>

/* TVMD's fields (VDP2 User's Manual ST-058-R2, TVMD, p. 17): LSMD bits 7 and 6, VRESO bits 5 and 4, HRESO bits 2
 * to 0. */
#define FIRST_STATE_TVMD_LSMD_SHIFT     6
#define FIRST_STATE_TVMD_LSMD_MASK      0x00C0
#define FIRST_STATE_TVMD_VRESO_SHIFT    4
#define FIRST_STATE_TVMD_VRESO_MASK     0x0030
#define FIRST_STATE_TVMD_HRESO_MASK     0x0007

/* LSMD's codes: 00 non-interlace, 10 single-density interlace, 11 double-density interlace (p. 17), by
 * vdp2_tvmd_interlace_t. */
static const uint8_t _lsmd_codes[] = { 0x0, 0x2, 0x3 };

/* HRESO's bit 2: the exclusive monitor modes, 480 lines whatever VRESO says; the manual (p. 17) states that choosing
 * exclusive monitor mode via HRESO2 to HRESO0 requires noninterlaced mode (00B). HRESO's bits 1 and 0 give the
 * width. */
#define FIRST_STATE_HRESO_EXCLUSIVE     0x4
#define FIRST_STATE_HRESO_WIDTH_MASK    0x3
#define FIRST_STATE_EXCLUSIVE_LINES     480
static const uint16_t _widths[] = { 320, 352, 640, 704 };
static const uint16_t _heights[] = { 224, 240, 256 };

/* HRESO's bit 0: 352 or 704 dots, the 352 mode's clock (SMPC User's Manual ST-169-R1, 1.1 and Table 1.1, p. 3). */
#define FIRST_STATE_HRESO_352_FAMILY    0x1

/* A command table's place: 32 bytes from VDP1 VRAM's start (ST-013-R3 5.4, p. 66); its words CMDXA (+0CH), CMDYA
 * (+0EH), CMDXC (+14H) and CMDYC (+16H) (6.7, p. 105). */
#define FIRST_STATE_CMDT_BYTES          32
#define FIRST_STATE_CMDT_XA             6
#define FIRST_STATE_CMDT_YA             7
#define FIRST_STATE_CMDT_XC             10
#define FIRST_STATE_CMDT_YC             11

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
	const uint32_t clock = ((step->clock.horizontal & FIRST_STATE_HRESO_352_FAMILY) != 0) ?
	    CPU_CLOCK_SPEED_28MHZ : CPU_CLOCK_SPEED_26MHZ;

	if (bios_clock_speed_get() == clock) {
		return;
	}

	bios_clock_speed_chg((uint8_t)clock);

	if (step->clock.slave_restart) {
		/* The routine leaves the slave off (ST-169-R1, CKCHG352 p. 30, CKCHG320 p. 31): cpu_dual starts it
		 * again as it was (#238). */
		__cpu_dual_restart();
	}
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
	const vdp2_tvmd_interlace_t interlace = step->tv_mode.interlace;
	const uint32_t hreso = (uint32_t)step->tv_mode.horizontal;
	const uint32_t vreso = (uint32_t)step->tv_mode.vertical;

	assert((uint32_t)interlace < (sizeof(_lsmd_codes) / sizeof(_lsmd_codes[0])));
	assert(hreso <= FIRST_STATE_TVMD_HRESO_MASK);
	assert(vreso < (sizeof(_heights) / sizeof(_heights[0])));
	assert(((hreso & FIRST_STATE_HRESO_EXCLUSIVE) == 0) || (interlace == VDP2_TVMD_INTERLACE_NONE));

	const uint16_t lsmd = _lsmd_codes[interlace];
	uint16_t * const tvmd = __vdp2_regs_word(TVMD);

	*tvmd = (uint16_t)((*tvmd & ~(FIRST_STATE_TVMD_LSMD_MASK | FIRST_STATE_TVMD_VRESO_MASK |
	    FIRST_STATE_TVMD_HRESO_MASK)) | (lsmd << FIRST_STATE_TVMD_LSMD_SHIFT) |
	    (vreso << FIRST_STATE_TVMD_VRESO_SHIFT) | hreso);

	uint16_t height = _heights[vreso];

	if (interlace == VDP2_TVMD_INTERLACE_DOUBLE) {
		height *= 2;
	}
	if ((hreso & FIRST_STATE_HRESO_EXCLUSIVE) != 0) {
		height = FIRST_STATE_EXCLUSIVE_LINES;
	}

	_state_vdp2()->tv.resolution.x = _widths[hreso & FIRST_STATE_HRESO_WIDTH_MASK];
	_state_vdp2()->tv.resolution.y = height;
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
		default:
			assert(false);
			break;
		}
	}
}
