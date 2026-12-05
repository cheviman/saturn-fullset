/**
 *    Name:         main.c
 *    Description:  The clock change disc (#421): VDP1 VRAM, both VDP1 frame buffers, VDP2 VRAM and colour RAM are
 *                  filled with known patterns and the VDP1's write-only registers given known values, the master
 *                  issues CKCHG352 itself (COMREG, not the boot ROM's routine) and takes its NMI, and what is left
 *                  is counted, word by word, and sampled field by field (clock_change_test.h). Then the master
 *                  issues NMIREQ (an NMI known to come) and MSHON, and what each gives it is shown. Built with
 *                  CC_CONTROL, it does all of it but the CKCHG, waiting instead: every memory must read as kept.
 *                  Shown on the screen for a console and left in VDP2 VRAM for sdk/tests/clock_change.py.
 *    Version:      0.1.0
 *    Created:      04-12-2026
 *    Modified:     04-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <mm/lwram.h>
#include <string.h>

#include "clock_change_test.h"

#ifndef CC_CONTROL
#define CC_CONTROL		0
#endif

#if CC_CONTROL
#define VERSION			"clock_change 0.1.0 CONTROL (#421)"
#else
#define VERSION			"clock_change 0.1.0 CKCHG352 (#421)"
#endif

// cpu_dual's own restart after a clock change (cpu_dual.c): the clock change leaves the slave off ("Slave SH-2:
// OFF", ST-169-R1, CKCHG352 p. 30), and Janus starts it again as it had it, as vdp2_tvmd_display_res_set does after
// the boot ROM's routine.
extern void __cpu_dual_restart(void);

// ---------- The screen (vdp1_timing's escapes) ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"
#define ROW_AT			"\x1b[%lu;1H"
// 480 fields is 8 s at 60 Hz, long enough to photograph a page.
#define PAGE_FIELDS		480
#define PAGES			2
// MSHON is issued after the pages have been shown this many times: a master it resets takes the screen with it,
// so the clock change's pages are on it first.
#define CYCLES_BEFORE_MSHON	2
#define CMD_ROW			26

// ---------- The SMPC (ST-169-R1) ----------
// SF bit 0: 1 while a command is being processed; the master sets it before writing COMREG (2.2, p. 13).
#define SMPC_SF_BUSY		0x01
// The command codes (Table 2.2, p. 12).
#define SMPC_CMD_MSHON		0x00
#define SMPC_CMD_CKCHG352	0x0E
#define SMPC_CMD_CKCHG320	0x0F
#define SMPC_CMD_NMIREQ		0x18

// ---------- The VDP1 (ST-013-R3) ----------
#define TVMR_16BPP		0x0000	// TVM 000B, VBE 0 (4.1, p. 36)
// FBCR (4.2, p. 38): FCM bit 1, FCT bit 0; 11B manual change, 00B the 1-cycle mode. DIL (bit 2) and EOS (bit 4)
// are set too, as marks MODR shows: DIL draws only even or odd lines with DIE (bit 3) at 1 only, and EOS is the
// sampling of a high speed shrink, which nothing here draws.
#define FBCR_FCT		0x0001
#define FBCR_FCM		0x0002
#define FBCR_DIL		0x0004
#define FBCR_EOS		0x0010
#define FBCR_MANUAL_CHANGE	(FBCR_FCM | FBCR_FCT)
#define FBCR_MARKED		(FBCR_EOS | FBCR_DIL | FBCR_MANUAL_CHANGE)
#define FBCR_ONE_CYCLE		0x0000
#define PTMR_IDLE		0x0000
// EWLR: X1 bits 14-9, Y1 bits 8-0; EWRR: X3 bits 15-9, Y3 bits 8-0 (4.4, p. 47).
#define EW_X_SHIFT		9
#define EWLR_MARKED		((CC_ERASE_X1 << EW_X_SHIFT) | CC_ERASE_Y1)
#define EWRR_MARKED		((CC_ERASE_X3 << EW_X_SHIFT) | CC_ERASE_Y3)
// The whole 352 x 224 display, for the erase that clears the buffers at the end.
#define EWRR_ALL		((44 << EW_X_SHIFT) | 223)
// Manual section 4.2: the picture that is drawn and the one shown are swapped at the next field it names,
// that is two fields after the write, whichever field the write happened to fall in.
#define SETTLE_FIELDS		2
// The 16 bits a dot frame buffer is 512 dots a line (2.3, Figure 2.2).
#define FB_LINE_DOTS		512

// ---------- The VDP2 (ST-058-R2) ----------
// TVMD: DISP bit 15, HRESO bits 2-0, 000B 320 dots and 001B 352 dots (TVMD, p. 17).
#define TVMD_DISP		0x8000
#define TVMD_HRESO_352		0x0001
// RAMCTL: CRMD bits 13-12, mode 1 is 2048 colours of 5 bits a component (RAMCTL, p. 45; 3.4).
#define RAMCTL_CRMD_MASK	0x3000
#define RAMCTL_CRMD_1		0x1000

#define MASK_ALL		15

#define WORDS(bytes)		((bytes) / 2)

typedef struct cc_mem {
	uint32_t kept;
	uint32_t other_pattern;
	uint32_t zero;
	uint32_t other;
	uint32_t first_index;
	uint32_t first_value;
} cc_mem_t;

typedef struct cc_cmd {
	uint32_t ticks;
	uint32_t nmis;
	uint32_t sf;
	uint32_t issued;
} cc_cmd_t;

static const char * const _mem_names[CC_MEMS] = {
	"V1 VRAM", "V1 FB", "V2 VRAM", "CRAM as is", "CRAM CRMD 1"
};

static const char * const _cmd_names[CC_CMDS] = { "NMIREQ", "MSHON" };

static const uint16_t _point_x[CC_POINTS] = {
	CC_POINT_IN_X, CC_POINT_RIGHT_X, CC_POINT_BELOW_X, CC_POINT_FAR_X
};
static const uint16_t _point_y[CC_POINTS] = {
	CC_POINT_IN_Y, CC_POINT_RIGHT_Y, CC_POINT_BELOW_Y, CC_POINT_FAR_Y
};

static volatile uint32_t _nmis;
static volatile uint32_t _nmi_frc;
static volatile uint32_t _frc_high;

static uint32_t _ckchg_ticks;
static uint32_t _ckchg_nmis;
static uint32_t _ckchg_sf;
static uint32_t _modr_before;
static uint32_t _modr_after;
static uint32_t _edsr_after;
static cc_mem_t _mems[CC_MEMS];
static uint16_t _samples[CC_PHASES][CC_PHASE_FIELDS][CC_POINTS];
static cc_cmd_t _cmds[CC_CMDS];
static bool _saved;

static uint16_t *_vdp2_vram_save;
static uint16_t *_cram_save;

// ---------- Patterns ----------

static inline uint16_t
_pattern(uint16_t seed, uint32_t i)
{
	return (uint16_t)((i * CC_PATTERN_STEP) ^ seed);
}

static void
_fill(volatile uint16_t *at, uint32_t words, uint16_t seed)
{
	for (uint32_t i = 0; i < words; i++) {
		at[i] = _pattern(seed, i);
	}
}

// Counts a memory against its pattern, and, for the frame buffer, against the other buffer's.
static void
_count(cc_mem_t *mem, const volatile uint16_t *at, uint32_t words, uint16_t seed, int32_t other_seed)
{
	(void)memset(mem, 0, sizeof(*mem));
	mem->first_index = CC_NONE;

	for (uint32_t i = 0; i < words; i++) {
		const uint16_t value = at[i];
		const uint16_t expected = _pattern(seed, i);

		if (value == expected) {
			mem->kept++;
		} else if ((other_seed >= 0) && (value == _pattern((uint16_t)other_seed, i))) {
			mem->other_pattern++;
		} else if (value == 0) {
			mem->zero++;
		} else {
			if (mem->first_index == CC_NONE) {
				mem->first_index = i;
				mem->first_value = value;
			}
			mem->other++;
		}
	}
}

// ---------- Time ----------

static void
_fields_wait(uint32_t fields)
{
	// The V counter's blank with the display off as on (vdp2_tvmd.c): the clock change turns the display off.
	vdp2_tvmd_vblank_in_next_wait(fields);
}

// The FRT's 16-bit count with its wraps, for a poll loop that runs far faster than a wrap.
static uint32_t
_now(uint16_t *before)
{
	const uint16_t frc = cpu_frt_count_get();

	if (frc < *before) {
		_frc_high += 0x10000;
	}
	*before = frc;

	return _frc_high | frc;
}

static void __interrupt_handler
_nmi_handler(void)
{
	_nmi_frc = _frc_high | cpu_frt_count_get();
	_nmis++;
}

// Issues a command as a type A command is issued (ST-169-R1, 2.2, figure 2.1: SF set, COMREG written) and polls
// until the NMI comes or CC_CMD_TIMEOUT has passed. Returns the ticks to the NMI, or CC_NO_NMI.
static uint32_t
_issue(uint8_t command, uint32_t *nmis, uint32_t *sf)
{
	volatile uint8_t * const reg_sf = (volatile uint8_t *)SMPC(SF);
	uint16_t before = 0;
	uint32_t ticks = CC_NO_NMI;

	while ((*reg_sf & SMPC_SF_BUSY) != 0) {
	}

	_nmis = 0;
	_frc_high = 0;
	cpu_frt_count_set(0);

	*reg_sf = SMPC_SF_BUSY;
	MEMORY_WRITE(8, SMPC(COMREG), command);

	for (;;) {
		const uint32_t now = _now(&before);

		if (_nmis != 0) {
			ticks = _nmi_frc;
			break;
		}
		if (now >= CC_CMD_TIMEOUT) {
			break;
		}
	}

	*nmis = _nmis;
	*sf = *reg_sf;

	return ticks;
}

// ---------- The VDP1's frame buffer ----------

static volatile uint16_t *
_fb_word(uint32_t point)
{
	volatile uint16_t * const fb = (volatile uint16_t *)VDP1_FB(0);

	return &fb[(_point_y[point] * FB_LINE_DOTS) + _point_x[point]];
}

static void
_sample(uint32_t phase)
{
	for (uint32_t f = 0; f < CC_PHASE_FIELDS; f++) {
		_fields_wait(1);

		for (uint32_t p = 0; p < CC_POINTS; p++) {
			_samples[phase][f][p] = *_fb_word(p);
		}
	}
}

// ---------- The measurement ----------

static void
_prepare(void)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
	volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

	// What the screen needs is saved first: VDP2 VRAM and colour RAM are given patterns too.
	for (uint32_t i = 0; i < WORDS(VDP2_VRAM_SIZE); i++) {
		_vdp2_vram_save[i] = ((volatile uint16_t *)VDP2_VRAM_ADDR(0, 0))[i];
	}
	for (uint32_t i = 0; i < WORDS(VDP2_CRAM_SIZE); i++) {
		_cram_save[i] = ((volatile uint16_t *)VDP2_CRAM_ADDR(0))[i];
	}

	// The display off, as the clock change leaves it, so the control's VDP1 and VDP2 run as the clock change's do
	// until the readout.
	vdp2_ioregs->tvmd &= (uint16_t)~TVMD_DISP;
	vdp2_ioregs->ramctl = (uint16_t)((vdp2_ioregs->ramctl & ~RAMCTL_CRMD_MASK) | RAMCTL_CRMD_1);

	// The VDP1 quiet first. PTMR's 00B and the erase's registers take effect "with the switching of the frame
	// buffer" (ST-013-R3, system register settings switch timing, p. 35): a change takes them in, with an empty erase
	// area (the lower right's X3 at 0 is left of any dot), and a second one cuts any drawing Janus's PTM had started
	// at the first.
	vdp1_ioregs->ptmr = PTMR_IDLE;
	vdp1_ioregs->tvmr = TVMR_16BPP;
	vdp1_ioregs->ewdr = 0;
	vdp1_ioregs->ewlr = 0;
	vdp1_ioregs->ewrr = 0;
	_fields_wait(1);
	vdp1_ioregs->fbcr = FBCR_MANUAL_CHANGE;
	_fields_wait(SETTLE_FIELDS);
	vdp1_ioregs->fbcr = FBCR_MANUAL_CHANGE;
	_fields_wait(SETTLE_FIELDS);

	// The frame buffers: A in one, a change, B in the other. A is then displayed and B is the one the CPU sees.
	_fill((volatile uint16_t *)VDP1_FB(0), WORDS(VDP1_FB_SIZE), CC_SEED_FB_A);
	vdp1_ioregs->fbcr = FBCR_MANUAL_CHANGE;
	_fields_wait(SETTLE_FIELDS);
	_fill((volatile uint16_t *)VDP1_FB(0), WORDS(VDP1_FB_SIZE), CC_SEED_FB_B);

	// The marks: FBCR's bits MODR shows (the write asks for one more change, done before the command: A is then
	// the one the CPU sees and B the displayed one, which _count checks), and the erase's registers, which nothing
	// uses until phase 2.
	vdp1_ioregs->ewdr = CC_EWDR;
	vdp1_ioregs->ewlr = EWLR_MARKED;
	vdp1_ioregs->ewrr = EWRR_MARKED;
	vdp1_ioregs->fbcr = FBCR_MARKED;
	_fields_wait(SETTLE_FIELDS);

	_fill((volatile uint16_t *)VDP1_VRAM(0), WORDS(VDP1_VRAM_SIZE), CC_SEED_VDP1_VRAM);
	_fill((volatile uint16_t *)VDP2_VRAM_ADDR(0, 0), WORDS(VDP2_VRAM_SIZE), CC_SEED_VDP2_VRAM);
	_fill((volatile uint16_t *)VDP2_CRAM_ADDR(0), WORDS(VDP2_CRAM_SIZE), CC_SEED_CRAM);

	_modr_before = vdp1_ioregs->modr;
}

static void
_readout(void)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;
	volatile vdp2_ioregs_t * const vdp2_ioregs = (volatile vdp2_ioregs_t *)VDP2_IOREG_BASE;

	_modr_after = vdp1_ioregs->modr;
	_edsr_after = vdp1_ioregs->edsr;

	_count(&_mems[CC_MEM_VDP1_VRAM], (volatile uint16_t *)VDP1_VRAM(0), WORDS(VDP1_VRAM_SIZE),
	    CC_SEED_VDP1_VRAM, -1);
	// After _prepare's last change the CPU sees A's buffer.
	_count(&_mems[CC_MEM_FB], (volatile uint16_t *)VDP1_FB(0), WORDS(VDP1_FB_SIZE), CC_SEED_FB_A, CC_SEED_FB_B);
	_count(&_mems[CC_MEM_VDP2_VRAM], (volatile uint16_t *)VDP2_VRAM_ADDR(0, 0), WORDS(VDP2_VRAM_SIZE),
	    CC_SEED_VDP2_VRAM, -1);
	_count(&_mems[CC_MEM_CRAM_AS_IS], (volatile uint16_t *)VDP2_CRAM_ADDR(0), WORDS(VDP2_CRAM_SIZE),
	    CC_SEED_CRAM, -1);
	vdp2_ioregs->ramctl = (uint16_t)((vdp2_ioregs->ramctl & ~RAMCTL_CRMD_MASK) | RAMCTL_CRMD_1);
	_count(&_mems[CC_MEM_CRAM_MODE_1], (volatile uint16_t *)VDP2_CRAM_ADDR(0), WORDS(VDP2_CRAM_SIZE),
	    CC_SEED_CRAM, -1);

	// Phase 1: nothing written. Phase 2: the 1-cycle mode, with the display on at the clock's resolution so the
	// VDP1 displays, and erases, as it does in a program.
	_sample(0);
	vdp2_ioregs->tvmd = (uint16_t)(TVMD_DISP | (CC_CONTROL ? 0 : TVMD_HRESO_352));
	vdp1_ioregs->fbcr = FBCR_ONE_CYCLE;
	_sample(1);
}

// The screen's memories back, and the VDP1 left erasing to transparent: what dbgio shows is on VDP2 VRAM and colour
// RAM, which the patterns and the command changed.
static void
_restore(void)
{
	volatile vdp1_ioregs_t * const vdp1_ioregs = (volatile vdp1_ioregs_t *)VDP1_IOREG_BASE;

	vdp1_ioregs->ewdr = 0;
	vdp1_ioregs->ewlr = 0;
	vdp1_ioregs->ewrr = EWRR_ALL;
	vdp1_ioregs->fbcr = FBCR_ONE_CYCLE;
	_fields_wait(SETTLE_FIELDS);

	for (uint32_t i = 0; i < WORDS(VDP2_VRAM_SIZE); i++) {
		((volatile uint16_t *)VDP2_VRAM_ADDR(0, 0))[i] = _vdp2_vram_save[i];
	}
	for (uint32_t i = 0; i < WORDS(VDP2_CRAM_SIZE); i++) {
		((volatile uint16_t *)VDP2_CRAM_ADDR(0))[i] = _cram_save[i];
	}
}

static void
_measure(void)
{
	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();
	const cpu_intc_ihr_t nmi_previous = cpu_intc_ihr_get(CPU_INTC_INTERRUPT_NMI);

	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(MASK_ALL);
	cpu_intc_ihr_set(CPU_INTC_INTERRUPT_NMI, _nmi_handler);

	_prepare();

#if CC_CONTROL
	// The control waits as long as the clock change would (its "100 msec +", ST-169-R1 p. 30), in fields.
	_fields_wait(SETTLE_FIELDS * 4);
	_ckchg_ticks = CC_NO_NMI;
	_ckchg_nmis = 0;
	_ckchg_sf = *(volatile uint8_t *)SMPC(SF);
#else
	_ckchg_ticks = _issue(SMPC_CMD_CKCHG352, &_ckchg_nmis, &_ckchg_sf);
#endif

	_readout();

#if !CC_CONTROL
	// Back to the 320 mode's clock the program was built for, the same way, and the slave started again.
	uint32_t nmis;
	uint32_t sf;

	(void)_issue(SMPC_CMD_CKCHG320, &nmis, &sf);
	__cpu_dual_restart();
#endif

	_restore();

	cpu_intc_ihr_set(CPU_INTC_INTERRUPT_NMI, nmi_previous);
	cpu_intc_mask_set(cpu_mask);
	scu_ic_mask_set(scu_mask);
}

static void
_command(uint32_t c, uint8_t command)
{
	const uint8_t cpu_mask = cpu_intc_mask_get();
	const cpu_intc_ihr_t nmi_previous = cpu_intc_ihr_get(CPU_INTC_INTERRUPT_NMI);

	cpu_intc_mask_set(MASK_ALL);
	cpu_intc_ihr_set(CPU_INTC_INTERRUPT_NMI, _nmi_handler);

	_cmds[c].issued = 1;
	_cmds[c].ticks = _issue(command, &_cmds[c].nmis, &_cmds[c].sf);

	cpu_intc_ihr_set(CPU_INTC_INTERRUPT_NMI, nmi_previous);
	cpu_intc_mask_set(cpu_mask);
}

// ---------- The record ----------

static void
_record(void)
{
	volatile uint32_t * const record = (volatile uint32_t *)VDP2_VRAM_ADDR(0, CC_RECORD_OFFSET);

	record[CC_W_MAGIC] = CC_MAGIC;
	record[CC_W_CONTROL] = CC_CONTROL;
	record[CC_W_CKCHG] = _ckchg_ticks;
	record[CC_W_CKCHG + 1] = _ckchg_nmis;
	record[CC_W_CKCHG + 2] = _ckchg_sf;
	record[CC_W_MODR] = _modr_before;
	record[CC_W_MODR + 1] = _modr_after;
	record[CC_W_EDSR] = _edsr_after;

	for (uint32_t m = 0; m < CC_MEMS; m++) {
		const uint32_t w = CC_W_MEMS + (CC_MEM_WORDS * m);

		record[w] = _mems[m].kept;
		record[w + 1] = _mems[m].other_pattern;
		record[w + 2] = _mems[m].zero;
		record[w + 3] = _mems[m].other;
		record[w + 4] = _mems[m].first_index;
		record[w + 5] = _mems[m].first_value;
	}

	for (uint32_t p = 0; p < CC_PHASES; p++) {
		for (uint32_t f = 0; f < CC_PHASE_FIELDS; f++) {
			for (uint32_t i = 0; i < CC_POINTS; i++) {
				record[CC_W_SAMPLES + (CC_POINTS * ((p * CC_PHASE_FIELDS) + f)) + i] = _samples[p][f][i];
			}
		}
	}

	for (uint32_t c = 0; c < CC_CMDS; c++) {
		const uint32_t w = CC_W_CMDS + (CC_CMD_WORDS * c);

		record[w] = _cmds[c].ticks;
		record[w + 1] = _cmds[c].nmis;
		record[w + 2] = _cmds[c].sf;
		record[w + 3] = _cmds[c].issued;
	}

	record[CC_W_DONE] = CC_DONE;
}

// ---------- The pages ----------

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_commands_show(void)
{
	for (uint32_t c = 0; c < CC_CMDS; c++) {
		dbgio_printf(ROW_AT "%-7s", (unsigned long)(CMD_ROW + c), _cmd_names[c]);

		if (_cmds[c].issued == 0) {
			dbgio_printf("not issued yet");
		} else if (_cmds[c].ticks == CC_NO_NMI) {
			dbgio_printf("no NMI  nmis %lu sf %02lx", (unsigned long)_cmds[c].nmis, (unsigned long)_cmds[c].sf);
		} else {
			dbgio_printf("NMI %8lu tk nmis %lu sf %02lx", (unsigned long)_cmds[c].ticks,
			    (unsigned long)_cmds[c].nmis, (unsigned long)_cmds[c].sf);
		}
	}
}

// The memories: per memory its counts, and the first word that is neither its pattern nor zero.
static void
_page_memories(void)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION);
	if (!_saved) {
		dbgio_printf(AT(3, 1) "no low work RAM to save VDP2 VRAM in");
		return;
	}
	if (_ckchg_ticks == CC_NO_NMI) {
		dbgio_printf(AT(2, 1) "ckchg  no NMI  nmis %lu sf %02lx", (unsigned long)_ckchg_nmis,
		    (unsigned long)_ckchg_sf);
	} else {
		dbgio_printf(AT(2, 1) "ckchg  NMI %8lu tk nmis %lu sf %02lx", (unsigned long)_ckchg_ticks,
		    (unsigned long)_ckchg_nmis, (unsigned long)_ckchg_sf);
	}
	dbgio_printf(AT(3, 1) "MODR %04lx -> %04lx  EDSR %04lx", (unsigned long)_modr_before,
	    (unsigned long)_modr_after, (unsigned long)_edsr_after);
	dbgio_printf(AT(5, 1) "memory        kept  othr  zero  else");

	for (uint32_t m = 0; m < CC_MEMS; m++) {
		const cc_mem_t * const mem = &_mems[m];
		const unsigned long row = 6 + (3 * m);

		dbgio_printf(ROW_AT "%-11s%7lu%6lu%6lu%6lu", row, _mem_names[m], (unsigned long)mem->kept,
		    (unsigned long)mem->other_pattern, (unsigned long)mem->zero, (unsigned long)mem->other);
		if (mem->first_index == CC_NONE) {
			dbgio_printf(ROW_AT "  first else: none", row + 1);
		} else {
			dbgio_printf(ROW_AT "  first else: word %05lx = %04lx", row + 1, (unsigned long)mem->first_index,
			    (unsigned long)mem->first_value);
		}
	}
}

// The frame buffer's samples: per field, the word at each point, with what A's and B's patterns put there.
static void
_page_samples(void)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION " FB");
	dbgio_printf(AT(2, 1) "point      in right below   far");
	dbgio_printf(AT(3, 1) "A      ");
	for (uint32_t p = 0; p < CC_POINTS; p++) {
		const uint32_t i = (_point_y[p] * FB_LINE_DOTS) + _point_x[p];

		dbgio_printf(" %04x ", (unsigned int)_pattern(CC_SEED_FB_A, i));
	}
	dbgio_printf(AT(4, 1) "B      ");
	for (uint32_t p = 0; p < CC_POINTS; p++) {
		const uint32_t i = (_point_y[p] * FB_LINE_DOTS) + _point_x[p];

		dbgio_printf(" %04x ", (unsigned int)_pattern(CC_SEED_FB_B, i));
	}
	dbgio_printf(AT(5, 1) "EWDR set %04x", (unsigned int)CC_EWDR);

	for (uint32_t ph = 0; ph < CC_PHASES; ph++) {
		for (uint32_t f = 0; f < CC_PHASE_FIELDS; f++) {
			dbgio_printf(ROW_AT "P%lu f%lu  ", (unsigned long)(7 + (ph * (CC_PHASE_FIELDS + 1)) + f),
			    (unsigned long)(ph + 1), (unsigned long)f);
			for (uint32_t p = 0; p < CC_POINTS; p++) {
				dbgio_printf(" %04x ", (unsigned int)_samples[ph][f][p]);
			}
		}
	}
}

// ---------- Entry ----------

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);

	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(3, 1) "measuring...");
	_screen_show();

	_vdp2_vram_save = lwram_malloc(VDP2_VRAM_SIZE);
	_cram_save = lwram_malloc(VDP2_CRAM_SIZE);
	_saved = (_vdp2_vram_save != NULL) && (_cram_save != NULL);

	if (_saved) {
		_measure();
	}

	for (uint32_t cycle = 0; ; cycle++) {
		if (_saved && (cycle == CYCLES_BEFORE_MSHON)) {
			_command(CC_CMD_NMIREQ, SMPC_CMD_NMIREQ);
			_command(CC_CMD_MSHON, SMPC_CMD_MSHON);
		}
		if (_saved) {
			_record();
		}

		for (uint32_t page = 0; page < PAGES; page++) {
			if (page == 0) {
				_page_memories();
			} else {
				_page_samples();
			}
			_commands_show();
			dbgio_printf(ROW_AT "complete! page %lu of %lu", (unsigned long)(CMD_ROW + CC_CMDS),
			    (unsigned long)(page + 1), (unsigned long)PAGES);
			_screen_show();
			vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
		}
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
