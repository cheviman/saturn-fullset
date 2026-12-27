/**
 *    Name:         main.c
 *    Description:  The bus timing disc (#117): measures what each area's access costs the master SH-2, how the
 *                  slave's accesses slow it, and what the BIOS left in the bus state controllers; writes the ticks
 *                  to VDP2 VRAM for sdk/tests/bus_timing.py, shows the figures on the screen, and prints them
 *                  through stdout. Since 0.2.0 (#228) it also measures VDP2 VRAM with the display on and a cycle
 *                  pattern that gives the CPU every timing of the bank, and (#323) the kernels fetching from the
 *                  cache-through partition and the associative purge's write; 0.2.1 joins the two 0.2.0s. 0.3.0
 *                  (cheviman/saturn-chevoz#78, #186-#190, #192, #193, #210) adds the CD block's, the SCSP's and the
 *                  other registers, backup RAM (read only), low work RAM with the cache off, the writes spaced 48
 *                  NOPs, more pairs of both SH-2 and the SCU DMA. 0.3.1 (cheviman/saturn-chevoz#192, #193) adds the
 *                  start spread's page: the rows that move with where a run starts, from a fixed beam point, their
 *                  least, median and most beside the figure measured as 0.2.1 did.
 *    Version:      0.3.1
 *    Created:      27-11-2026
 *    Modified:     26-12-2026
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
#define VERSION			"bus_timing 0.3.1"

// 480 fields is 8 s at 60 Hz, long enough to read a page.
#define PAGE_FIELDS		480
#define PAGES			10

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

void bt_kernel_nops(uint32_t iterations, volatile void *addr, uint32_t value);
void bt_kernel_read_b(uint32_t iterations, volatile void *addr, uint32_t value);
void bt_kernel_read_w(uint32_t iterations, volatile void *addr, uint32_t value);
void bt_kernel_read_l(uint32_t iterations, volatile void *addr, uint32_t value);
void bt_kernel_write_b(uint32_t iterations, volatile void *addr, uint32_t value);
void bt_kernel_write_w(uint32_t iterations, volatile void *addr, uint32_t value);
void bt_kernel_write_l(uint32_t iterations, volatile void *addr, uint32_t value);
void bt_kernel_write_l_spaced(uint32_t iterations, volatile void *addr, uint32_t value);
void bt_kernel_read_l_stride(uint32_t iterations, volatile void *addr, uint32_t value);
void bt_kernel_nops_ct(uint32_t iterations, volatile void *addr, uint32_t value);
void bt_kernel_write_l_ct(uint32_t iterations, volatile void *addr, uint32_t value);
void bt_kernel_reg_ww(uint32_t iterations, volatile void *addr, uint32_t value);
void bt_kernel_reg_wl(uint32_t iterations, volatile void *addr, uint32_t value);
void bt_kernel_reg_ww_s15(uint32_t iterations, volatile void *addr, uint32_t value);
void bt_kernel_reg_ww_s48(uint32_t iterations, volatile void *addr, uint32_t value);
void bt_kernel_reg_wl_s15(uint32_t iterations, volatile void *addr, uint32_t value);
void bt_kernel_reg_wl_s48(uint32_t iterations, volatile void *addr, uint32_t value);
void bt_kernel_write_l_s48(uint32_t iterations, volatile void *addr, uint32_t value);
uint32_t bt_dma_run(volatile uint32_t *flag, volatile uint32_t *den, uint32_t value, uint32_t limit);

typedef void (*kernel_t)(uint32_t, volatile void *, uint32_t);

// BT_K_NOPS_COPY is filled in by _run: the NOPs' copy in low work RAM.
static kernel_t _kernels[BT_KERNELS] = {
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
	[BT_K_REG_WW] = bt_kernel_reg_ww,
	[BT_K_REG_WL] = bt_kernel_reg_wl,
	[BT_K_REG_WW_S15] = bt_kernel_reg_ww_s15,
	[BT_K_REG_WW_S48] = bt_kernel_reg_ww_s48,
	[BT_K_REG_WL_S15] = bt_kernel_reg_wl_s15,
	[BT_K_REG_WL_S48] = bt_kernel_reg_wl_s48,
	[BT_K_WRITE_L_S48] = bt_kernel_write_l_s48,
};

// The states of a kernel's iteration that are not its accesses: the frame, plus the extra NOPs or ADDs.
static int32_t
_kernel_overhead(uint8_t kernel)
{
	int32_t s = BT_FRAME_STATES;

	if (kernel == BT_K_WRITE_L_SPACED || kernel == BT_K_REG_WW_S15 || kernel == BT_K_REG_WL_S15) {
		s += BT_K_SPACED_NOPS;
	} else if (kernel == BT_K_REG_WW_S48 || kernel == BT_K_REG_WL_S48 || kernel == BT_K_WRITE_L_S48) {
		s += BT_K_SPACED48_NOPS;
	} else if (kernel == BT_K_READ_L_STRIDE) {
		s += BT_K_ACCESSES * BT_K_STRIDE_ADD_STATES;
	}

	return s;
}

static int32_t
_kernel_accesses(uint8_t kernel)
{
	if (kernel == BT_K_WRITE_L_SPACED || (kernel >= BT_K_REG_WW_S15 && kernel <= BT_K_WRITE_L_S48)) {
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
// The first start's ticks of each case, no delay before it: what 0.2.1 measured.
static uint32_t _first_start[BT_CASE_COUNT][2];

// The rows the start spread's page repeats: those whose figure moves with where the run starts (on chevoz, with the
// build and the boot), and the other two display-on rows.
#define SPREAD_ROWS		7

static const uint8_t _spread_cases[SPREAD_ROWS] = {
	BT_CASE_HWRAM_WLS, BT_CASE_LWRAM_WLS, BT_CASE_SOUND_RAM_WLS, BT_CASE_VDP2_VRAM_ON_WL,
	BT_CASE_VDP2_VRAM_B1_RL, BT_CASE_VDP2_VRAM_ON_RL, BT_CASE_VDP2_VRAM_B1_WL
};
// Least, median and most of the starts' 2N - N.
static uint32_t _spread[SPREAD_ROWS][3][2];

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
	case BT_AREA_CD_HIRQ:
		return (volatile void *)BT_ADDR_CD_HIRQ;
	case BT_AREA_CD_DATA:
		return (volatile void *)BT_ADDR_CD_DATA;
	case BT_AREA_SCSP_REG:
		return (volatile void *)BT_ADDR_SCSP_LEA31;
	case BT_AREA_VDP1_EWDR:
		return (volatile void *)BT_ADDR_VDP1_EWDR;
	case BT_AREA_VDP2_COBB:
		return (volatile void *)BT_ADDR_VDP2_COBB;
	case BT_AREA_SCU_T0C:
		return (volatile void *)BT_ADDR_SCU_T0C;
	case BT_AREA_BACKUP:
		return (volatile void *)BT_ADDR_BACKUP_B;
	case BT_AREA_BACKUP_WORD:
		return (volatile void *)BT_ADDR_BACKUP_W;
	case BT_AREA_LWRAM_SWEEP:
		return (volatile void *)BT_LWRAM_SWEEP_BASE;
	default:
		return (volatile void *)(CPU_CACHE_THROUGH | (uintptr_t)_buffer);
	}
}

// What the register writes write (bus_timing_test.h): HIRQ keeps its bits with 1s, T0C is a timer that is off.
static uint32_t
_area_value(uint8_t area)
{
	switch (area) {
	case BT_AREA_CD_HIRQ:
		return 0xFFFF;
	case BT_AREA_SCU_T0C:
		return 0x3FF;
	default:
		return 0;
	}
}

// The backup RAM cases never write: a write there is in the user's saves.
static_assert(BT_AREA_BACKUP != BT_AREA_CD_HIRQ);

// ---------- Timing ----------

// One timed run: the FRT at phi/8 counts wraps, the CPU mask keeps only the FRT's overflow (14), and on the
// master the SCU's mask blocks its V-BLANK-IN (level 15) that would otherwise fire (frt_perf's reason).
static uint32_t
_timed(uint8_t kernel, volatile void *addr, uint32_t iterations, uint32_t value)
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
	_kernels[kernel](iterations, addr, value);
	cpu_perf_stop(&perf);

	cpu_intc_mask_set(cpu_mask);
	if (scu_changed) {
		scu_ic_mask_set(scu_mask);
	}

	return cpu_perf_ticks_get(&perf);
}

#define BT_STARTS		8

static uint32_t
_case_of(uint8_t kernel, uint8_t area)
{
	for (uint32_t k = 0; k < BT_CASE_COUNT; k++) {
		if ((_cases[k].kernel == kernel) && (_cases[k].area == area)) {
			return k;
		}
	}

	return 0;
}

// The pairs of ticks kept in the order of their difference.
static void
_sorted_add(uint32_t *n, uint32_t *n2, uint32_t count, uint32_t first, uint32_t second)
{
	uint32_t at = count;

	while ((at > 0) && ((n2[at - 1] - n[at - 1]) > (second - first))) {
		n[at] = n[at - 1];
		n2[at] = n2[at - 1];
		at--;
	}
	n[at] = first;
	n2[at] = second;
}

// N and 2N iterations; the difference cancels the call and the counter's own cycles (bus_timing_test.h).
static void
_measure_pair(uint8_t kernel, uint8_t area, volatile uint32_t ticks[2])
{
	// The cached control: read the line once so the kernel's reads are hits, not the first miss.
	if (area == BT_AREA_HWRAM_CACHED) {
		(void)*(volatile uint32_t *)_buffer;
	}

	// One access a round leaves 256 accesses over the difference, and where the run starts against the DRAM's
	// refresh moves that difference by up to 16 ticks, half a cycle an access, in one build (measured on the native
	// at 16 starts; the 8-access kernels, 0.2). Those kernels are run at BT_STARTS starts and the median kept.
	const bool spaced = (kernel == BT_K_WRITE_L_SPACED) || (kernel == BT_K_WRITE_L_S48) ||
	    (kernel == BT_K_REG_WW_S15) || (kernel == BT_K_REG_WL_S15) ||
	    (kernel == BT_K_REG_WW_S48) || (kernel == BT_K_REG_WL_S48);
	const uint32_t starts = spaced ? BT_STARTS : 1;
	uint32_t n[BT_STARTS];
	uint32_t n2[BT_STARTS];

	for (uint32_t s = 0; s < starts; s++) {
		for (volatile uint32_t i = 0; i < s * 7; i++) {
		}

		const uint32_t first = _timed(kernel, _area_addr(area), BT_ITERATIONS, _area_value(area));
		const uint32_t second = _timed(kernel, _area_addr(area), 2 * BT_ITERATIONS, _area_value(area));

		if (s == 0) {
			volatile uint32_t * const kept = _first_start[_case_of(kernel, area)];

			kept[0] = first;
			kept[1] = second;
		}
		_sorted_add(n, n2, s, first, second);
	}

	ticks[0] = n[starts / 2];
	ticks[1] = n2[starts / 2];
}

// Each row again, every run of it started the same way after V-Blank-OUT (the display on), BT_STARTS starts with the
// same delays as the spaced rows' median.
static void
_spread_run(void)
{
	for (uint32_t r = 0; r < SPREAD_ROWS; r++) {
		const uint8_t kernel = _cases[_spread_cases[r]].kernel;
		const uint8_t area = _cases[_spread_cases[r]].area;
		uint32_t n[BT_STARTS];
		uint32_t n2[BT_STARTS];

		for (uint32_t s = 0; s < BT_STARTS; s++) {
			uint32_t ticks[2];

			for (uint32_t i = 0; i < 2; i++) {
				vdp2_tvmd_vblank_in_next_wait(1);
				vdp2_tvmd_vblank_out_wait();
				for (volatile uint32_t d = 0; d < s * 7; d++) {
				}
				ticks[i] = _timed(kernel, _area_addr(area), (i + 1) * BT_ITERATIONS, _area_value(area));
			}
			_sorted_add(n, n2, s, ticks[0], ticks[1]);
		}

		const uint32_t at[3] = { 0, BT_STARTS / 2, BT_STARTS - 1 };

		for (uint32_t i = 0; i < 3; i++) {
			_spread[r][i][0] = n[at[i]];
			_spread[r][i][1] = n2[at[i]];
		}
	}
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
		bt_kernel_nops(BT_DUAL_SETTLE_ITERATIONS, NULL, 0);
		_measure_pair(_mail.kernel, _mail.area, _mail.ticks);
		break;
	case BT_COMMAND_AGGRESSOR:
		_mail.started = true;
		_mail.span = _timed(_mail.kernel, _area_addr(_mail.area), _mail.iterations,
		    _area_value(_mail.area));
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
		bt_kernel_nops(BT_DUAL_SETTLE_ITERATIONS, NULL, 0);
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
		_dual_span[d] = _timed(p->akernel, _area_addr(p->aarea), BT_DUAL_AGGRESSOR_ITERATIONS,
		    _area_value(p->aarea));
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

// ---------- The NOPs in low work RAM ----------

static void _screen_show(void);

static void
_copy_nops(void)
{
	// The kernel is position independent (DT, NOPs, BF/S, RTS): copied whole, its branch stays its own.
	const volatile uint16_t *source = (const volatile uint16_t *)bt_kernel_nops;
	volatile uint16_t *dest = (volatile uint16_t *)BT_ADDR_LWRAM_CODE;

	for (uint32_t i = 0; i < BT_LWRAM_CODE_BYTES / 2; i++) {
		dest[i] = source[i];
	}

	_kernels[BT_K_NOPS_COPY] = (kernel_t)BT_ADDR_LWRAM_CODE;
}

// ---------- SCU DMA ----------

#define BTD_BYTES_MAX		1024
#define X(l, src, dst)		{ l, src, dst },
static const struct { uint8_t level, source, dest; } _dma_cases[BTD_ROWS] = {
	BTD_CASES(X)
};
#undef X

static const uint32_t _dma_sizes[BTD_SIZES] = { 4, 16, 64, 1024 };
static const char * const _dma_names[] = { "HW", "A", "SN", "V1", "V2" };

static uint32_t _dma_source[BTD_BYTES_MAX / 4] __aligned(16);
static uint32_t _dma_target[BTD_BYTES_MAX / 4] __aligned(16);
static uint32_t _dma_table[BTD_ENTRIES * 3] __aligned(256);
static volatile uint32_t _dma_flag __aligned(16);

struct bt_dma_figure {
	uint16_t ticks_min, ticks_max;	// the loop on its cache
	uint16_t bus_ticks;		// the loop reading through the cache-through partition
	uint32_t bus_rounds;
};
static struct bt_dma_figure _dma[BTD_ALL_ROWS][BTD_SIZES];
static uint32_t _dma_free_ticks[2];	// BTD_FREE_ROUNDS with no DMA: cached, cache-through
static uint32_t _dma_free_rounds[2];
static uint32_t _dma_bad;		// cases that gave up or left the wrong bytes

// Our own handler on the three end vectors, in place of libjanus's, which calls back only for a transfer it started.
static void
_dma_end(void)
{
	_dma_flag = 1;
}

static uint32_t
_dma_dest_address(uint8_t dest)
{
	switch (dest) {
	case BTD_SND:
		return BT_ADDR_SOUND_RAM;
	case BTD_V1:
		return BT_ADDR_VDP1_VRAM;
	case BTD_V2:
		return BT_ADDR_VDP2_VRAM;
	default:
		return CPU_CACHE_THROUGH | (uintptr_t)_dma_target;
	}
}

// One start, timed: the rounds and, through ticks, the FRT's ticks from before the D_EN write to the loop's end.
static uint32_t
_dma_timed(uint8_t level, bool through, uint32_t den, uint32_t limit, uint32_t *ticks)
{
	volatile uint32_t * const regs = (volatile uint32_t *)(0x25FE0000UL + 0x20UL * level);
	volatile uint32_t *flag = &_dma_flag;
	cpu_perf_t perf;

	if (through) {
		flag = (volatile uint32_t *)(CPU_CACHE_THROUGH | (uintptr_t)flag);
	}

	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint32_t scu_mask = scu_ic_mask_get();
	const uint32_t end_bit = (level == 0) ? SCU_IC_MASK_LEVEL_0_DMA_END :
	    (level == 1) ? SCU_IC_MASK_LEVEL_1_DMA_END : SCU_IC_MASK_LEVEL_2_DMA_END;

	_dma_flag = 0;
	// The flag's line in the cache before the start, so the cached loop's first read takes no bus.
	(void)_dma_flag;
	scu_ic_mask_set(SCU_IC_MASK_ALL & ~end_bit);
	cpu_intc_mask_set(4);
	cpu_frt_count_set(0);

	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	const uint32_t rounds = bt_dma_run(flag, &regs[4], den, limit);
	cpu_perf_stop(&perf);

	regs[4] = 0;
	cpu_intc_mask_set(cpu_mask);
	scu_ic_mask_set(scu_mask);
	*ticks = cpu_perf_ticks_get(&perf);

	return rounds;
}

// Sets the level's registers for a row and a size (SCU User's Manual 3.2: read, write, count or table, add, mode).
static void
_dma_setup(uint8_t level, uint8_t source, uint8_t dest, uint32_t bytes, bool indirect)
{
	volatile uint32_t * const regs = (volatile uint32_t *)(0x25FE0000UL + 0x20UL * level);
	const uint32_t from = ((source == BTD_A) ? BTD_A_SOURCE : (uint32_t)_dma_source) & 0x07FFFFFFUL;
	const uint32_t to = _dma_dest_address(dest) & 0x07FFFFFFUL;

	regs[4] = 0;
	// Read add 4; write add 2 to the B-bus and 4 to work RAM-H.
	regs[3] = (dest == BTD_HW) ? 0x102 : 0x101;

	if (indirect) {
		const uint32_t part = bytes / BTD_ENTRIES;
		volatile uint32_t * const table = (volatile uint32_t *)(CPU_CACHE_THROUGH | (uintptr_t)_dma_table);

		for (uint32_t e = 0; e < BTD_ENTRIES; e++) {
			table[3 * e] = part;
			table[3 * e + 1] = to + e * part;
			table[3 * e + 2] = (from + e * part) | ((e == BTD_ENTRIES - 1) ? 0x80000000UL : 0);
		}
		regs[1] = (uint32_t)_dma_table & 0x07FFFFFFUL;
		regs[5] = 0x01000007;
	} else {
		regs[0] = from;
		regs[1] = to;
		regs[2] = bytes;
		regs[5] = 0x00000007;
	}
}

static void
_dma_case(uint32_t row, uint8_t level, uint8_t source, uint8_t dest, bool indirect)
{
	for (uint32_t s = 0; s < BTD_SIZES; s++) {
		struct bt_dma_figure * const f = &_dma[row][s];
		const uint32_t bytes = _dma_sizes[s];
		uint32_t ticks;

		f->ticks_min = 0xFFFF;
		f->ticks_max = 0;

		for (uint32_t run = 0; run < BTD_RUNS; run++) {
			volatile uint32_t * const out = (volatile uint32_t *)(uintptr_t)_dma_dest_address(dest);

			out[bytes / 4 - 1] = 0;
			_dma_setup(level, source, dest, bytes, indirect);
			const uint32_t rounds = _dma_timed(level, false, 0x101, BTD_LIMIT, &ticks);

			// The control that it moved: a work RAM-H source is known, so the last long word must be there.
			if (rounds >= BTD_LIMIT || (source == BTD_HW && out[bytes / 4 - 1] != _dma_source[bytes / 4 - 1])) {
				_dma_bad++;
			}
			if (ticks < f->ticks_min) {
				f->ticks_min = ticks;
			}
			if (ticks > f->ticks_max) {
				f->ticks_max = ticks;
			}
		}

		_dma_setup(level, source, dest, bytes, indirect);
		f->bus_rounds = _dma_timed(level, true, 0x101, BTD_LIMIT, &ticks);
		f->bus_ticks = ticks;
	}
}

static void
_dma_run_all(void)
{
	volatile uint32_t * const source = (volatile uint32_t *)(CPU_CACHE_THROUGH | (uintptr_t)_dma_source);

	for (uint32_t i = 0; i < BTD_BYTES_MAX / 4; i++) {
		source[i] = 0x5A000000UL | i;
	}

	static const scu_ic_interrupt_t vectors[3] = {
		SCU_IC_INTERRUPT_LEVEL_0_DMA_END, SCU_IC_INTERRUPT_LEVEL_1_DMA_END, SCU_IC_INTERRUPT_LEVEL_2_DMA_END
	};
	scu_ic_ihr_t kept[3];

	for (uint32_t level = 0; level < 3; level++) {
		scu_dma_level_wait(level);
		kept[level] = scu_ic_ihr_get(vectors[level]);
		scu_ic_ihr_set(vectors[level], _dma_end);
	}

	// The free rate, and the control of no start: D_EN written 0 must end at the limit.
	for (uint32_t through = 0; through < 2; through++) {
		_dma_setup(0, BTD_HW, BTD_V2, 4, false);
		_dma_free_rounds[through] = _dma_timed(0, through != 0, 0, BTD_FREE_ROUNDS, &_dma_free_ticks[through]);
	}

	for (uint32_t row = 0; row < BTD_ROWS; row++) {
		_dma_case(row, _dma_cases[row].level, _dma_cases[row].source, _dma_cases[row].dest, false);
	}
	// The indirect rows: level 0, the first BTD_INDIRECT_ROWS pairs.
	for (uint32_t row = 0; row < BTD_INDIRECT_ROWS; row++) {
		_dma_case(BTD_ROWS + row, 0, _dma_cases[row].source, _dma_cases[row].dest, true);
	}

	for (uint32_t level = 0; level < 3; level++) {
		scu_ic_ihr_set(vectors[level], kept[level]);
	}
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
	for (uint32_t k = 0; k < BT_CASE_PURGE_WL_CT + 1; k++) {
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

	// 0.3.0's cases, display off again and after the older ones, so those run as they did on the console before.
	// The CD block's are last (the data port is read with no transfer set up), with a message in case it stops there.
	_display_wait(false);
	_copy_nops();
	for (uint32_t k = BT_CASE_PURGE_WL_CT + 1; k < BT_CASE_CDHIRQ_RW; k++) {
		if (_cases[k].area == BT_AREA_LWRAM_CACHE_OFF) {
			cpu_cache_disable();
			_measure_pair(_cases[k].kernel, _cases[k].area, _ticks[k]);
			cpu_cache_enable();
			cpu_cache_purge();
		} else {
			_measure_pair(_cases[k].kernel, _cases[k].area, _ticks[k]);
		}
	}

	_dma_run_all();

	_display_wait(true);
	_spread_run();
	dbgio_printf(AT(5, 1) "CD block registers and data port...");
	_screen_show();
	_display_wait(false);
	for (uint32_t k = BT_CASE_CDHIRQ_RW; k < BT_CASE_COUNT; k++) {
		_measure_pair(_cases[k].kernel, _cases[k].area, _ticks[k]);
	}
	_display_wait(true);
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

	for (uint32_t row = 0; row < BTD_ALL_ROWS; row++) {
		const uint32_t of = (row < BTD_ROWS) ? row : row - BTD_ROWS;

		for (uint32_t s = 0; s < BTD_SIZES; s++) {
			const struct bt_dma_figure * const f = &_dma[row][s];

			printf("bus_timing: dma %s L%u %s>%s %lu ticks %u %u bus %u rounds %lu\n",
			    (row < BTD_ROWS) ? "direct" : "indirect", (row < BTD_ROWS) ? _dma_cases[of].level : 0,
			    _dma_names[_dma_cases[of].source], _dma_names[_dma_cases[of].dest],
			    (unsigned long)_dma_sizes[s], f->ticks_min, f->ticks_max, f->bus_ticks,
			    (unsigned long)f->bus_rounds);
		}
	}
	printf("bus_timing: dma free %lu %lu rounds %lu %lu bad %lu\n", (unsigned long)_dma_free_ticks[0],
	    (unsigned long)_dma_free_ticks[1], (unsigned long)_dma_free_rounds[0],
	    (unsigned long)_dma_free_rounds[1], (unsigned long)_dma_bad);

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
	for (uint32_t d = 0; d < BT_DUAL_FIRST; d++) {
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

// 0.3.0's cases, two to a line.
static void
_page_devices(void)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(2, 1) "cycles an access  (48 NOPs: _WL48)");

	for (uint32_t k = BT_CASE_PURGE_WL_CT + 1; k < BT_CASE_COUNT; k++) {
		const uint32_t i = k - (BT_CASE_PURGE_WL_CT + 1);

		dbgio_printf("\x1b[%lu;%luH%-12.12s", (unsigned long)(4 + i / 2), (unsigned long)(1 + 20 * (i % 2)),
		    _cases[k].name);
		_print_fig((int32_t)k);
	}

	// The controls: what the console gave before (cheviman/saturn-chevoz#117's run).
	dbgio_printf(AT(19, 1) "HW_WL48 about 2.00; 1 a round: median");
}

static void
_page_pairs(void)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(2, 1) "more pairs: the victim's cycles");

	int32_t row = 4;
	bool span_ok = true;
	for (uint32_t d = BT_DUAL_FIRST; d < BT_DUAL_COUNT; d++) {
		dbgio_printf(ROW_AT "%-26s", (unsigned long)row, _duals[d].name);
		_print_x100(_per_access_x100(_duals[d].vkernel, _dual_ticks[d][0], _dual_ticks[d][1]));
		row++;
		span_ok = span_ok && (_dual_span[d] >= _dual_ticks[d][0] + _dual_ticks[d][1]);
	}
	dbgio_printf(ROW_AT "%s", (unsigned long)(row + 1), span_ok ? "spans ok" : "span SHORT");
}

// DMA times: FRT ticks (8 cycles) from the start to the end interrupt, the fastest of three runs.
static void
_page_dma_time(uint32_t first, uint32_t count, const char *title)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(2, 1) "%s", title);
	dbgio_printf(AT(3, 1) "L src>dst      4B    16B    64B  1024B");

	uint32_t spread = 0;
	for (uint32_t row = 0; row < BTD_ALL_ROWS; row++) {
		for (uint32_t s = 0; s < BTD_SIZES; s++) {
			const uint32_t d = _dma[row][s].ticks_max - _dma[row][s].ticks_min;

			spread = (d > spread) ? d : spread;
		}
	}

	for (uint32_t i = 0; i < count; i++) {
		const uint32_t row = first + i;
		const uint32_t of = (row < BTD_ROWS) ? row : row - BTD_ROWS;

		dbgio_printf(ROW_AT "%u %2s>%-2s ", (unsigned long)(4 + i), (row < BTD_ROWS) ? _dma_cases[of].level : 0,
		    _dma_names[_dma_cases[of].source], _dma_names[_dma_cases[of].dest]);
		for (uint32_t s = 0; s < BTD_SIZES; s++) {
			dbgio_printf(" %6u", _dma[row][s].ticks_min);
		}
	}

	dbgio_printf(ROW_AT "3 runs: widest spread %lu ticks", (unsigned long)(5 + count), (unsigned long)spread);
	dbgio_printf(ROW_AT "bad (gave up or not copied): %lu", (unsigned long)(6 + count), (unsigned long)_dma_bad);
	dbgio_printf(ROW_AT "no start: %lu rounds (must be %u)", (unsigned long)(7 + count),
	    (unsigned long)_dma_free_rounds[0], BTD_FREE_ROUNDS);
}

// The loop that reads through the cache-through partition while the DMA runs: ticks and rounds. With no DMA it does
// BTD_FREE_ROUNDS in the free ticks, so a case's rounds say how much of its time the master was held.
static void
_page_dma_bus(uint32_t first, uint32_t count)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(2, 1) "master reading WRAM-H: ticks rounds");
	dbgio_printf(AT(3, 1) "L src>dst  64B t/rnd     1024B t/rnd");

	for (uint32_t i = 0; i < count; i++) {
		const uint32_t row = first + i;
		const uint32_t of = (row < BTD_ROWS) ? row : row - BTD_ROWS;

		dbgio_printf(ROW_AT "%u %2s>%-2s ", (unsigned long)(4 + i), (row < BTD_ROWS) ? _dma_cases[of].level : 0,
		    _dma_names[_dma_cases[of].source], _dma_names[_dma_cases[of].dest]);
		for (uint32_t s = 2; s < BTD_SIZES; s++) {
			dbgio_printf(" %5u/%-6lu", _dma[row][s].bus_ticks, (unsigned long)_dma[row][s].bus_rounds);
		}
	}

	dbgio_printf(ROW_AT "no DMA: %lu ticks %lu rounds", (unsigned long)(5 + count),
	    (unsigned long)_dma_free_ticks[1], (unsigned long)_dma_free_rounds[1]);
}

static void
_page_spread(void)
{
	static const char * const names[SPREAD_ROWS] = {
		"HW_WLS", "LW_WLS", "SND_WLS", "ON_WL", "B1_RL", "ON_RL", "B1_WL"
	};

	dbgio_printf(CLEAR AT(1, 1) VERSION);
	dbgio_printf(AT(2, 1) "start spread, cycles an access");
	dbgio_printf(AT(4, 1) "row        0.2.1  least median   most");

	for (uint32_t r = 0; r < SPREAD_ROWS; r++) {
		const uint32_t k = _spread_cases[r];
		const uint8_t kernel = _cases[k].kernel;

		dbgio_printf(ROW_AT "%-8s", (unsigned long)(5 + r), names[r]);
		_print_x100(_per_access_x100(kernel, _first_start[k][0], _first_start[k][1]));
		for (uint32_t i = 0; i < 3; i++) {
			_print_x100(_per_access_x100(kernel, _spread[r][i][0], _spread[r][i][1]));
		}
	}

	dbgio_printf(AT(14, 1) "0.2.1: one start, in the disc's order");
	dbgio_printf(AT(15, 1) "others: %u starts after V-Blank-OUT", BT_STARTS);
}

static void
_print_spread(void)
{
	for (uint32_t r = 0; r < SPREAD_ROWS; r++) {
		const uint32_t k = _spread_cases[r];
		const uint8_t kernel = _cases[k].kernel;

		printf("bus_timing: spread %s %ld %ld %ld %ld\n", _cases[k].name,
		    (long)_per_access_x100(kernel, _first_start[k][0], _first_start[k][1]),
		    (long)_per_access_x100(kernel, _spread[r][0][0], _spread[r][0][1]),
		    (long)_per_access_x100(kernel, _spread[r][1][0], _spread[r][1][1]),
		    (long)_per_access_x100(kernel, _spread[r][2][0], _spread[r][2][1]));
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
	_print_spread();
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
		case 3:
			_page_devices();
			break;
		case 4:
			_page_pairs();
			break;
		case 5:
			_page_dma_time(0, 14, "DMA ticks, levels 0 and 1");
			break;
		case 6:
			_page_dma_time(14, 14, "DMA ticks, level 2 / 0 indirect x4");
			break;
		case 7:
			_page_dma_bus(0, 14);
			break;
		case 8:
			_page_dma_bus(14, 14);
			break;
		case 9:
			_page_spread();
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
