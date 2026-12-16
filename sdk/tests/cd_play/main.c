/**
 *    Name:         main.c
 *    Description:  How long a Play takes before its first sector, by where the pickup is (#833). With SAROO in the
 *                  slot it hands the A-bus back to the console's block as cd_auth does; on every path it turns the
 *                  block off and on, so the first Play is the one after a spin-up cd_auth measured (the control). Then
 *                  the cases: a read that leaves the drive paused at a FAD, and a Play some distance from there,
 *                  forward and back, near the disc's start, middle and end, and across the whole disc; a Play
 *                  while the drive plays; and Virtua Cop's own seek. 0.1.2 polls Get CD Status while each Play waits
 *                  and keeps the statuses it gave, and keeps a game's disc to its data track. Each Play is timed on the FRT from its write to the first CSCT and to PEND.
 *                  Last, the second control: Auth Device and the Play after it. It writes what it measured to VDP2
 *                  VRAM, which sdk/tests/cd_play.py reads.
 *    Version:      0.1.2
 *    Created:      16-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The registers, the commands, the cases, the waits and the record are in cd_play_test.h. The disc judges nothing:
 *    the console's waits are #833's question. Its controls are the two Plays whose console answer is known (cd_auth
 *    0.1.0 and 0.1.1: 14-16 fields to PEND after the spin-up, 65-66 after Auth Device) and the read itself, 15 sectors
 *    between the first CSCT and PEND, 100 ms at 2x.
 */

#include <janus.h>
#include <stdbool.h>
#include <stdint.h>

#include "cd_play_test.h"

#define VERSION			"cd_play 0.1.2 (#833)"

#define REG16(off)		(*(volatile uint16_t *)CD_BLOCK(off))
#define SAROO_ID		(*(volatile uint16_t *)CP_SAROO_ID_ADDR)
#define SAROO_CTRL		(*(volatile uint16_t *)CP_SAROO_CTRL_ADDR)

#define RECORD			((volatile uint32_t *)(VDP2_VRAM_ADDR(0, 0) + CP_RECORD_OFFSET))

// SF's busy bit (ST-169-R1 section 2.2).
#define SMPC_SF_BUSY		0x01

#define WORD_BITS		16
#define BITS_PER_BYTE		8
#define WORD_MASK		0xFFFFUL
#define BYTE_MASK		0xFFUL
#define STATUS_WORD_SHIFT	24	// a status word: the status byte above the FAD's 24 bits

// The distances, in sectors (1/75 s of disc at 1x): the next ones (CP_PLAY_SECTORS, a Play's own length), a second
// of 2x reading, ten, a hundred, a third of the disc.
#define D_NEAR			16
#define D_SECOND		150
#define D_TEN			1500
#define D_HUNDRED		15000
#define D_THIRD			50000
// While playing, the pickup is CP_PLAYING_SECTORS past F when the Play is written: D_AHEAD starts the Play
// CP_PLAY_SECTORS past it.
#define D_AHEAD			(CP_PLAYING_SECTORS + CP_PLAY_SECTORS)

_Static_assert(CP_RECORD_WORDS <= CP_RECORD_WORDS_MAX, "the record is longer than its room");

static uint32_t _record[CP_RECORD_WORDS];

typedef struct {
	uint8_t kind;
	uint8_t from;
	uint8_t to;
	int32_t offset;
} play_case_t;

static const play_case_t _cases[] = {
	{ CP_KIND_PAUSE, CP_BASE_INNER, CP_BASE_INNER, 0 },
	{ CP_KIND_PAUSE, CP_BASE_INNER, CP_BASE_INNER, -D_NEAR },
	{ CP_KIND_PAUSE, CP_BASE_INNER, CP_BASE_INNER, D_NEAR },
	{ CP_KIND_PAUSE, CP_BASE_INNER, CP_BASE_INNER, D_SECOND },
	{ CP_KIND_PAUSE, CP_BASE_INNER, CP_BASE_INNER, -D_SECOND },
	{ CP_KIND_PAUSE, CP_BASE_INNER, CP_BASE_INNER, D_TEN },
	{ CP_KIND_PAUSE, CP_BASE_INNER, CP_BASE_INNER, -D_TEN },
	{ CP_KIND_PAUSE, CP_BASE_MID, CP_BASE_MID, 0 },
	{ CP_KIND_PAUSE, CP_BASE_MID, CP_BASE_MID, D_SECOND },
	{ CP_KIND_PAUSE, CP_BASE_MID, CP_BASE_MID, -D_SECOND },
	{ CP_KIND_PAUSE, CP_BASE_MID, CP_BASE_MID, D_TEN },
	{ CP_KIND_PAUSE, CP_BASE_MID, CP_BASE_MID, -D_TEN },
	{ CP_KIND_PAUSE, CP_BASE_MID, CP_BASE_MID, D_HUNDRED },
	{ CP_KIND_PAUSE, CP_BASE_MID, CP_BASE_MID, -D_HUNDRED },
	{ CP_KIND_PAUSE, CP_BASE_MID, CP_BASE_MID, D_THIRD },
	{ CP_KIND_PAUSE, CP_BASE_MID, CP_BASE_MID, -D_THIRD },
	{ CP_KIND_PAUSE, CP_BASE_OUTER, CP_BASE_OUTER, 0 },
	{ CP_KIND_PAUSE, CP_BASE_OUTER, CP_BASE_OUTER, -D_TEN },
	{ CP_KIND_PAUSE, CP_BASE_FIRST, CP_BASE_LAST, 0 },
	{ CP_KIND_PAUSE, CP_BASE_LAST, CP_BASE_FIRST, 0 },
	{ CP_KIND_PLAYING, CP_BASE_MID, CP_BASE_MID, D_AHEAD },
	{ CP_KIND_PLAYING, CP_BASE_MID, CP_BASE_MID, -D_SECOND },
	{ CP_KIND_PLAYING, CP_BASE_MID, CP_BASE_MID, D_HUNDRED },
	{ CP_KIND_PAUSE, CP_BASE_FIXED, CP_BASE_FIXED, CP_FIXED_OFFSET }
};

