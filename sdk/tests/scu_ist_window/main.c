/*
 *    Name:         main.c
 *    Description:  The window around an H-Blank-IN in which an IST write loses the rise (cheviman/saturn-chevoz#174,
 *                  the SCU bulletin's item 07; scu_ist 0.1.0 lost 87 of 1024 with writes between its reads). Every
 *                  SCU interrupt and the CPU's are masked. A trial waits for the H-Blank-IN's bit, resets it, spins K
 *                  rounds of a 4-cycle loop (dt, bf), makes ONE write, and then reads IST until the bit rises: later
 *                  than a line and a half after the first rise, the rise between was lost. A line is about 427 rounds
 *                  (NTSC, 320 dots), and K goes over 372-467.
 *
 *                  Three arms, the same trials: all ones (Table 3.8: a 1 maintains), a 0 to another bit (timer 0's),
 *                  and no write, the control, which must lose nothing.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#define VERSION			"IST WINDOW 0.1.0"
#define K_FIRST			372
#define KS			96
#define TRIALS			16
#define ARMS			3
#define TIMEOUT_TICKS		4000
#define COLUMN_ROWS		24

static uint8_t _lost[KS][ARMS];
static uint16_t _line_ticks;

static inline void
_ist_write(uint32_t value)
{
	MEMORY_WRITE(32, SCU(IST), value);
}

// Waits for the H-Blank-IN bit: the FRT's count when it was seen, or TIMEOUT_TICKS.
static inline uint16_t __always_inline
_rise(void)
{
	for (;;) {
		if ((MEMORY_READ(32, SCU(IST)) & SCU_IC_IST_HBLANK_IN) != 0) {
			return cpu_frt_count_get();
		}
		if (cpu_frt_count_get() >= TIMEOUT_TICKS) {
			return TIMEOUT_TICKS;
		}
	}
}

// From the cache, at a fixed place: the loop's four cycles a round are the sweep's step. Whether the rise after the
// write was lost.
static bool __noinline __aligned(16)
_trial(uint32_t k, uint32_t value, bool write)
{
	_ist_write(~(uint32_t)SCU_IC_IST_HBLANK_IN);
	cpu_frt_count_set(0);
	(void)_rise();
	cpu_frt_count_set(0);
	_ist_write(~(uint32_t)SCU_IC_IST_HBLANK_IN);

	__asm__ volatile ("\t.align 2\n1:\tdt %0\n\tbf 1b" : "+r" (k) : : "t");

	if (write) {
		_ist_write(value);
	}

	return _rise() > (uint16_t)((3 * _line_ticks) / 2);
}

static void
_sweep(void)
{
	// A line in the FRT's counts: eight rises.
	_ist_write(~(uint32_t)SCU_IC_IST_HBLANK_IN);
	cpu_frt_count_set(0);
	(void)_rise();
	cpu_frt_count_set(0);
	for (uint32_t i = 0; i < 8; i++) {
		_ist_write(~(uint32_t)SCU_IC_IST_HBLANK_IN);
		(void)MEMORY_READ(32, SCU(IST));
		(void)_rise();
	}
	_line_ticks = cpu_frt_count_get() / 8;

	// The arms take turns at each K, so no drift falls on one of them.
	for (uint32_t i = 0; i < KS; i++) {
		for (uint32_t t = 0; t < TRIALS; t++) {
			_lost[i][0] += _trial(K_FIRST + i, 0xFFFFFFFFUL, true);
			_lost[i][1] += _trial(K_FIRST + i, ~(uint32_t)SCU_IC_IST_TIMER_0, true);
			_lost[i][2] += _trial(K_FIRST + i, 0, false);
		}
	}
}

int
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf("\x1b[1;1H" VERSION "  running");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);

	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();

	scu_ic_mask_set(SCU_IC_MASK_ALL);
	cpu_intc_mask_set(15);
	_sweep();
	scu_ic_mask_set(scu_mask);
	cpu_intc_mask_set(cpu_mask);

	uint32_t total[ARMS] = {0, 0, 0};

	for (uint32_t i = 0; i < KS; i++) {
		for (uint32_t a = 0; a < ARMS; a++) {
			total[a] += _lost[i][a];
		}
		(void)printf("ist_window k %lu ones %u zero %u none %u\n", (unsigned long)(K_FIRST + i), _lost[i][0],
		    _lost[i][1], _lost[i][2]);
	}

	dbgio_printf("\x1b[2J\x1b[1;1H" VERSION "  line %u ticks phi/8", _line_ticks);
	dbgio_printf("\x1b[2;1HK: lost of 16, all ones / 0 to timer0");
	for (uint32_t i = 0; i < KS; i++) {
		dbgio_printf("\x1b[%lu;%luH%3lu%3u%3u", (unsigned long)(3 + (i % COLUMN_ROWS)),
		    (unsigned long)(1 + ((i / COLUMN_ROWS) * 10)), (unsigned long)(K_FIRST + i), _lost[i][0], _lost[i][1]);
	}
	dbgio_printf("\x1b[27;1Htotal ones %lu zero %lu", (unsigned long)total[0], (unsigned long)total[1]);
	dbgio_printf("\x1b[28;1Hcontrol, no write: %lu lost %s", (unsigned long)total[2], (total[2] == 0) ? "OK" : "BAD");
	(void)printf("ist_window total %lu %lu %lu line %u\n", (unsigned long)total[0], (unsigned long)total[1],
	    (unsigned long)total[2], _line_ticks);

	for (;;) {
		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
