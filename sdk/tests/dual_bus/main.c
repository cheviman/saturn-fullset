/**
 *    Name:         main.c
 *    Description:  The dual bus disc (cheviman/saturn-chevoz#307, #127; dual_bus_test.h has the questions): both SH-2
 *                  on the C-bus, timed by their FRTs as bus_timing times them (#117), shown on three pages for a
 *                  console and left in VDP2 VRAM for sdk/tests/dual_bus.py.
 *    Version:      0.1.0
 *    Created:      27-12-2026
 *    Modified:     27-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "dual_bus_test.h"

#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define ROW_AT			"\x1b[%lu;1H"
#define CLEAR			"\x1b[2J"
#define VERSION			"dual_bus 0.1.0"

// 480 fields is 8 s at 60 Hz, long enough to photograph a page.
#define PAGE_FIELDS		480
#define PAGES			3

#define FRT_CYCLES_PER_TICK	8
// Only the FRT's overflow is let in, as bus_timing does (BT_MASK).
#define DB_MASK			14

// The last word of a 128 KB VDP2 VRAM bank: the back color's plane base.
#define DB_BACK_COLOR_OFF	(128 * 1024 - 2)

// Spins of a volatile count between two job starts: the slave is back in its wait long before.
#define DB_JOB_REST		500
// FTCSR's input capture flag (SH7604 manual 11.2.3), as cpu_dual.c has it.
#define FTCSR_ICF		0x80

typedef void (*kernel_t)(uint32_t, volatile void *, uint32_t);

// bus_timing's kernels (../bus_timing/loops.sx).
void bt_kernel_nops(uint32_t iterations, volatile void *addr, uint32_t value);
void bt_kernel_read_l(uint32_t iterations, volatile void *addr, uint32_t value);
void bt_kernel_write_l(uint32_t iterations, volatile void *addr, uint32_t value);
void bt_kernel_write_l_spaced(uint32_t iterations, volatile void *addr, uint32_t value);
// kernels.sx.
void db_kernel_read_s1(uint32_t iterations, volatile void *addr, uint32_t value);
void db_kernel_read_s2(uint32_t iterations, volatile void *addr, uint32_t value);
void db_kernel_read_s4(uint32_t iterations, volatile void *addr, uint32_t value);
void db_kernel_read_s8(uint32_t iterations, volatile void *addr, uint32_t value);
void db_kernel_fill(uint32_t iterations, volatile void *addr, uint32_t value);
#define X(name, n, off)		void db_loop_##name(uint32_t iterations, volatile void *addr, uint32_t value);
DB_LOOPS(X)
#undef X

// k = 0 is bus_timing's kernel.
#define db_kernel_read_s0	bt_kernel_read_l
#define X(k)			{ db_kernel_read_s##k, k },
static const struct { kernel_t kernel; uint8_t nops; } _spacings[DB_SPACING_COUNT] = {
	DB_SPACINGS(X)
};
#undef X

#define X(name, n, off)		{ n, off, db_loop_##name },
static const struct { uint8_t nops, offset; kernel_t kernel; } _loops[DB_LOOP_COUNT] = {
	DB_LOOPS(X)
};
#undef X

// What a CPU runs: the kernel, its address and its third argument.
struct side {
	kernel_t kernel;
	volatile void *addr;
	uint32_t value;
};

static uint32_t _buffer[BT_K_ACCESSES * 4] __aligned(16);

#define COMMAND_VICTIM		0
#define COMMAND_AGGRESSOR	1
#define COMMAND_SPIN		2

// The mailbox is in the cache-through partition so both CPUs see each other's writes.
static volatile struct {
	uint32_t command;
	struct side side;
	uint32_t ticks[2];
	uint32_t span;
	bool started;
	bool done;
	// A job's start: the slave's time and its answer.
	uint16_t start;
	bool seen;
} _mail __uncached;

static volatile bool _master_running __uncached;

static int32_t _space[DB_SPACING_COUNT][DB_SPACE_COLUMNS];
static int32_t _loop[DB_LOOP_COUNT][DB_LOOP_COLUMNS];
static int32_t _both[DB_BOTH_COUNT][DB_BOTH_COLUMNS];
static int32_t _job[DB_JOB_COUNT][DB_JOB_COLUMNS];
static uint32_t _short_pairs;

// ---------- Timing ----------

// One timed run, bus_timing's _timed: FRC from 0, the FRT at phi/8, the master's SCU interrupts masked.
static uint32_t
_timed(const struct side *side, uint32_t iterations)
{
	const uint8_t cpu_mask = cpu_intc_mask_get();
	uint8_t scu_mask = 0;
	const bool master = (cpu_dual_executor_get() == CPU_MASTER);

	if (master) {
		scu_mask = scu_ic_mask_get();
		scu_ic_mask_set(SCU_IC_MASK_ALL);
	}
	cpu_intc_mask_set(DB_MASK);
	cpu_frt_count_set(0);

	cpu_perf_t perf;
	cpu_perf_clear(&perf);
	cpu_perf_start(&perf);
	side->kernel(iterations, side->addr, side->value);
	cpu_perf_stop(&perf);

	cpu_intc_mask_set(cpu_mask);
	if (master) {
		scu_ic_mask_set(scu_mask);
	}

	return cpu_perf_ticks_get(&perf);
}

// Cycles an iteration times 100, from the ticks of N and of 2N iterations (bus_timing_test.h).
static int32_t
_iteration_x100(uint32_t n, uint32_t n2)
{
	return (int32_t)(((int64_t)n2 - n) * FRT_CYCLES_PER_TICK * 100 / BT_ITERATIONS);
}

// An access's cycles from an iteration's, by the frame's states and the NOPs after each read.
static int32_t
_access_x100(int32_t iteration, uint32_t nops)
{
	return (iteration - (int32_t)(BT_FRAME_STATES + nops * BT_K_ACCESSES) * 100) / BT_K_ACCESSES;
}

// ---------- The slave ----------

static void
_slave_entry(void)
{
	static bool _first = true;

	if (_first) {
		cpu_perf_init();
		_first = false;
	}

	const struct side side = { _mail.side.kernel, _mail.side.addr, _mail.side.value };

	switch (_mail.command) {
	case COMMAND_VICTIM:
		while (!_master_running) {
		}
		// The master sets the flag before its _timed has masked and started: wait until its kernel is running.
		bt_kernel_nops(BT_DUAL_SETTLE_ITERATIONS, NULL, 0);
		_mail.ticks[0] = _timed(&side, BT_ITERATIONS);
		_mail.ticks[1] = _timed(&side, 2 * BT_ITERATIONS);
		break;
	case COMMAND_AGGRESSOR:
		_mail.started = true;
		_mail.span = _timed(&side, BT_DUAL_AGGRESSOR_ITERATIONS);
		break;
	case COMMAND_SPIN: {
		volatile cpu_ioregs_t * const regs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

		regs->ftcsr &= ~FTCSR_ICF;
		_mail.started = true;
		while ((regs->ftcsr & FTCSR_ICF) == 0) {
		}
		const uint16_t now = cpu_frt_count_get();

		_mail.start = now - cpu_frt_input_capture_get();
		_mail.seen = true;
		regs->ftcsr &= ~FTCSR_ICF;
		break;
	}
	}

	_mail.done = true;
}

static void
_slave_run(uint32_t command, const struct side *side)
{
	_mail.command = command;
	_mail.side.kernel = side->kernel;
	_mail.side.addr = side->addr;
	_mail.side.value = side->value;
	_mail.done = false;
	_mail.started = false;
	_mail.seen = false;
	cpu_dual_slave_notify();
}

// ---------- The pairs ----------

static void
_span_check(uint32_t span, uint32_t n, uint32_t n2)
{
	if (span < n + n2) {
		_short_pairs++;
	}
}

// The master alone: the slave waits for a notification, polling its own FRT, off the bus.
static int32_t
_master_alone(const struct side *master)
{
	const uint32_t n = _timed(master, BT_ITERATIONS);
	const uint32_t n2 = _timed(master, 2 * BT_ITERATIONS);

	return _iteration_x100(n, n2);
}

// The master measures while the slave runs its kernel over the whole of it.
static int32_t
_master_victim(const struct side *master, const struct side *slave)
{
	_slave_run(COMMAND_AGGRESSOR, slave);
	while (!_mail.started) {
	}
	bt_kernel_nops(BT_DUAL_SETTLE_ITERATIONS, NULL, 0);
	const uint32_t n = _timed(master, BT_ITERATIONS);
	const uint32_t n2 = _timed(master, 2 * BT_ITERATIONS);

	while (!_mail.done) {
	}
	_span_check(_mail.span, n, n2);

	return _iteration_x100(n, n2);
}

// The slave measures while the master runs its kernel.
static int32_t
_slave_victim(const struct side *slave, const struct side *master)
{
	_master_running = false;
	_slave_run(COMMAND_VICTIM, slave);
	_master_running = true;
	const uint32_t span = _timed(master, BT_DUAL_AGGRESSOR_ITERATIONS);

	while (!_mail.done) {
	}
	_master_running = false;
	_span_check(span, _mail.ticks[0], _mail.ticks[1]);

	return _iteration_x100(_mail.ticks[0], _mail.ticks[1]);
}

// The slave alone: the master runs NOPs from its cache meanwhile, as in bus_timing's S_HWRAM_RL, so no wait of its
// own for the slave's flag is on the bus.
static int32_t
_slave_alone(const struct side *slave)
{
	const struct side nops = { bt_kernel_nops, NULL, 0 };

	return _slave_victim(slave, &nops);
}

static void
_run_spacings(const struct side *read0)
{
	for (uint32_t i = 0; i < DB_SPACING_COUNT; i++) {
		const struct side spaced = { _spacings[i].kernel, read0->addr, 0 };
		const uint32_t k = _spacings[i].nops;
		int32_t * const out = _space[i];

		out[DB_C_M] = _access_x100(_master_alone(&spaced), k);
		out[DB_C_S] = _access_x100(_slave_alone(&spaced), k);
		out[DB_C_M_SK] = _access_x100(_master_victim(read0, &spaced), 0);
		out[DB_C_SK_M] = _access_x100(_slave_victim(&spaced, read0), k);
		out[DB_C_S_MK] = _access_x100(_slave_victim(read0, &spaced), 0);
		out[DB_C_MK_S] = _access_x100(_master_victim(&spaced, read0), k);
	}
}

static void
_run_loops(const struct side *read0)
{
	for (uint32_t i = 0; i < DB_LOOP_COUNT; i++) {
		const struct side loop = { _loops[i].kernel, NULL, 0 };
		int32_t * const out = _loop[i];

		out[DB_L_M] = _master_alone(&loop);
		out[DB_L_S] = _slave_alone(&loop);
		out[DB_L_S_MR] = _slave_victim(&loop, read0);
		out[DB_L_MR_S] = _access_x100(_master_victim(read0, &loop), 0);
	}
}

static void
_run_both(const struct side *read0)
{
	const struct side master[DB_BOTH_COUNT] = {
		[DB_B_NOPS]    = { bt_kernel_nops, NULL, 0 },
		[DB_B_READ]    = *read0,
		[DB_B_WRITE]   = { bt_kernel_write_l, read0->addr, 0 },
		[DB_B_WRITE_S] = { bt_kernel_write_l_spaced, read0->addr, 0 },
		[DB_B_FILL]    = { db_kernel_fill, (volatile void *)DB_SWEEP_MASTER, DB_WINDOW }
	};

	for (uint32_t i = 0; i < DB_BOTH_COUNT; i++) {
		struct side slave = master[i];
		int32_t * const out = _both[i];

		if (i == DB_B_FILL) {
			slave.addr = (volatile void *)DB_SWEEP_SLAVE;
		}
		out[0] = _master_alone(&master[i]);
		out[1] = _slave_alone(&slave);
		out[2] = _master_victim(&master[i], &slave);
		out[3] = _slave_victim(&slave, &master[i]);
	}
}

// ---------- A job's start ----------

// What the slave runs for the entry and job variants: its FRC first, against the capture of the notification.
static void __noinline
_probe(void)
{
	const uint16_t now = cpu_frt_count_get();

	_mail.start = now - cpu_frt_input_capture_get();
	_mail.seen = true;
}

static void
_probe_job(void *arg)
{
	(void)arg;
	_probe();
}

static void
_figures(uint16_t *runs, int32_t out[3])
{
	uint32_t sum = 0;

	for (uint32_t i = 0; i < DB_JOB_RUNS; i++) {
		const uint16_t value = runs[i];
		uint32_t at = i;

		sum += value;
		while ((at > 0) && (runs[at - 1] > value)) {
			runs[at] = runs[at - 1];
			at--;
		}
		runs[at] = value;
	}
	out[0] = (int32_t)runs[0] * 100;
	out[1] = (int32_t)runs[DB_JOB_RUNS / 2] * 100;
	out[2] = (int32_t)(sum * 100 / DB_JOB_RUNS);
}

static void
_run_job(uint32_t variant)
{
	static uint16_t start[DB_JOB_RUNS];
	static uint16_t seen[DB_JOB_RUNS];
	static const cpu_job_t job = {
		.run = _probe_job,
		.where = CPU_JOB_SLAVE
	};
	const struct side none = { bt_kernel_nops, NULL, 0 };

	const uint8_t cpu_mask = cpu_intc_mask_get();
	const uint8_t scu_mask = scu_ic_mask_get();

	for (uint32_t i = 0; i < DB_JOB_RUNS; i++) {
		if (variant == DB_J_SPIN) {
			_slave_run(COMMAND_SPIN, &none);
			while (!_mail.started) {
			}
		}
		for (volatile uint32_t rest = 0; rest < DB_JOB_REST; rest++) {
		}
		scu_ic_mask_set(SCU_IC_MASK_ALL);
		cpu_intc_mask_set(DB_MASK);
		_mail.seen = false;

		const uint16_t before = cpu_frt_count_get();

		if (variant == DB_J_JOB) {
			(void)cpu_jobs_post(&job);
		} else {
			cpu_dual_slave_notify();
		}
		while (!_mail.seen) {
		}
		seen[i] = cpu_frt_count_get() - before;
		start[i] = _mail.start;
		cpu_intc_mask_set(cpu_mask);
		scu_ic_mask_set(scu_mask);
		if (variant == DB_J_JOB) {
			cpu_jobs_wait();
		} else if (variant == DB_J_SPIN) {
			while (!_mail.done) {
			}
		}
	}

	_figures(start, &_job[variant][0]);
	_figures(seen, &_job[variant][3]);
}

// ---------- The run ----------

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

static void
_run(void)
{
	const struct side read0 = { bt_kernel_read_l, (volatile void *)(CPU_CACHE_THROUGH | (uintptr_t)_buffer), 0 };

	// Display off, as bus_timing's pairs run.
	_display_wait(false);
	cpu_dual_slave_set(_slave_entry);

	_run_spacings(&read0);
	_run_loops(&read0);
	_run_both(&read0);

	_run_job(DB_J_SPIN);
	cpu_dual_slave_set(_probe);
	_run_job(DB_J_ENTRY);
	// Last: the job system's entry and its look stay on the slave.
	cpu_jobs_init();
	_run_job(DB_J_JOB);

	_display_wait(true);
}

// ---------- The record ----------

static void
_record(void)
{
	volatile uint32_t *record = (volatile uint32_t *)VDP2_VRAM_ADDR(0, DB_RECORD_OFFSET);
	const int32_t *from[4] = { &_space[0][0], &_loop[0][0], &_both[0][0], &_job[0][0] };
	const uint32_t at[5] = { DB_W_SPACE, DB_W_LOOP, DB_W_BOTH, DB_W_JOB, DB_W_SHORT };

	for (uint32_t t = 0; t < 4; t++) {
		for (uint32_t i = 0; i < at[t + 1] - at[t]; i++) {
			record[at[t] + i] = (uint32_t)from[t][i];
		}
	}
	record[DB_W_SHORT] = _short_pairs;
	record[DB_W_DONE] = DB_DONE;
	printf("dual_bus: done, short pairs %lu\n", (unsigned long)_short_pairs);
}

// ---------- The pages ----------

// A figure in hundredths, right in width columns.
static void
_print_x100(int32_t v, int width)
{
	const long magnitude = (v < 0) ? -(long)v : (long)v;
	char text[16];

	snprintf(text, sizeof(text), "%s%ld.%02ld", (v < 0) ? "-" : "", magnitude / 100, magnitude % 100);
	dbgio_printf("%*s", width, text);
}

static void
_page_spacings(void)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION "  page 1: spaced reads");
	dbgio_printf(AT(3, 1) "cycles an access, k NOPs after a read");
	dbgio_printf(AT(4, 1) " k     M     S  M-Sk  Sk-M  S-Mk  Mk-S");

	for (uint32_t i = 0; i < DB_SPACING_COUNT; i++) {
		dbgio_printf(ROW_AT "%2u", (unsigned long)(6 + 2 * i), _spacings[i].nops);
		for (uint32_t c = 0; c < DB_SPACE_COLUMNS; c++) {
			_print_x100(_space[i][c], 6);
		}
	}

	dbgio_printf(AT(17, 1) "M, S: alone. A-B: A's figure while B");
	dbgio_printf(AT(18, 1) "runs. Sk/Mk: spaced k; M/S: k = 0.");
	dbgio_printf(AT(20, 1) "bus_timing at k = 0, console:");
	dbgio_printf(AT(21, 1) "M 8.30 S 11.51 M-S 16.61 S-M 17.31");
}

static void
_page_loops(void)
{
	dbgio_printf(CLEAR AT(1, 1) VERSION "  page 2: NOP loops");
	dbgio_printf(AT(3, 1) "cache-through; NOPs+offset in a line");
	dbgio_printf(AT(4, 1) "n+off        M       S    S-Mr    Mr-S");

	for (uint32_t i = 0; i < DB_LOOP_COUNT; i++) {
		dbgio_printf(ROW_AT "%u+%-4u", (unsigned long)(5 + i), _loops[i].nops, _loops[i].offset);
		for (uint32_t c = 0; c < DB_LOOP_COLUMNS; c++) {
			_print_x100(_loop[i][c], 8);
		}
	}

	dbgio_printf(AT(17, 1) "M S S-Mr: the loop's cycles a turn");
	dbgio_printf(AT(18, 1) "Mr-S: the reading master's an access");
	dbgio_printf(AT(20, 1) "bus_timing at 8+0, console:");
	dbgio_printf(AT(21, 1) "55.04  92.40  149.68  14.26");
}

static void
_page_both(void)
{
	static const char * const kernels[DB_BOTH_COUNT] = { "nops", "read", "write", "wr+15", "fill" };
	static const char * const jobs[DB_JOB_COUNT] = { "spin", "entry", "job" };

	dbgio_printf(CLEAR AT(1, 1) VERSION "  page 3: both, job");
	dbgio_printf(AT(3, 1) "same kernel: cycles a turn");
	dbgio_printf(AT(4, 1) "kern         M       S     M+S     S+M");

	for (uint32_t i = 0; i < DB_BOTH_COUNT; i++) {
		dbgio_printf(ROW_AT "%-6s", (unsigned long)(5 + i), kernels[i]);
		for (uint32_t c = 0; c < DB_BOTH_COLUMNS; c++) {
			_print_x100(_both[i][c], 8);
		}
	}

	dbgio_printf(AT(12, 1) "job start, FRT ticks (8 cycles)");
	dbgio_printf(AT(13, 1) "start: notify to slave's 1st instr.");
	dbgio_printf(AT(14, 1) "seen: notify to master sees answer");
	dbgio_printf(AT(16, 1) "start     least    median      mean");
	dbgio_printf(AT(21, 1) "seen      least    median      mean");
	for (uint32_t j = 0; j < DB_JOB_COUNT; j++) {
		for (uint32_t part = 0; part < 2; part++) {
			dbgio_printf(ROW_AT "%-6s", (unsigned long)(17 + part * 5 + j), jobs[j]);
			for (uint32_t c = 0; c < 3; c++) {
				_print_x100(_job[j][part * 3 + c], 10);
			}
		}
	}
	dbgio_printf(AT(25, 1) "short pairs: %lu (must be 0)", (unsigned long)_short_pairs);
}

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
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
	dbgio_printf(AT(3, 1) "measuring, under a minute...");
	_screen_show();

	_run();
	_record();

	// Show the pages forever, 8 s each.
	for (uint32_t page = 0; ; page = (page + 1) % PAGES) {
		switch (page) {
		case 0:
			_page_spacings();
			break;
		case 1:
			_page_loops();
			break;
		case 2:
			_page_both();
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
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, DB_BACK_COLOR_OFF), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
