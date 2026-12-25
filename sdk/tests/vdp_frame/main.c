/**
 *    Name:         main.c
 *    Description:  Janus's vdp_frame (#582): the count, the wait and the V-blank steps of each option, made in phases
 *                  that sdk/tests/vdp_frame.py runs on the native emulator and judges from what this program prints
 *                  on the SCI and from the bus events of the hand-over phases
 *    Version:      0.3.0
 *    Created:      09-12-2026
 *    Modified:     25-12-2026 (0.3.0: phases 15 and 16, the rotation tables with a rotation screen on and off, #1041)
 *                  24-12-2026 (0.2.0: phase 14, the registers with regs_each, #933)
 *    Author:       Sebastian Toyos
 *
 *    The phases, in order (the numbers are what the lines print):
 *
 *      1-3   the hand-over (H1 to H3), judged from the bus events: a frame of 2 fields ended 6, 6 and 4 times, with
 *            the registers by a waited DMA, by the CPU and not at all, the callback at mask 7 with an IST write and
 *            at the handler's own mask without one, FBCR written in the first two. Every callback reads a register
 *            no step of Janus's reads, a mark in the events: the close callback SCU's IST, the after callback SCU's
 *            VER, the list callback VDP1's EDSR;
 *      4-10  the count and the wait (C1 to C7): each late rule over the same script of waits and late frames, the
 *            interlaced rule with double-density interlace in the shadow, and two waits called inside the V blank;
 *      11-13 the rotation tables (R1 to R3): at every V-blank-in, with the registers, never;
 *      14    the registers with regs_each and no frame ended (R4), seen by the rotation tables that go with them;
 *      15-16 the rotation tables by VDP_FRAME_ROTATION_SHOWN (R5 and R6): with RBG0 on in the shadow, and with
 *            the four normal screens on and no rotation screen;
 *      17    the registers' DMA with and without its wait, the SCU's DMA status read right after each.
 *
 *    The readings are kept in work RAM and printed at the end: printing between frames takes V-blank-ins.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

/* How many readings the program keeps: the V-blank-ins of every logged phase, and its waits. */
#define TEST_LOG_VBI		512
#define TEST_LOG_WAIT		128

/* Between two phases: V-blank-ins with no frame closed, which vdp_frame.py takes as a phase's end. */
#define TEST_GAP		4

/* The fields of the hand-over's frame and how many times each phase ends it. */
#define TEST_H_FIELDS		2
#define TEST_H1_WAITS		6
#define TEST_H2_WAITS		6
#define TEST_H3_WAITS		4
/* H1's callback mask: one the V-blank-in's handler doesn't have (15, SCU User's Manual Table 2.1, p. 27). */
#define TEST_H1_MASK		7
/* H1's IST write: every bit at 1 but H-blank-in's (bit 2), which is masked here: a 0 resets that status, a 1 keeps
 * it (SCU User's Manual 3.5, Table 3.8, p. 59), so the write changes nothing the program waits for. */
#define TEST_H1_IST		0xFFFFFFFBUL
/* FBCR's 1-cycle mode (ST-013-R3 4.2, p. 38): what VDP1 does with no write, so the write changes nothing. */
#define TEST_FBCR		0x0000

/* The script of the count's phases: a wait, or a frame made late by n V-blank-ins (n > 0), or a wait called inside
 * the V blank (TEST_IN_BLANK), or the same with the count written to 0 first (TEST_IN_BLANK_ZERO). */
#define TEST_WAIT		0
#define TEST_IN_BLANK		(-1)
#define TEST_IN_BLANK_ZERO	(-2)

/* The rotation tables' place in VRAM: the end of bank B1, as SGL's (scroll.md), clear of Janus's back screen. */
#define TEST_ROT_VRAM		VDP2_VRAM_ADDR(3, 0x1FF00)
/* What the first longword holds before a phase: no k of the script. */
#define TEST_ROT_SENTINEL	0x5A5A5A5AUL

/* BGON's display enables of R5 and R6 (ST-058-R2 4.1, p. 48): R0ON, bit 4; N0ON to N3ON, bits 0 to 3. */
#define TEST_BGON_RBG0		0x10
#define TEST_BGON_NBGS		0x0F