_Static_assert(sizeof(_cases) / sizeof(_cases[0]) == CP_CASES, "CP_CASES is the table's length");

// Fields counted by the VDP2's vertical blank's start, polled, as cd_auth's.
typedef struct {
	uint32_t fields;
	bool in_vblank;
} field_clock_t;

static void
_field_clock_start(field_clock_t *clock)
{
	clock->fields = 0;
	clock->in_vblank = vdp2_tvmd_vblank_in();
}

static void
_field_clock_poll(field_clock_t *clock)
{
	const bool in_vblank = vdp2_tvmd_vblank_in();

	if (in_vblank && !clock->in_vblank) {
		clock->fields++;
	}
	clock->in_vblank = in_vblank;
}

static void
_fields_wait(uint32_t fields)
{
	field_clock_t clock;

	_field_clock_start(&clock);
	while (clock.fields < fields) {
		_field_clock_poll(&clock);
	}
}

// ------------------------------------------------------------------ the screen while the steps run

#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"

// The step about to run, on the screen before it runs, so a disc that hangs shows where.
static void
_step(const char *what)
{
	dbgio_printf(AT(28, 1) "step %-34s", what);
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// ------------------------------------------------------------------ the CD block

// Fields until HIRQ has one of bits, or CP_TIMEOUT after limit fields.
static uint32_t
_hirq_wait(uint16_t bits, uint32_t limit)
{
	field_clock_t clock;

	_field_clock_start(&clock);
	while ((REG16(CP_HIRQ) & bits) == 0) {
		_field_clock_poll(&clock);
		if (clock.fields >= limit) {
			return CP_TIMEOUT;
		}
	}
	return clock.fields;
}

// HIRQ's bits written 0 are cleared, the rest kept.
static void
_hirq_clear(uint16_t bits)
{
	REG16(CP_HIRQ) = (uint16_t)~bits;
}

static void
_cr_write(uint16_t cr1, uint16_t cr2, uint16_t cr3, uint16_t cr4)
{
	REG16(CP_CR1) = cr1;
	REG16(CP_CR2) = cr2;
	REG16(CP_CR3) = cr3;
	REG16(CP_CR4) = cr4;
}

// A command as cd_auth sends it: CMOK looked for, cleared, CR1-CR4 written, CMOK looked for again, CR1-CR4 read (CR4
// last: the block's reports go on once it is read). The fields until CMOK, or CP_TIMEOUT.
static uint32_t
_command(uint16_t cr1, uint16_t cr2, uint16_t cr3, uint16_t cr4, uint32_t cr[4])
{
	(void)_hirq_wait(CP_HIRQ_CMOK, CP_CMD_WAIT_FIELDS);
	_hirq_clear(CP_HIRQ_CMOK);
	_cr_write(cr1, cr2, cr3, cr4);

	const uint32_t fields = _hirq_wait(CP_HIRQ_CMOK, CP_CMD_WAIT_FIELDS);

	cr[0] = REG16(CP_CR1);
	cr[1] = REG16(CP_CR2);
	cr[2] = REG16(CP_CR3);
	cr[3] = REG16(CP_CR4);
	return fields;
}

static uint32_t
_plain(uint16_t cr1, uint32_t cr[4])
{
	return _command(cr1, 0, 0, 0, cr);
}

// Get CD Status as a status word: the status byte << 24 | the pickup's FAD, or CP_TIMEOUT.
static uint32_t
_status_word(void)
{
	uint32_t cr[4];

	if (_plain(CP_CMD_GET_STATUS, cr) == CP_TIMEOUT) {
		return CP_TIMEOUT;
	}
	return (((cr[0] >> CP_STATUS_SHIFT) & BYTE_MASK) << STATUS_WORD_SHIFT) |
	    (((cr[2] & BYTE_MASK) << WORD_BITS) | cr[3]);
}

static bool
_signature(void)
{
	return (REG16(CP_CR1) == CP_SIG_CR1) && (REG16(CP_CR2) == CP_SIG_CR2) && (REG16(CP_CR3) == CP_SIG_CR3) &&
	    (REG16(CP_CR4) == CP_SIG_CR4);
}

static uint32_t
_signature_wait(uint32_t limit)
{
	field_clock_t clock;

	_field_clock_start(&clock);
	while (!_signature()) {
		_field_clock_poll(&clock);
		if (clock.fields >= limit) {
			return CP_TIMEOUT;
		}
	}
	return clock.fields;
}

// Get CD Status every CP_POLL_FIELDS until the drive is neither busy, seeking nor retrying (nor the command refused),
// or CP_TIMEOUT after CP_DRIVE_WAIT_FIELDS, as cd_auth's. The last status word in *word.
static uint32_t
_drive_wait(uint32_t *word)
{
	uint32_t fields = 0;

	for (;;) {
		*word = _status_word();

		const uint32_t status = *word >> STATUS_WORD_SHIFT;
		const uint32_t drive = status & CP_STATUS_MASK;
		const bool waiting = (*word == CP_TIMEOUT) || (status == CP_STATUS_REJECT) ||
		    (drive == CP_STATUS_BUSY) || (drive == CP_STATUS_SEEK) || (drive == CP_STATUS_RETRY);

		if (!waiting) {
			return fields;
		}
		if (fields >= CP_DRIVE_WAIT_FIELDS) {
			return CP_TIMEOUT;
		}
		_fields_wait(CP_POLL_FIELDS);
		fields += CP_POLL_FIELDS;
	}
}

// Get TOC's words through DTR once DRDY comes, End Data Transfer; the lead-out's FAD, or 0. *data_end gets the first
// audio track's FAD after track 1, or the lead-out's when there is none.
static uint32_t
_leadout(uint32_t *data_end)
{
	uint32_t cr[4];
	uint32_t leadout = 0;
	uint32_t audio = 0;

	_hirq_clear(CP_HIRQ_DRDY);

	const uint32_t cmd = _plain(CP_CMD_GET_TOC, cr);
	const uint32_t size = cr[1];

	_record[CP_W_TOC_FIELDS] = (cmd == CP_TIMEOUT) ? CP_TIMEOUT : _hirq_wait(CP_HIRQ_DRDY, CP_CMD_WAIT_FIELDS);
	if (_record[CP_W_TOC_FIELDS] != CP_TIMEOUT) {
		const uint32_t words = (size > CP_TOC_WORDS_MAX) ? CP_TOC_WORDS_MAX : size;
		uint32_t high = 0;

		for (uint32_t w = 0; w < words; w++) {
			const uint32_t word = REG16(CP_DTR);

			if ((w & 1) == 0) {
				high = word;
			} else {
				const uint32_t entry = (high << WORD_BITS) | word;
				const uint32_t track = w / 2;

				if (track == CP_TOC_LEADOUT) {
					leadout = entry & CP_FAD_MASK;
				} else if ((track > 0) && (track < CP_TOC_TRACKS) && (entry != CP_TOC_NO_TRACK) && (audio == 0)
				    && (((entry >> CP_TOC_CTRL_SHIFT) & CP_TOC_CTRL_DATA) == 0)) {
					audio = entry & CP_FAD_MASK;
				}
			}
		}
	}
	(void)_plain(CP_CMD_END_TRANSFER, cr);
	*data_end = ((audio != 0) && (audio < leadout)) ? audio : leadout;
	return leadout;
}

// Every partition emptied (the case before's sectors go) and the drive connected to filter 0 again.
static void
_selector_reset(void)
{
	uint32_t cr[4];

	(void)_plain(CP_CMD_RESET_SELECTOR | CP_RESET_ALL, cr);
	(void)_command(CP_CMD_SET_CONNECTION, 0, CP_FILTER << CP_OPERAND_SHIFT, 0, cr);
}

// Play Disc's CR1-CR4 for count sectors from the FAD start (cd_auth_test.h).
#define PLAY_CR1(start)		((uint16_t)(CP_CMD_PLAY | CP_POSITION_FAD | ((start) >> WORD_BITS)))
#define PLAY_CR2(start)		((uint16_t)((start) & WORD_MASK))
#define PLAY_CR3(count)		((uint16_t)((CP_PLAY_MODE << CP_OPERAND_SHIFT) | CP_POSITION_FAD | ((count) >> WORD_BITS)))
#define PLAY_CR4(count)		((uint16_t)((count) & WORD_MASK))

// An untimed Play, PEND and CSCT cleared before it.
static void
_play(uint32_t start, uint32_t count)
{
	uint32_t cr[4];

	_hirq_clear(CP_HIRQ_PEND | CP_HIRQ_CSCT);
	(void)_command(PLAY_CR1(start), PLAY_CR2(start), PLAY_CR3(count), PLAY_CR4(count), cr);
}

// Fields until count CSCTs were seen (each cleared once seen), or CP_TIMEOUT.
static uint32_t
_csct_wait(uint32_t count)
{
	field_clock_t clock;
	uint32_t seen = 0;

	_field_clock_start(&clock);
	while (seen < count) {
		if ((REG16(CP_HIRQ) & CP_HIRQ_CSCT) != 0) {
			seen++;
			_hirq_clear(CP_HIRQ_CSCT);
		}
		_field_clock_poll(&clock);
		if (clock.fields >= CP_PLAY_WAIT_FIELDS) {
			return CP_TIMEOUT;
		}
	}
	return clock.fields;
}

// The timed Play of CP_PLAY_SECTORS from to, into slot: Get CD Status before it, the FRT from the write of CR1 to
// the first CSCT and to PEND (its 16-bit steps added up, so no wrap is lost), the fields to PEND, Get CD Status after.
// While it runs, Get CD Status goes out each time the block's last answer came (CMOK), and each status that differs
// from the one before is kept with its tick, up to CP_SEQ_MAX.
static void
_timed(uint32_t *slot, uint32_t to)
{
	uint32_t cr[4];

	slot[CP_T_TO] = to;
	slot[CP_T_FROM] = _status_word();

	(void)_hirq_wait(CP_HIRQ_CMOK, CP_CMD_WAIT_FIELDS);
	_hirq_clear(CP_HIRQ_CMOK | CP_HIRQ_CSCT | CP_HIRQ_PEND);

	field_clock_t clock;
	uint16_t last = cpu_frt_count_get();
	uint32_t ticks = 0;
	uint32_t first = CP_TIMEOUT;
	uint32_t pend = CP_TIMEOUT;
	uint32_t csct = 0;
	uint32_t seq = 0;
	uint32_t seq_ticks[CP_SEQ_MAX];
	uint32_t seq_count = 0;
	uint32_t seq_last = CP_SEQ_NONE;
	bool asked = false;

	slot[CP_T_PLAY_CR1] = CP_TIMEOUT;
	slot[CP_T_PEND_FIELDS] = CP_TIMEOUT;
	_cr_write(PLAY_CR1(to), PLAY_CR2(to), PLAY_CR3(CP_PLAY_SECTORS), PLAY_CR4(CP_PLAY_SECTORS));
	_field_clock_start(&clock);
	while (clock.fields < CP_PLAY_WAIT_FIELDS) {
		const uint16_t now = cpu_frt_count_get();

		ticks += (uint16_t)(now - last);
		last = now;

		const uint16_t hirq = REG16(CP_HIRQ);

		if ((slot[CP_T_PLAY_CR1] == CP_TIMEOUT) && ((hirq & CP_HIRQ_CMOK) != 0)) {
			cr[0] = REG16(CP_CR1);
			cr[1] = REG16(CP_CR2);
			cr[2] = REG16(CP_CR3);
			cr[3] = REG16(CP_CR4);
			slot[CP_T_PLAY_CR1] = cr[0];
		} else if ((slot[CP_T_PLAY_CR1] != CP_TIMEOUT) && ((hirq & CP_HIRQ_CMOK) != 0)) {
			if (asked) {
				const uint32_t st = (REG16(CP_CR1) >> CP_STATUS_SHIFT) & BYTE_MASK;

				// CR4 read last: the block's reports go on once it is read (as _command).
				(void)REG16(CP_CR4);
				if ((st != seq_last) && (seq_count < CP_SEQ_MAX)) {
					seq |= st << ((CP_SEQ_MAX - 1 - seq_count) * BITS_PER_BYTE);
					seq_ticks[seq_count++] = ticks;
				}
				seq_last = st;
			}
			_hirq_clear(CP_HIRQ_CMOK);
			_cr_write(CP_CMD_GET_STATUS, 0, 0, 0);
			asked = true;
		}
		if ((hirq & CP_HIRQ_CSCT) != 0) {
			if (first == CP_TIMEOUT) {
				first = ticks;
			}
			csct++;
			_hirq_clear(CP_HIRQ_CSCT);
		}
		if ((hirq & CP_HIRQ_PEND) != 0) {
			pend = ticks;
			slot[CP_T_PEND_FIELDS] = clock.fields;
			break;
		}
		_field_clock_poll(&clock);
	}

	const cpu_perf_clock_t cpu_clock = cpu_perf_clock_get();

	slot[CP_T_FIRST_US] = (first == CP_TIMEOUT) ? CP_TIMEOUT
	    : cpu_perf_ticks_us(first, CPU_FRT_CLOCK_DIV_128, cpu_clock);
	slot[CP_T_PEND_US] = (pend == CP_TIMEOUT) ? CP_TIMEOUT
	    : cpu_perf_ticks_us(pend, CPU_FRT_CLOCK_DIV_128, cpu_clock);
	slot[CP_T_CSCT] = csct;
	for (uint32_t i = seq_count; i < CP_SEQ_MAX; i++) {
		seq |= CP_SEQ_NONE << ((CP_SEQ_MAX - 1 - i) * BITS_PER_BYTE);
	}
	slot[CP_T_SEQ] = seq;
	for (uint32_t i = 0; i < CP_SEQ_MAX; i++) {
		slot[CP_T_SEQ_US + i] = (i < seq_count) ? cpu_perf_ticks_us(seq_ticks[i], CPU_FRT_CLOCK_DIV_128, cpu_clock)
		    : CP_TIMEOUT;
	}
	slot[CP_T_AFTER] = _status_word();
}

// ------------------------------------------------------------------ the SMPC

// A command goes out after VBLANK-OUT (ST-169-R1 p.17), as cd_auth's.
static void
_command_window_wait(void)
{
	vdp2_tvmd_vblank_in_wait();
	vdp2_tvmd_vblank_out_wait();
}

static bool
_sf_wait(void)
{
	field_clock_t clock;

	_field_clock_start(&clock);
	while ((MEMORY_READ(8, SMPC(SF)) & SMPC_SF_BUSY) != 0) {
		_field_clock_poll(&clock);
		if (clock.fields >= CP_SMPC_WAIT_FIELDS) {
			return false;
		}
	}
	return true;
}

// SF to 1, the command, then SF falling (section 2.2).
static void
_smpc_issue(uint8_t command)
{
	_command_window_wait();
	if (!_sf_wait()) {
		return;
	}
	MEMORY_WRITE(8, SMPC(SF), SMPC_SF_BUSY);
	MEMORY_WRITE(8, SMPC(COMREG), command);
	(void)_sf_wait();
}

// ------------------------------------------------------------------ the steps

// SAROO's switch to the console's block, then CDOFF and CDON on every path, the signature and the drive (cd_auth's
// start). Janus marks smpc_smc_cdon_call "do not use": a program shouldn't turn the block on itself, and this disc
// must.
static void
_step_start(void)
{
	const uint16_t id = SAROO_ID;

	_record[CP_W_SAROO_ID] = id;
	if (id == CP_SAROO_ID) {
		_record[CP_W_PATH] = CP_PATH_SAROO;
		_step("S: SAROO off");

		const uint16_t ctrl = SAROO_CTRL;

		_record[CP_W_CTRL_BEFORE] = ctrl;
		SAROO_CTRL = ctrl & (uint16_t)~CP_SAROO_EN;
		_record[CP_W_CTRL_AFTER] = SAROO_CTRL;
	} else {
		_record[CP_W_PATH] = CP_PATH_NATIVE;
		_record[CP_W_CTRL_BEFORE] = CP_NOT_WAITED;
		_record[CP_W_CTRL_AFTER] = CP_NOT_WAITED;
	}

	_step("S: CDOFF");
	_smpc_issue(CP_SMPC_CDOFF);
	_fields_wait(CP_HELD_FIELDS);
	_step("S: CDON, the signature");
	_smpc_issue(CP_SMPC_CDON);
	_record[CP_W_SIG_FIELDS] = _signature_wait(CP_SIG_WAIT_FIELDS);
	_step("S: the drive");
	_record[CP_W_DRIVE_FIELDS] = _drive_wait(&_record[CP_W_DRIVE]);
}

// The block set up as cd_auth's read sets it (Initialize CD System once), the TOC, then the first control: the Play of
// 16 sectors from FAD 150 from the pause the spin-up left.
static void
_step_spinup(void)
{
	uint32_t cr[4];
	uint32_t * const slot = &_record[CP_W_SLOTS + CP_SLOT_SPINUP * CP_T_WORDS];

	_step("C: Reset Selector, TOC, Init");
	(void)_plain(CP_CMD_RESET_SELECTOR | CP_RESET_ALL, cr);
	_record[CP_W_LEADOUT] = _leadout(&_record[CP_W_DATA_END]);
	(void)_command(CP_CMD_INIT, 0, 0, CP_INIT_CR4, cr);
	_selector_reset();
	_step("C: the Play after the spin-up");
	slot[CP_T_FROM_REQ] = CP_NOT_WAITED;
	_timed(slot, CP_DISC_FIRST_FAD);
}

static uint32_t
_base(uint8_t base, uint32_t end)
{
	switch (base) {
	case CP_BASE_FIRST:
		return CP_DISC_FIRST_FAD + CP_PREP_SECTORS;
	case CP_BASE_INNER:
		return CP_DISC_FIRST_FAD + CP_INNER_OFFSET;
	case CP_BASE_MID:
		return (CP_DISC_FIRST_FAD + end) / 2;
	case CP_BASE_FIXED:
		return CP_FIXED_FAD;
	case CP_BASE_OUTER:
		return (end > CP_OUTER_MARGIN) ? (end - CP_OUTER_MARGIN) : 0;
	default:
		return (end > CP_END_MARGIN) ? (end - CP_END_MARGIN) : 0;
	}
}

// A FAD kept where a read of CP_PREP_SECTORS before it and a Play of CP_PLAY_SECTORS from it are on the disc.
static uint32_t
_clamp(int32_t fad, uint32_t end)
{
	const int32_t low = (int32_t)(CP_DISC_FIRST_FAD + CP_PREP_SECTORS);
	const int32_t high = (end > CP_END_MARGIN) ? (int32_t)(end - CP_END_MARGIN) : low;

	if (fad < low) {
		return (uint32_t)low;
	}
	if (fad > high) {
		return (uint32_t)((high < low) ? low : high);
	}
	return (uint32_t)fad;
}

// A case: the drive brought to its from (a read ending there and CP_SETTLE_FIELDS paused, or a long Play from
// there read CP_PLAYING_SECTORS in), then the timed Play.
static void
_case(uint32_t c, uint32_t rep, uint32_t end)
{
	const play_case_t * const k = &_cases[c];
	uint32_t * const slot = &_record[CP_W_SLOTS + (CP_SLOT_CASES + rep * CP_CASES + c) * CP_T_WORDS];
	const uint32_t from = _clamp((int32_t)_base(k->from, end), end);
	const uint32_t to = _clamp((int32_t)_base(k->to, end) + k->offset, end);

	slot[CP_T_FROM_REQ] = from;
	_selector_reset();
	if (k->kind == CP_KIND_PAUSE) {
		_play(from - CP_PREP_SECTORS, CP_PREP_SECTORS);
		(void)_hirq_wait(CP_HIRQ_PEND, CP_PLAY_WAIT_FIELDS);
		_fields_wait(CP_SETTLE_FIELDS);
	} else {
		_play(from, CP_LONG_SECTORS);
		(void)_csct_wait(CP_PLAYING_SECTORS);
	}
	_timed(slot, to);
}

static void
_step_cases(void)
{
	const uint32_t end = _record[CP_W_DATA_END];

	for (uint32_t c = 0; c < CP_CASES; c++) {
		_record[CP_W_KIND + c] = _cases[c].kind;
		_record[CP_W_FROM_BASE + c] = _cases[c].from;
		_record[CP_W_TO_BASE + c] = _cases[c].to;
		_record[CP_W_OFFSET + c] = (uint32_t)_cases[c].offset;
	}
	for (uint32_t rep = 0; rep < CP_REPS; rep++) {
		for (uint32_t c = 0; c < CP_CASES; c++) {
			dbgio_printf(AT(27, 1) "case %2lu of %lu, time %lu of %lu  ", c + 1, (uint32_t)CP_CASES, rep + 1,
			    (uint32_t)CP_REPS);
			_step("the cases");
			_case(c, rep, end);
		}
	}
}

// The second control: Auth Device, then the same Play as the first control from where it left the pickup.
static void
_step_auth(void)
{
	uint32_t cr[4];
	uint32_t * const slot = &_record[CP_W_SLOTS + CP_SLOT_AUTH * CP_T_WORDS];

	_step("A: Auth Device");
	_selector_reset();
	_hirq_clear(CP_HIRQ_EFLS);
	_record[CP_W_EFLS_FIELDS] = (_plain(CP_CMD_AUTH_DEVICE, cr) == CP_TIMEOUT) ? CP_TIMEOUT
	    : _hirq_wait(CP_HIRQ_EFLS, CP_AUTH_WAIT_FIELDS);
	_step("A: the Play after Auth Device");
	_selector_reset();
	slot[CP_T_FROM_REQ] = CP_NOT_WAITED;
	_timed(slot, CP_DISC_FIRST_FAD);
}

// ------------------------------------------------------------------ the pages

#define PAGE_FIELDS		480	// 8 s at 60 Hz: a photo can be taken of each page at any time
#define COLOR_RUNNING		RGB1555(1, 0, 0, 16)
#define COLOR_DONE		RGB1555(1, 8, 8, 8)
#define BACK_COLOR_ADDR		VDP2_VRAM_ADDR(3, 0x01FFFE)
#define DECIMAL_BASE		10
#define US_PER_MS		1000
#define US_PER_TENTH		100
#define MS_WIDTH		6	// "9999.9"
#define MS_SHOWN_MAX		99999U	// in tenths of a millisecond
#define FIELDS_WIDTH		3
#define FIELDS_SHOWN_MAX	999U
#define OFFSET_WIDTH		7	// "+225000"
#define LINE_FIRST_ROW		2
#define LINES_PER_PAGE		26	// rows 2 to 27; row 1 the title, row 28 the footer
// The lines: the path, the drive and the TOC, the two controls, the times' head, a line per case, the FADs' head, a
// line per case.
#define LINE_TIMES		5
#define LINE_FADS		(LINE_TIMES + CP_CASES)	// 0.1.0 had one line more: a 24th case of garbage, and the last FAD line cut
#define LINE_SEQS		(LINE_FADS + 1 + CP_CASES)
#define LINES			(LINE_SEQS + 1 + CP_CASES)
#define SEQ_SHOWN		3	// of CP_SEQ_MAX: what fits in 40 columns
#define PAGES			((LINES + LINES_PER_PAGE - 1) / LINES_PER_PAGE)

// Right-aligned digits of value into text[0..width), the rest spaces.
static void
_digits(uint32_t value, char *text, uint32_t width)
{
	for (uint32_t i = width; i-- > 0; ) {
		text[i] = ((value == 0) && (i != width - 1)) ? ' ' : (char)('0' + value % DECIMAL_BASE);
		value /= DECIMAL_BASE;
	}
	text[width] = '\0';
}

// Microseconds as "dddd.d" ms, "     -" for a timeout.
static const char *
_ms(uint32_t us, char text[MS_WIDTH + 1])
{
	if ((us == CP_TIMEOUT) || (us == CP_NOT_WAITED)) {
		for (uint32_t i = 0; i < MS_WIDTH; i++) {
			text[i] = ' ';
		}
		text[MS_WIDTH - 1] = '-';
		text[MS_WIDTH] = '\0';
		return text;
	}

	uint32_t tenths = (us + US_PER_TENTH / 2) / US_PER_TENTH;

	if (tenths > MS_SHOWN_MAX) {
		tenths = MS_SHOWN_MAX;
	}
	_digits(tenths / DECIMAL_BASE, text, MS_WIDTH - 2);
	text[MS_WIDTH - 2] = '.';
	text[MS_WIDTH - 1] = (char)('0' + tenths % DECIMAL_BASE);
	text[MS_WIDTH] = '\0';
	return text;
}

static const char *
_fields(uint32_t fields, char text[FIELDS_WIDTH + 1])
{
	if ((fields == CP_TIMEOUT) || (fields == CP_NOT_WAITED)) {
		return "---";
	}
	_digits((fields > FIELDS_SHOWN_MAX) ? FIELDS_SHOWN_MAX : fields, text, FIELDS_WIDTH);
	return text;
}

static const uint32_t *
_slot(uint32_t n)
{
	return &_record[CP_W_SLOTS + n * CP_T_WORDS];
}

static uint32_t
_fad(uint32_t word)
{
	return (word == CP_TIMEOUT) ? 0 : (word & CP_FAD_MASK);
}

static uint32_t
_st(uint32_t word)
{
	return (word == CP_TIMEOUT) ? BYTE_MASK : (word >> STATUS_WORD_SHIFT);
}

// A case's label: where it starts (F first, I inner, M middle, O outer, L last, V Virtua Cop's FAD; P while playing) and how far the
// Play goes from the FAD asked for, signed.
static const char *
_label(uint32_t c, char text[1 + OFFSET_WIDTH + 1])
{
	static const char bases[] = "FIMOLV";
	const uint32_t *s = _slot(CP_SLOT_CASES + c);
	const int32_t d = (int32_t)(s[CP_T_TO] - s[CP_T_FROM_REQ]);
	const uint32_t magnitude = (uint32_t)((d < 0) ? -d : d);

	text[0] = (_cases[c].kind == CP_KIND_PLAYING) ? 'P' : bases[_cases[c].from];
	_digits(magnitude, &text[1], OFFSET_WIDTH);

	// The sign just before the first digit.
	uint32_t i = 1;

	while ((i < OFFSET_WIDTH) && (text[i + 1] == ' ')) {
		i++;
	}
	text[i] = (d < 0) ? '-' : '+';
	return text;
}

static void
_control_line(const char *name, uint32_t n)
{
	char t1[MS_WIDTH + 1];
	char t2[FIELDS_WIDTH + 1];
	const uint32_t *s = _slot(n);

	dbgio_printf("%s %s PEND %sf fr %06lX", name, _ms(s[CP_T_FIRST_US], t1), _fields(s[CP_T_PEND_FIELDS], t2),
	    _fad(s[CP_T_FROM]));
}

static void
_line(uint32_t n)
{
	char l[1 + OFFSET_WIDTH + 1];
	char t1[MS_WIDTH + 1];
	char t2[MS_WIDTH + 1];
	char t3[MS_WIDTH + 1];
	char t4[MS_WIDTH + 1];
	char f1[FIELDS_WIDTH + 1];
	char f2[FIELDS_WIDTH + 1];

	if (n == 0) {
		if (_record[CP_W_PATH] == CP_PATH_SAROO) {
			dbgio_printf("SAROO %04lX CTRL %04lX>%04lX", _record[CP_W_SAROO_ID], _record[CP_W_CTRL_BEFORE],
			    _record[CP_W_CTRL_AFTER]);
		} else {
			dbgio_printf("no SAROO (ID %04lX)", _record[CP_W_SAROO_ID]);
		}
	} else if (n == 1) {
		dbgio_printf("sig %s up %s st %02lX %06lX end %06lX", _fields(_record[CP_W_SIG_FIELDS], f1),
		    _fields(_record[CP_W_DRIVE_FIELDS], f2), _st(_record[CP_W_DRIVE]), _fad(_record[CP_W_DRIVE]),
		    _record[CP_W_DATA_END]);
	} else if (n == 2) {
		_control_line("spinup", CP_SLOT_SPINUP);
	} else if (n == 3) {
		_control_line("auth  ", CP_SLOT_AUTH);
		dbgio_printf(" E%s", _fields(_record[CP_W_EFLS_FIELDS], f1));
	} else if (n == 4) {
		dbgio_printf("case    1st sector ms, 3 times  read");
	} else if (n < LINE_FADS) {
		const uint32_t c = n - LINE_TIMES;
		const uint32_t *s0 = _slot(CP_SLOT_CASES + c);
		const uint32_t *s1 = _slot(CP_SLOT_CASES + CP_CASES + c);
		const uint32_t *s2 = _slot(CP_SLOT_CASES + 2 * CP_CASES + c);
		const uint32_t read = ((s0[CP_T_FIRST_US] == CP_TIMEOUT) || (s0[CP_T_PEND_US] == CP_TIMEOUT))
		    ? CP_TIMEOUT : (s0[CP_T_PEND_US] - s0[CP_T_FIRST_US]);

		dbgio_printf("%s %s %s %s %s", _label(c, l), _ms(s0[CP_T_FIRST_US], t1), _ms(s1[CP_T_FIRST_US], t2),
		    _ms(s2[CP_T_FIRST_US], t3), _ms(read, t4));
	} else if (n == LINE_FADS) {
		dbgio_printf("case    st from>Play   st after");
	} else if (n < LINE_SEQS) {
		const uint32_t c = n - LINE_FADS - 1;
		const uint32_t *s0 = _slot(CP_SLOT_CASES + c);

		dbgio_printf("%s %02lX %06lX>%06lX %02lX %06lX", _label(c, l), _st(s0[CP_T_FROM]), _fad(s0[CP_T_FROM]),
		    s0[CP_T_TO], _st(s0[CP_T_AFTER]), _fad(s0[CP_T_AFTER]));
	} else if (n == LINE_SEQS) {
		dbgio_printf("case    status while waiting, ms");
	} else {
		const uint32_t c = n - LINE_SEQS - 1;
		const uint32_t *s0 = _slot(CP_SLOT_CASES + c);

		dbgio_printf("%s", _label(c, l));
		for (uint32_t i = 0; i < SEQ_SHOWN; i++) {
			const uint32_t st = (s0[CP_T_SEQ] >> ((CP_SEQ_MAX - 1 - i) * BITS_PER_BYTE)) & BYTE_MASK;

			if (st == CP_SEQ_NONE) {
				break;
			}
			dbgio_printf(" %02lX %s", st, _ms(s0[CP_T_SEQ_US + i], t1));
		}
	}
}

_Static_assert(CP_REPS == 3, "a case's line shows three times");

static void
_page(uint32_t page)
{
	dbgio_printf("\x1b[2J" AT(1, 1) VERSION " page %lu/%lu", page + 1, (uint32_t)PAGES);
	for (uint32_t r = 0; r < LINES_PER_PAGE; r++) {
		const uint32_t n = page * LINES_PER_PAGE + r;

		if (n >= LINES) {
			break;
		}
		dbgio_printf("\x1b[%lu;1H", LINE_FIRST_ROW + r);
		_line(n);
	}
	dbgio_printf(AT(28, 1) "complete! ms: - timed out");
}

void
main(void)
{
	// The display on before the first wait: TVSTAT's VBLANK is valid only with TVMD's DISP set (ST-058-R2, TVSTAT).
	vdp2_sync();
	vdp2_sync_wait();

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[2J" AT(1, 1) VERSION);

	cpu_frt_init(CPU_FRT_CLOCK_DIV_128);

	_step_start();
	_step_spinup();
	_step_cases();
	_step_auth();
	_record[CP_W_DONE] = CP_DONE;

	for (uint32_t w = 0; w < CP_RECORD_WORDS; w++) {
		RECORD[w] = _record[w];
	}

	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_DONE);

	for (uint32_t page = 0; ; page = (page + 1) % PAGES) {
		_page(page);
		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(BACK_COLOR_ADDR, COLOR_RUNNING);
	vdp2_tvmd_display_set();
}
