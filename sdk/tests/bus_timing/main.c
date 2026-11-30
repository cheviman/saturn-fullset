/**
 *    Name:         main.c
 *    Description:  The bus timing disc (#117): measures what each area's access costs the master SH-2, how the
 *                  slave's accesses slow it, and what the BIOS left in the bus state controllers; writes the ticks
 *                  to VDP2 VRAM for sdk/tests/bus_timing.py, shows the figures on the screen, and prints them
 *                  through stdout. Since 0.2.0 (#228) it also measures VDP2 VRAM with the display on and a cycle
 *                  pattern that gives the CPU every timing of the bank, and (#323) the kernels fetching from the
 *                  cache-through partition and the associative purge's write; 0.2.1 joins the two 0.2.0s.
 *    Version:      0.2.1
 *    Created:      27-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "bus_timing_test.h"

#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"

#define CLEAR			"\x1b[2J"
// AT() takes numbers only, as it stringifies them: a computed row goes through the escape's own format, the row
// its first argument.
#define ROW_AT			"\x1b[%lu;1H"
#define VERSION			"bus_timing 0.2.1 (#117 #228 #323)"

// 480 fields is 8 s at 60 Hz, long enough to read a page.
#define PAGE_FIELDS		480
#define PAGES			3

// The FRT at phi/8: one tick per 8 CPU cycles (bus_timing_test.h's formula).
#define FRT_CYCLES_PER_TICK	8

// The FRT's overflow interrupt counts the wraps cpu_perf uses; nothing else is let in (frt_perf's mask 14).
#define BT_MASK			14

#define BT_COMMAND_BSC		0
#define BT_COMMAND_VICTIM	1
#define BT_COMMAND_AGGRESSOR	2

// The last word of a 128 KB VDP2 VRAM bank: the back color's plane base.
#define BT_BACK_COLOR_OFF	(128 * 1024 - 2)

// #228: every timing of a bank the CPU's, access command 1110 in each of T0-T7 (ST-058-R2 p. 40, Table 3.5).
#define BT_CYCP_ALL_CPU		0xEEEEEEEEUL

// ---------- The kernels ----------

void bt_kernel_nops(uint32_t iterations, volatile void *addr);
void bt_kernel_read_b(uint32_t iterations, volatile void *addr);
void bt_kernel_read_w(uint32_t iterations, volatile void *addr);
void bt_kernel_read_l(uint32_t iterations, volatile void *addr);
void bt_kernel_write_b(uint32_t iterations, volatile void *addr);
void bt_kernel_write_w(uint32_t iterations, volatile void *addr);
void bt_kernel_write_l(uint32_t iterations, volatile void *addr);
void bt_kernel_write_l_spaced(uint32_t iterations, volatile void *addr);
void bt_kernel_read_l_stride(uint32_t iterations, volatile void *addr);
void bt_kernel_nops_ct(uint32_t iterations, volatile void *addr);
void bt_kernel_write_l_ct(uint32_t iterations, volatile void *addr);

static void (* const _kernels[BT_KERNELS])(uint32_t, volatile void *) = {
	[BT_K_NOPS] = bt_kernel_nops,
	[BT_K_READ_B] = bt_kernel_read_b,
	[BT_K_READ_W] = bt_kernel_read_w,
	[BT_K_READ_L] = bt_kernel_read_l,
	[BT_K_WRITE_B] = bt_kernel_write_b,
	[BT_K_WRITE_W] = bt_kernel_write_w,
	[BT_K_WRITE_L] = bt_kernel_write_l,
	[BT_K_WRITE_L_SPACED] = bt_kernel_write_l_spaced,
	[BT_K_READ_L_STRIDE] = bt_kernel_read_l_stride,
	[BT_K_NOPS_CT] = bt_kernel_nops_ct,
	[BT_K_WRITE_L_CT] = bt_kernel_write_l_ct,
};

// The states of a kernel's iteration that are not its accesses: the frame, plus the extra NOPs or ADDs.
static int32_t
_kernel_overhead(uint8_t kernel)
{
	int32_t s = BT_FRAME_STATES;

	if (kernel == BT_K_WRITE_L_SPACED) {
		s += BT_K_SPACED_NOPS;
	} else if (kernel == BT_K_READ_L_STRIDE) {
		s += BT_K_ACCESSES * BT_K_STRIDE_ADD_STATES;
	}

	return s;
}

static int32_t
_kernel_accesses(uint8_t kernel)
{
	if (kernel == BT_K_WRITE_L_SPACED) {
		return BT_K_SPACED_ACCESSES;
	}

	return BT_K_ACCESSES;
}

// ---------- The cases ----------

struct bt_case {
	const char *name;
	uint8_t area;
	uint8_t kernel;
};

#define X(name, area, kernel)	{ #name, area, kernel },
static const struct bt_case _cases[BT_CASE_COUNT] = {
	BT_CASES(X)
};
#undef X

struct bt_dual {
	const char *name;
	uint8_t victim;
	uint8_t varea;
	uint8_t vkernel;
	uint8_t aarea;
	uint8_t akernel;
};

#define X(name, victim, varea, vkernel, aarea, akernel) \
	{ #name, victim, varea, vkernel, aarea, akernel },
static const struct bt_dual _duals[BT_DUAL_COUNT] = {
	BT_DUAL(X)
};
#undef X

// ---------- Storage ----------

// The HWRAM area: 8 longwords, aligned to a cache line so the kernels' fetches are the same lines every run.
static uint32_t _buffer[BT_K_ACCESSES * 4] __aligned(16);

static uint32_t _ticks[BT_CASE_COUNT][2];

// The mailbox is __uncached (cache-through partition) so both CPUs see each other's writes without invalidation.
static volatile struct {
	uint8_t kernel;
	uint8_t area;
	uint32_t iterations;
	uint32_t measure;
	uint32_t ticks[2];
	uint32_t span;
	uint32_t bsc[BT_BSC_REGS];
	uint32_t ccr;
	uint32_t command;
	bool started;
	bool done;
} _mail __uncached;

static volatile bool _master_running __uncached;
static uint32_t _dual_ticks[BT_DUAL_COUNT][2];
static uint32_t _dual_span[BT_DUAL_COUNT];
static uint32_t _bsc[2][BT_BSC_REGS];
static uint32_t _ccr[2];

// ---------- Area addresses ----------

static volatile void *
_area_addr(uint8_t area)
{
	switch (area) {
	case BT_AREA_HWRAM:
		return (volatile void *)(CPU_CACHE_THROUGH | (uintptr_t)_buffer);
	case BT_AREA_HWRAM_CACHED:
		return (volatile void *)_buffer;
	case BT_AREA_HWRAM_SWEEP:
		return (volatile void *)BT_SWEEP_BASE;
	case BT_AREA_LWRAM:
		return (volatile void *)BT_ADDR_LWRAM;
	case BT_AREA_VDP1_VRAM:
		return (volatile void *)BT_ADDR_VDP1_VRAM;
	case BT_AREA_VDP1_FB:
		return (volatile void *)BT_ADDR_VDP1_FB;
	case BT_AREA_VDP2_VRAM:
	case BT_AREA_VDP2_VRAM_ON:
	case BT_AREA_VDP2_VRAM_CPU:
		return (volatile void *)BT_ADDR_VDP2_VRAM;
	case BT_AREA_VDP2_VRAM_B1:
		return (volatile void *)BT_ADDR_VDP2_VRAM_B1;
	case BT_AREA_VDP2_CRAM:
		return (volatile void *)BT_ADDR_VDP2_CRAM;
	case BT_AREA_SOUND_RAM:
		return (volatile void *)BT_ADDR_SOUND_RAM;
	case BT_AREA_BIOS_ROM:
		return (volatile void *)BT_ADDR_BIOS_ROM;
	case BT_AREA_SMPC:
		return (volatile void *)BT_ADDR_SMPC_SF;
	case BT_AREA_SCU:
		return (volatile void *)BT_ADDR_SCU_VER;
	case BT_AREA_VDP1_REG:
		return (volatile void *)BT_ADDR_VDP1_EDSR;
	case BT_AREA_VDP2_REG:
		return (volatile void *)BT_ADDR_VDP2_VCNT;
	case BT_AREA_PURGE:
		// The buffer's line in the associative purge partition, as cpu_cache_area_purge writes it (cpu_cache.c's
		// CALCULATE_PURGE_ADDRESS; the buffer is aligned to a line and at its cacheable address).
		return (volatile void *)(CPU_CACHE_PURGE | (uintptr_t)_buffer);
	default:
		return (volatile void *)(CPU_CACHE_THROUGH | (uintptr_t)_buffer);
	}
}

// ---------- Timing ----------

// One timed run: the FRT at phi/8 counts wraps, the CPU mask keeps only the FRT's overflow (14), and on the
// master the SCU's mask blocks its V-BLANK-IN (level 15) that would otherwise fire (frt_perf's reason).
static uint32_t
_timed(uint8_t kernel, volatile void *addr, uint32_t iterations)
{
	uint8_t cpu_mask = cpu_intc_mask_get();
	uint8_t scu_mask = 0;
	bool scu_changed = false;

	if (cpu_dual_executor_get() == CPU_MASTER) {
		scu_mask = scu_ic_mask_get();
		scu_ic_mask_set(SCU_IC_MASK_ALL);
		scu_changed = true;
	}
	cpu_intc_mask_set(BT_MASK);

	// FRC from 0: a case's run is under one wrap (65,536 ticks, SH7604 manual 11.2.5), so no overflow interrupt
	// lands inside it. Left running, a wrap's handler added 7 ticks to a run now and then on the native.
	cpu_frt_count_set(0);

	cpu_perf_t perf;
	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	_kernels[kernel](iterations, addr);
	cpu_perf_stop(&perf);

	cpu_intc_mask_set(cpu_mask);
	if (scu_changed) {
		scu_ic_mask_set(scu_mask);
	}

	return cpu_perf_ticks_get(&perf);
}

// N and 2N iterations; the difference cancels the call and the counter's own cycles (bus_timing_test.h).
static void
_measure_pair(uint8_t kernel, uint8_t area, volatile uint32_t ticks[2])
{
	// The cached control: read the line once so the kernel's reads are hits, not the first miss.
	if (area == BT_AREA_HWRAM_CACHED) {
		(void)*(volatile uint32_t *)_buffer;
	}

	ticks[0] = _timed(kernel, _area_addr(area), BT_ITERATIONS);
	ticks[1] = _timed(kernel, _area_addr(area), 2 * BT_ITERATIONS);
}

// ---------- The slave ----------

static void
_read_bsc(volatile uint32_t bsc[BT_BSC_REGS], volatile uint32_t *ccr)
{
	// The BSC's registers must be accessed in longwords (SH7604 manual 7.2); keep the low 16 bits.
	bsc[0] = *(volatile uint32_t *)BT_BSC_BCR1 & 0xFFFF;
	bsc[1] = *(volatile uint32_t *)BT_BSC_BCR2 & 0xFFFF;
	bsc[2] = *(volatile uint32_t *)BT_BSC_WCR & 0xFFFF;
	bsc[3] = *(volatile uint32_t *)BT_BSC_MCR & 0xFFFF;
	bsc[4] = *(volatile uint32_t *)BT_BSC_RTCSR & 0xFFFF;
	bsc[5] = *(volatile uint32_t *)BT_BSC_RTCOR & 0xFFFF;
	*ccr = *(volatile uint8_t *)BT_CCR;
}

static void
_slave_entry(void)
{
	static bool _first = true;

	if (_first) {
		cpu_perf_init();
		_first = false;
	}

	switch (_mail.command) {
	case BT_COMMAND_BSC:
		_read_bsc(_mail.bsc, &_mail.ccr);
		break;
	case BT_COMMAND_VICTIM:
		while (!_master_running) {
		}
		// The master sets the flag before its _timed has masked and started: wait until its kernel is running.
		bt_kernel_nops(BT_DUAL_SETTLE_ITERATIONS, NULL);
		_measure_pair(_mail.kernel, _mail.area, _mail.ticks);
		break;
	case BT_COMMAND_AGGRESSOR:
		_mail.started = true;
		_mail.span = _timed(_mail.kernel, _area_addr(_mail.area), _mail.iterations);
		break;
	}

	_mail.done = true;
}

// The master's side: set up the command and notify the slave. Does not wait; the caller waits for
// _mail.started or _mail.done as appropriate.
static void
_slave_run(uint32_t command)
{
	_mail.command = command;
	_mail.done = false;
	_mail.started = false;
	cpu_dual_slave_set(_slave_entry);
	cpu_dual_slave_notify();
}

// ---------- Dual (both SH-2) ----------

static void
_run_dual(uint32_t d)
{
	const struct bt_dual *p = &_duals[d];

	if (p->victim == BT_MASTER) {
		// The slave is the aggressor: it runs its kernel for the whole span while the master measures.
		_mail.kernel = p->akernel;
		_mail.area = p->aarea;
		_mail.iterations = BT_DUAL_AGGRESSOR_ITERATIONS;
		_slave_run(BT_COMMAND_AGGRESSOR);
		while (!_mail.started) {
		}
		// The slave sets the flag before its _timed has masked and started: wait until its kernel is running.
		bt_kernel_nops(BT_DUAL_SETTLE_ITERATIONS, NULL);
		_measure_pair(p->vkernel, p->varea, _dual_ticks[d]);
		while (!_mail.done) {
		}
		_dual_span[d] = _mail.span;
	} else {
		// The master is the aggressor: it runs its kernel while the slave measures.
		_master_running = false;
		_mail.kernel = p->vkernel;
		_mail.area = p->varea;
		_slave_run(BT_COMMAND_VICTIM);
		_master_running = true;
		_dual_span[d] = _timed(p->akernel, _area_addr(p->aarea), BT_DUAL_AGGRESSOR_ITERATIONS);
		while (!_mail.done) {
		}
		_dual_ticks[d][0] = _mail.ticks[0];
		_dual_ticks[d][1] = _mail.ticks[1];
		_master_running = false;
	}
}

// ---------- Display ----------

// The display register is written at the sync's VBLANK, so wait until it actually changes.
static void
_display_wait(bool on)
{
	if (on) {
		vdp2_tvmd_display_set();
	} else {
		vdp2_tvmd_display_clear();
	}
	vdp2_sync();
	vdp2_sync_wait();
	while (vdp2_tvmd_display() != on) {
	}
}

// The display-on cases: they wait for the VDP2 by the cycle patterns and the beam (#228).
static bool
_display_on_area(uint8_t area)
{
	return area == BT_AREA_VDP2_VRAM_ON || area == BT_AREA_VDP2_VRAM_B1 || area == BT_AREA_VDP2_VRAM_CPU;
}

// B0's cycle pattern registers, written at the next VBLANK as the display register is: wait until they are.
static void
_cycp_b0_wait(uint32_t raw)
{
	vdp2_vram_cycp_bank_t bank;

	bank.raw = raw;
	vdp2_vram_cycp_bank_set(VDP2_VRAM_BANK_B0, &bank);
	vdp2_sync();
	vdp2_sync_wait();
}

// ---------- The run ----------

static void
_run(void)
{
	// The 68000 off so it does not share sound RAM with the SOUND_RAM cases.
	smpc_smc_sndoff_call();

	// The master's own BSC and CCR.
	_read_bsc(_bsc[BT_MASTER], &_ccr[BT_MASTER]);

	// The slave's BSC and CCR through the mailbox.
	_slave_run(BT_COMMAND_BSC);
	while (!_mail.done) {
	}
	for (uint32_t r = 0; r < BT_BSC_REGS; r++) {
		_bsc[BT_SLAVE][r] = _mail.bsc[r];
	}
	_ccr[BT_SLAVE] = _mail.ccr;

	// Display off: the cases that do not need the screen's reads.
	_display_wait(false);
	for (uint32_t k = 0; k < BT_CASE_COUNT; k++) {
		if (_cases[k].area == BT_AREA_CACHE_OFF) {
			// The kernel's fetches go to the bus. The cache doesn't see what was written while it was off, so
			// it is purged when it comes back on (SH7604 manual 8.2.1: CE only stops its use).
			cpu_cache_disable();
			_measure_pair(_cases[k].kernel, _cases[k].area, _ticks[k]);
			cpu_cache_enable();
			cpu_cache_purge();
		} else if (!_display_on_area(_cases[k].area)) {
			_measure_pair(_cases[k].kernel, _cases[k].area, _ticks[k]);
		}
	}

	// Both CPUs at once.
	for (uint32_t d = 0; d < BT_DUAL_COUNT; d++) {
		_run_dual(d);
	}

	// Display on: the cases that need the screen's reads (VDP2's own accesses contend).
	_display_wait(true);
	for (uint32_t k = 0; k < BT_CASE_COUNT; k++) {
		if (_cases[k].area == BT_AREA_VDP2_VRAM_ON || _cases[k].area == BT_AREA_VDP2_VRAM_B1) {
			_measure_pair(_cases[k].kernel, _cases[k].area, _ticks[k]);
		}
	}

	// Display on, B0 giving the CPU every timing (#228): last, so the cases above keep their beam positions.
	const uint32_t b0 = vdp2_vram_cycp_bank_get(VDP2_VRAM_BANK_B0)->raw;
	_cycp_b0_wait(BT_CYCP_ALL_CPU);
	for (uint32_t k = 0; k < BT_CASE_COUNT; k++) {
		if (_cases[k].area == BT_AREA_VDP2_VRAM_CPU) {
			_measure_pair(_cases[k].kernel, _cases[k].area, _ticks[k]);
		}
	}
	_cycp_b0_wait(b0);
}

// ---------- Figures ----------

// Cycles per access times 100 by the header's formula, in int64_t to avoid overflow.
static int32_t
_per_access_x100(uint8_t kernel, uint32_t n, uint32_t n2)
{
	int64_t per_iter_x100 = ((int64_t)n2 - n) * FRT_CYCLES_PER_TICK * 100 / BT_ITERATIONS;

	return (int32_t)((per_iter_x100 - (int64_t)_kernel_overhead(kernel) * 100) / _kernel_accesses(kernel));
}

// Prints v (hundredths of a cycle) as a signed number with two decimals in 7 columns.
static void
_print_x100(int32_t v)
{
	long ip, dp;

	if (v < 0) {
		ip = (long)(v / 100);
		dp = (long)(-(v % 100));
		if (ip == 0) {
			// -0.xx: the integer part is 0 but the sign must show.
			dbgio_printf(" -0.%02ld", dp);
			return;
		}
	} else {
		ip = (long)(v / 100);
		dp = (long)(v % 100);
	}

	dbgio_printf("%4ld.%02ld", ip, dp);
}

// ---------- The record ----------

static void
_record(void)
{
	volatile uint32_t *record = (volatile uint32_t *)VDP2_VRAM_ADDR(0, BT_RECORD_OFFSET);

	for (uint32_t k = 0; k < BT_CASE_COUNT; k++) {
		record[BT_W_TICKS + 2 * k] = _ticks[k][0];
		record[BT_W_TICKS + 2 * k + 1] = _ticks[k][1];
	}

	for (uint32_t d = 0; d < BT_DUAL_COUNT; d++) {
		record[BT_W_DUAL + 2 * d] = _dual_ticks[d][0];
		record[BT_W_DUAL + 2 * d + 1] = _dual_ticks[d][1];
		record[BT_W_DUAL_SPAN + d] = _dual_span[d];
	}

	for (uint32_t c = 0; c < 2; c++) {
		for (uint32_t r = 0; r < BT_BSC_REGS; r++) {
			record[BT_W_BSC + BT_BSC_REGS * c + r] = _bsc[c][r];
		}
		record[BT_W_CCR + c] = _ccr[c];
	}

	record[BT_W_DONE] = BT_DONE;
}

static void
_print_stdout(void)
{
	for (uint32_t k = 0; k < BT_CASE_COUNT; k++) {
		printf("bus_timing: %s %lu %lu %ld\n", _cases[k].name, (unsigned long)_ticks[k][0],
		    (unsigned long)_ticks[k][1],
		    (long)_per_access_x100(_cases[k].kernel, _ticks[k][0], _ticks[k][1]));
	}

	for (uint32_t d = 0; d < BT_DUAL_COUNT; d++) {
		printf("bus_timing: dual %s %lu %lu %ld span %lu\n", _duals[d].name,
		    (unsigned long)_dual_ticks[d][0], (unsigned long)_dual_ticks[d][1],
		    (long)_per_access_x100(_duals[d].vkernel, _dual_ticks[d][0], _dual_ticks[d][1]),
		    (unsigned long)_dual_span[d]);
	}

	const char *names[2] = { "master", "slave" };
	for (uint32_t c = 0; c < 2; c++) {
		printf("bus_timing: bsc %s bcr1 %04lx bcr2 %04lx wcr %04lx mcr %04lx rtcsr %04lx rtcor %04lx ccr %02lx\n",
		    names[c], (unsigned long)_bsc[c][0], (unsigned long)_bsc[c][1],
		    (unsigned long)_bsc[c][2], (unsigned long)_bsc[c][3],
		    (unsigned long)_bsc[c][4], (unsigned long)_bsc[c][5],
		    (unsigned long)_ccr[c]);
	}
}

// ---------- The pages ----------

// Finds the case index for an area and kernel, or -1 if there is none.
static int32_t
_find(uint8_t area, uint8_t kernel)
{
	for (uint32_t k = 0; k < BT_CASE_COUNT; k++) {
		if (_cases[k].area == area && _cases[k].kernel == kernel) {
			return (int32_t)k;
		}
	}

	return -1;
}

static const char *
_area_name(uint8_t area)
{
	switch (area) {
	case BT_AREA_HWRAM:
		return "HWRAM";
	case BT_AREA_LWRAM:
		return "LWRAM";
	case BT_AREA_VDP1_VRAM:
		return "VDP1 VRAM";
	case BT_AREA_VDP1_FB:
		return "VDP1 FB";
	case BT_AREA_VDP2_VRAM:
		return "VDP2 VRAM";
	case BT_AREA_VDP2_CRAM:
		return "CRAM";
	case BT_AREA_SOUND_RAM:
		return "SOUND RAM";
	case BT_AREA_BIOS_ROM:
		return "BIOS ROM";
	default:
		return "?";
	}
}

// Prints a figure or a dash if the case does not exist.
static void
_print_fig(int32_t idx)
{
	if (idx < 0) {
		dbgio_printf("      -");
		return;
	}
	_print_x100(_per_access_x100(_cases[idx].kernel, _ticks[idx][0], _ticks[idx][1]));
}

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

static void
_page_memories(void)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(2, 1) "cycles an access, master alone");
	dbgio_printf(AT(4, 1) "%-10s  %s  %s  %s  %s", "area", "op", "byte", "word", "long");

	const uint8_t areas[8] = {
		BT_AREA_HWRAM, BT_AREA_LWRAM, BT_AREA_VDP1_VRAM, BT_AREA_VDP1_FB,
		BT_AREA_VDP2_VRAM, BT_AREA_VDP2_CRAM, BT_AREA_SOUND_RAM, BT_AREA_BIOS_ROM
	};

	int32_t row = 5;
	for (uint32_t a = 0; a < 8; a++) {
		// Read row.
		dbgio_printf(ROW_AT "%-10s  %c", (unsigned long)row, _area_name(areas[a]), 'R');
		_print_fig(_find(areas[a], BT_K_READ_B));
		_print_fig(_find(areas[a], BT_K_READ_W));
		_print_fig(_find(areas[a], BT_K_READ_L));
		row++;

		// Write row.
		dbgio_printf(ROW_AT "%-10s  %c", (unsigned long)row, _area_name(areas[a]), 'W');
		_print_fig(_find(areas[a], BT_K_WRITE_B));
		_print_fig(_find(areas[a], BT_K_WRITE_W));
		_print_fig(_find(areas[a], BT_K_WRITE_L));
		row++;
	}
}

static void
_page_others(void)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(2, 1) "cycles an access, master alone");

	int32_t row = 4;

	// NOP control.
	{
		int32_t idx = _find(BT_AREA_HWRAM, BT_K_NOPS);
		dbgio_printf(ROW_AT "%-10s  %s", (unsigned long)row, "nop", "(1.00)");
		if (idx >= 0) {
			_print_x100(_per_access_x100(_cases[idx].kernel, _ticks[idx][0], _ticks[idx][1]));
		}
		row++;
	}

	// The NOPs with the cache off: a NOP and its fetch from high work RAM.
	{
		int32_t idx = _find(BT_AREA_CACHE_OFF, BT_K_NOPS);
		dbgio_printf(ROW_AT "%-10s  %s", (unsigned long)row, "nop c-off", "      ");
		if (idx >= 0) {
			_print_x100(_per_access_x100(_cases[idx].kernel, _ticks[idx][0], _ticks[idx][1]));
		}
		row++;
	}

	// HWRAM cached hit.
	{
		int32_t idx = _find(BT_AREA_HWRAM_CACHED, BT_K_READ_L);
		dbgio_printf(ROW_AT "%-10s  ", (unsigned long)row, "HWRAM hit");
		_print_fig(idx);
		row++;
	}

	// HWRAM sweep (line fill).
	{
		int32_t idx = _find(BT_AREA_HWRAM_SWEEP, BT_K_READ_L_STRIDE);
		dbgio_printf(ROW_AT "%-10s  ", (unsigned long)row, "HWRAM fill");
		_print_fig(idx);
		row++;
	}

	// Spaced writes: one row per area that has a BT_K_WRITE_L_SPACED case.
	for (uint32_t k = 0; k < BT_CASE_COUNT; k++) {
		if (_cases[k].kernel == BT_K_WRITE_L_SPACED) {
			dbgio_printf(ROW_AT "%-10s  %c", (unsigned long)row, _area_name(_cases[k].area), 'W');
			_print_fig((int32_t)k);
			row++;
		}
	}

	// VDP2 display-on and bank B1.
	{
		int32_t idx;
		idx = _find(BT_AREA_VDP2_VRAM_ON, BT_K_READ_L);
		dbgio_printf(ROW_AT "%-10s  %c", (unsigned long)row, "VDP2 on", 'R');
		_print_fig(idx);
		row++;

		idx = _find(BT_AREA_VDP2_VRAM_ON, BT_K_WRITE_L);
		dbgio_printf(ROW_AT "%-10s  %c", (unsigned long)row, "VDP2 on", 'W');
		_print_fig(idx);
		row++;

		idx = _find(BT_AREA_VDP2_VRAM_B1, BT_K_READ_L);
		dbgio_printf(ROW_AT "%-10s  %c", (unsigned long)row, "VDP2 B1", 'R');
		_print_fig(idx);
		row++;

		idx = _find(BT_AREA_VDP2_VRAM_B1, BT_K_WRITE_L);
		dbgio_printf(ROW_AT "%-10s  %c", (unsigned long)row, "VDP2 B1", 'W');
		_print_fig(idx);
		row++;

		// #228: B0 with every timing the CPU's, display on.
		idx = _find(BT_AREA_VDP2_VRAM_CPU, BT_K_READ_L);
		dbgio_printf(ROW_AT "%-10s  %c", (unsigned long)row, "VDP2 cpu", 'R');
		_print_fig(idx);
		row++;

		idx = _find(BT_AREA_VDP2_VRAM_CPU, BT_K_WRITE_L);
		dbgio_printf(ROW_AT "%-10s  %c", (unsigned long)row, "VDP2 cpu", 'W');
		_print_fig(idx);
		row++;
	}

	// Register reads.
	{
		int32_t idx;
		idx = _find(BT_AREA_SMPC, BT_K_READ_B);
		dbgio_printf(ROW_AT "%-10s  %c", (unsigned long)row, "SMPC SF", 'b');
		_print_fig(idx);
		row++;

		idx = _find(BT_AREA_SCU, BT_K_READ_L);
		dbgio_printf(ROW_AT "%-10s  %c", (unsigned long)row, "SCU VER", 'l');
		_print_fig(idx);
		row++;

		idx = _find(BT_AREA_VDP1_REG, BT_K_READ_W);
		dbgio_printf(ROW_AT "%-10s  %c", (unsigned long)row, "VDP1 EDSR", 'w');
		_print_fig(idx);
		row++;

		idx = _find(BT_AREA_VDP2_REG, BT_K_READ_W);
		dbgio_printf(ROW_AT "%-10s  %c", (unsigned long)row, "VDP2 VCNT", 'w');
		_print_fig(idx);
		row++;
	}

	// From the cache-through partition with the cache on, and the associative purge (#323).
	{
		int32_t idx;
		idx = _find(BT_AREA_HWRAM, BT_K_NOPS_CT);
		dbgio_printf(ROW_AT "%-10s  ", (unsigned long)row, "nop c-thru");
		_print_fig(idx);
		row++;

		idx = _find(BT_AREA_PURGE, BT_K_WRITE_L);
		dbgio_printf(ROW_AT "%-10s  %c", (unsigned long)row, "purge", 'l');
		_print_fig(idx);
		row++;

		idx = _find(BT_AREA_PURGE, BT_K_WRITE_L_CT);
		dbgio_printf(ROW_AT "%-10s  %c", (unsigned long)row, "purge c-th", 'l');
		_print_fig(idx);
		row++;
	}
}

static void
_page_dual(void)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(2, 1) "both SH-2: the victim's cycles an access");

	int32_t row = 4;
	for (uint32_t d = 0; d < BT_DUAL_COUNT; d++) {
		dbgio_printf(ROW_AT "%-26s", (unsigned long)row, _duals[d].name);
		_print_x100(_per_access_x100(_duals[d].vkernel, _dual_ticks[d][0], _dual_ticks[d][1]));
		row++;
	}

	// The BSC registers both CPUs left.
	row = 14;
	dbgio_printf(ROW_AT "BSC    master  slave", (unsigned long)row);
	row++;

	const char *reg_names[BT_BSC_REGS + 1] = {
		"BCR1", "BCR2", "WCR", "MCR", "RTCSR", "RTCOR", "CCR"
	};
	for (uint32_t r = 0; r < BT_BSC_REGS; r++) {
		dbgio_printf(ROW_AT "%-6s %04lx   %04lx", (unsigned long)row, reg_names[r],
		    (unsigned long)_bsc[BT_MASTER][r], (unsigned long)_bsc[BT_SLAVE][r]);
		row++;
	}
	dbgio_printf(ROW_AT "%-6s %04lx   %04lx", (unsigned long)row, "CCR",
	    (unsigned long)_ccr[BT_MASTER], (unsigned long)_ccr[BT_SLAVE]);
	row++;

	// Span check: the aggressor's ticks must cover the victim's N + 2N.
	row++;
	bool span_ok = true;
	uint32_t short_d = 0;
	for (uint32_t d = 0; d < BT_DUAL_COUNT; d++) {
		if (_dual_span[d] < _dual_ticks[d][0] + _dual_ticks[d][1]) {
			span_ok = false;
			short_d = d;
			break;
		}
	}
	if (span_ok) {
		dbgio_printf(ROW_AT "spans ok", (unsigned long)row);
	} else {
		dbgio_printf(ROW_AT "span SHORT: %s", (unsigned long)row, _duals[short_d].name);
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
	cpu_perf_init();

	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(3, 1) "measuring...");
	_screen_show();

	_run();
	_record();
	_print_stdout();

	// Show the pages forever, 8 s each.
	for (uint32_t page = 0; ; page = (page + 1) % PAGES) {
		switch (page) {
		case 0:
			_page_memories();
			break;
		case 1:
			_page_others();
			break;
		case 2:
			_page_dual();
			break;
		}
		dbgio_printf(AT(27, 1) "complete! page %lu of %lu", (unsigned long)(page + 1), (unsigned long)PAGES);
		_screen_show();
		vdp2_tvmd_vblank_in_next_wait(PAGE_FIELDS);
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, BT_BACK_COLOR_OFF), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