/* The registers' DMA level, Janus's commit's (vdp_sync.c). */
#define TEST_REGS_LEVEL		2
/* DSTA's D2WT and D2MV, level 2 on standby and in operation: both 0, the level is stopped (SCU User's Manual 3.2,
 * Figure 3.13, p. 51). */
#define TEST_DSTA_LEVEL2	0x00003000UL

/* The marks: reads of registers no step of Janus's reads in these phases. */
#define TEST_MARK_CLOSE		SCU(IST)
#define TEST_MARK_AFTER		SCU(VER)
#define TEST_MARK_LIST		VDP1(EDSR)

typedef struct {
	uint8_t phase;
	int8_t count;
	uint8_t mask;
	uint32_t rot;
} vbi_t;

typedef struct {
	uint8_t phase;
	int8_t before;
	bool returned;
	uint8_t ins;
	uint8_t outs;
	int8_t after;
} wait_t;

static vdp_frame_t _frame;
static uint8_t _phase;
static volatile bool _logging;

static vbi_t _vbi[TEST_LOG_VBI];
static uint32_t _vbi_count;
static wait_t _wait[TEST_LOG_WAIT];
static uint32_t _wait_count;

static vdp2_scrn_rotation_table_t _tables[2];

static const int8_t _script_count[] = {
	TEST_WAIT, TEST_WAIT, 2, TEST_WAIT, TEST_WAIT, 5, TEST_WAIT, TEST_WAIT, TEST_WAIT, TEST_WAIT
};
static const int8_t _script_blank[] = { TEST_IN_BLANK, TEST_IN_BLANK, TEST_IN_BLANK };
static const int8_t _script_blank_zero[] = { TEST_IN_BLANK_ZERO, TEST_IN_BLANK_ZERO, TEST_IN_BLANK_ZERO };
static const int8_t _script_rotation[] = { TEST_WAIT, 1, TEST_WAIT, 2, TEST_WAIT };
static const int8_t _script_each[] = { 1, 1, 1, 1, TEST_WAIT, TEST_WAIT, 1, 3 };

static void
_close(void *work __unused)
{
	(void)MEMORY_READ(32, TEST_MARK_CLOSE);
}

static void
_after(void *work __unused)
{
	(void)MEMORY_READ(32, TEST_MARK_AFTER);

	if (!_logging || (_vbi_count >= TEST_LOG_VBI)) {
		return;
	}

	_vbi[_vbi_count++] = (vbi_t){
		.phase = _phase,
		.count = _frame.count,
		.mask = cpu_intc_mask_get(),
		.rot = MEMORY_READ(32, TEST_ROT_VRAM)
	};
}

static void
_list(void *work __unused)
{
	/* VDP1's registers are words (ST-013-R3, 4.1). */
	(void)MEMORY_READ(16, TEST_MARK_LIST);
}

static void
_vblank_in_wait(void)
{
	const uint32_t ins = _frame.vblank_ins;

	while (_frame.vblank_ins == ins) {
	}
}

static void
_vblank_out_wait(void)
{
	const uint32_t outs = _frame.vblank_outs;

	while (_frame.vblank_outs == outs) {
	}
}

static void
_wait_logged(void)
{
	const uint32_t ins = _frame.vblank_ins;
	const uint32_t outs = _frame.vblank_outs;
	const int8_t before = _frame.count;
	const bool returned = vdp_frame_wait(&_frame);

	if (_wait_count < TEST_LOG_WAIT) {
		_wait[_wait_count++] = (wait_t){
			.phase = _phase,
			.before = before,
			.returned = returned,
			.ins = (uint8_t)(_frame.vblank_ins - ins),
			.outs = (uint8_t)(_frame.vblank_outs - outs),
			.after = _frame.count
		};
	}
}

/* A frame made late: n V-blank-ins, then the V-blank-out after the last, so what follows starts in the display. */
static void
_late(uint32_t n)
{
	for (uint32_t k = 0; k < n; k++) {
		_vblank_in_wait();
	}
	_vblank_out_wait();
}

/* The options a phase doesn't change: Janus's, and every callback. */
static void
_init(uint8_t fields)
{
	vdp_frame_init(&_frame, fields);
	vdp_frame_close_set(&_frame, _close, NULL);
	vdp_frame_after_set(&_frame, _after, NULL);
	vdp_frame_list_set(&_frame, _list, NULL);
}

/* The frame's handlers on, then the script starts in the display, after a V-blank-out, with the count at a frame's
 * start: from a known place, whenever the phase began. */
static void
_begin(uint8_t phase)
{
	_phase = phase;
	vdp_frame_start(&_frame);
	_vblank_out_wait();
	_frame.count = (int8_t)(_frame.fields - 1);
	_logging = true;
}

static void
_end(void)
{
	_logging = false;
	/* The gap counts the frame's own V-blank-ins: polling TVSTAT latches the counters through EXTEN, a VDP2 register
	 * write the events would show inside the phase's last frame. */
	for (uint32_t k = 0; k < TEST_GAP; k++) {
		_vblank_in_wait();
	}
	vdp_frame_stop();
}

static void
_run(const int8_t *script, uint32_t length, bool rotation)
{
	for (uint32_t k = 0; k < length; k++) {
		const int8_t op = script[k];

		if (rotation) {
			/* The script's step, k + 1, in table A's first longword. */
			_tables[0][0] = k + 1;
		}

		if (op > 0) {
			_late((uint32_t)op);
			continue;
		}
		if (op == TEST_IN_BLANK) {
			_vblank_in_wait();
		} else if (op == TEST_IN_BLANK_ZERO) {
			_vblank_in_wait();
			_frame.count = 0;
		}
		_wait_logged();
	}
}

static void
_hand_over(uint8_t phase, uint32_t waits)
{
	_begin(phase);
	for (uint32_t k = 0; k < waits; k++) {
		_wait_logged();
	}
	_end();
}

static void
_count(uint8_t phase, uint8_t fields, uint8_t late, uint8_t late_interlaced, uint8_t late_fields, int8_t reload,
    const int8_t *script, uint32_t length)
{
	_init(fields);
	_frame.late = late;
	_frame.late_interlaced = late_interlaced;
	_frame.late_fields = late_fields;
	_frame.reload = reload;
	_begin(phase);
	_run(script, length, false);
	_end();
}

static void
_rotation(uint8_t phase, uint8_t fields, uint8_t rotation, bool regs_each, const int8_t *script, uint32_t length)
{
	MEMORY_WRITE(32, TEST_ROT_VRAM, TEST_ROT_SENTINEL);
	_tables[0][0] = 0;

	_init(fields);
	_frame.rotation = rotation;
	_frame.regs_each = regs_each;
	_begin(phase);
	_run(script, length, true);
	_end();
}

int
main(void)
{
	vdp2_scrn_rotation_tables_set(TEST_ROT_VRAM, _tables);

	/* H1: the registers by a DMA, waited for (Janus's), the callback at mask 7 and the IST written, FBCR written. */
	_init(TEST_H_FIELDS);
	_frame.after_mask = TEST_H1_MASK;
	_frame.after_ist_write = true;
	_frame.after_ist = TEST_H1_IST;
	_frame.fbcr_write = true;
	_frame.fbcr = TEST_FBCR;
	_hand_over(1, TEST_H1_WAITS);

	/* H2: the registers by the CPU, the callback at the handler's mask, no IST write, FBCR written. */
	_init(TEST_H_FIELDS);
	_frame.regs = VDP_FRAME_REGS_CPU;
	_frame.fbcr_write = true;
	_frame.fbcr = TEST_FBCR;
	_hand_over(2, TEST_H2_WAITS);

	/* H3: no registers, no FBCR. */
	_init(TEST_H_FIELDS);
	_frame.regs = VDP_FRAME_REGS_NONE;
	_hand_over(3, TEST_H3_WAITS);

	/* C1 to C4: each late rule outside interlace. */
	_count(4, 2, VDP_FRAME_LATE_KEPT, VDP_FRAME_LATE_KEPT, 1, 0, _script_count, sizeof(_script_count));
	_count(5, 2, VDP_FRAME_LATE_MADE_UP, VDP_FRAME_LATE_KEPT, 2, 0, _script_count, sizeof(_script_count));
	_count(6, 1, VDP_FRAME_LATE_MADE_UP, VDP_FRAME_LATE_KEPT, 2, 0, _script_count, sizeof(_script_count));
	_count(7, 3, VDP_FRAME_LATE_RELOAD, VDP_FRAME_LATE_KEPT, 1, 1, _script_count, sizeof(_script_count));

	/* C5: double-density interlace in the shadow (TVMD's LSMD 11, ST-058-R2, p. 17), which the first wait's
	 * registers take to VDP2: the interlaced rule, made up, where the other is kept. */
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_DOUBLE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	_count(8, 2, VDP_FRAME_LATE_KEPT, VDP_FRAME_LATE_MADE_UP, 1, 0, _script_count, sizeof(_script_count));
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_sync();
	vdp2_sync_wait();

	/* C6: the count at 0 where it stays, a wait called inside the V blank: no V-blank-in. C7: the count at 0 where it
	 * goes on: one. */
	_count(9, 1, VDP_FRAME_LATE_KEPT, VDP_FRAME_LATE_KEPT, 1, 0, _script_blank, sizeof(_script_blank));
	_count(10, 1, VDP_FRAME_LATE_MADE_UP, VDP_FRAME_LATE_KEPT, 1, 0, _script_blank_zero, sizeof(_script_blank_zero));

	/* R1 to R3: the rotation tables. */
	_rotation(11, 1, VDP_FRAME_ROTATION_EACH, false, _script_rotation, sizeof(_script_rotation));
	_rotation(12, 1, VDP_FRAME_ROTATION_WITH_REGS, false, _script_rotation, sizeof(_script_rotation));
	_rotation(13, 1, VDP_FRAME_ROTATION_NONE, false, _script_rotation, sizeof(_script_rotation));

	/* R4: frames of 2 fields, the first and the last of them late, the registers whether a frame ended or not. */
	_rotation(14, 2, VDP_FRAME_ROTATION_WITH_REGS, true, _script_each, sizeof(_script_each));

	/* R5 and R6: the rotation tables only with a rotation screen on. */
	vdp2_regs_field_set(BGON, VDP2_FIELDS_BGON_ON, 0, TEST_BGON_RBG0);
	_rotation(15, 1, VDP_FRAME_ROTATION_SHOWN, false, _script_rotation, sizeof(_script_rotation));
	vdp2_regs_field_set(BGON, VDP2_FIELDS_BGON_ON, 0, TEST_BGON_NBGS);
	_rotation(16, 1, VDP_FRAME_ROTATION_SHOWN, false, _script_rotation, sizeof(_script_rotation));
	vdp2_regs_field_set(BGON, VDP2_FIELDS_BGON_ON, 0, 0);

	/* 17: the registers' DMA, waited for and not, the level's status right after. */
	vdp_frame_regs_send(VDP_FRAME_REGS_DMA, TEST_REGS_LEVEL, true);
	const uint32_t waited = MEMORY_READ(32, SCU(DSTA)) & TEST_DSTA_LEVEL2;

	vdp_frame_regs_send(VDP_FRAME_REGS_DMA, TEST_REGS_LEVEL, false);
	const uint32_t not_waited = MEMORY_READ(32, SCU(DSTA)) & TEST_DSTA_LEVEL2;

	scu_dma_level_wait(TEST_REGS_LEVEL);

	for (uint32_t k = 0; k < _vbi_count; k++) {
		const vbi_t * const v = &_vbi[k];

		printf("V %u %d %u %08lX\n", (unsigned)v->phase, (int)v->count, (unsigned)v->mask, (unsigned long)v->rot);
	}
	for (uint32_t k = 0; k < _wait_count; k++) {
		const wait_t * const w = &_wait[k];

		printf("W %u %d %u %u %u %d\n", (unsigned)w->phase, (int)w->before, (unsigned)w->returned, (unsigned)w->ins,
		    (unsigned)w->outs, (int)w->after);
	}
	printf("D %08lX %08lX\n", (unsigned long)waited, (unsigned long)not_waited);
	printf("done\n");

	while (true) {
	}
}
