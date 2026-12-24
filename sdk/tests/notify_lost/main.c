/**
 *    Name:         main.c
 *    Description:  A notification between the two SH-2 that is lost (#992). A notification is the other CPU's FTCSR ICF
 *                  and nothing else: here one is lost on each side by hand, while the job system waits for it, and the
 *                  job must be done all the same. Then notifications are put between a read of FTCSR and its write
 *                  back, as the FRT's handlers do (cpu_frt.c), and the ones the write loses are counted: by the
 *                  SH7604 hardware manual (11.2.5, p. 301) a 0 clears a flag only after it was read as 1, so none.
 *    Version:      0.1.0
 *    Created:      24-12-2026
 *    Modified:     24-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The lines, on the screen for a console and on the master's SCI for sdk/tests/notify_lost.py, numbers decimal:
 *      "master <rescued> <done>"  the slave's notification of a job done, cleared by the master's compare handler;
 *      "slave <rescued> <done>"   the master's notification of a job handed, cleared by the slave's compare handler.
 *                                 rescued: the wait was still going RESCUE_FIELDS later and the disc ended it
 *                                 by notifying again; done: the job had run at the end
 *      "clear <kept> <of>"        the control of the probes: a flag read as 1 and written 0, still 1 after it
 *      "window <lost> <of>"       a notification between the read (flag 0) and the write of 0, the master to itself
 *      "again <lost> <of>"        a second notification with the flag at 1 and read, before the write of 0:
 *                                 //? the manual doesn't say; the console's answer is this line
 *      "sweep <lost> <before> <inside> <after>"  the slave's notifications, one cycle or so later each time, across
 *                                 the master's read and write: where each fell, and those lost
 *      "done"
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#ifdef NOTIFY_LOST_OLD
#define VERSION		"notify_lost old 0.1.0 (#992)"
#else
#define VERSION		"notify_lost 0.1.0 (#992)"
#endif

// FTCSR's ICF, the input capture flag (SH7604 hardware manual, 11.2.5, p. 301).
#define FTCSR_ICF	0x80U
// The flags the compare match handler of cpu_frt.c writes 0 to: the write under test is its own.
#define FTCSR_OCF	0x0CU

// How long the compare that starts a handler is set ahead, in FRT ticks of 8 cycles: past the job's end and the
// other CPU's way back to its wait, some hundreds of cycles.
#define ARM_TICKS	1000U
// The fields a wait has before the disc ends it: a job here takes well under one.
#define RESCUE_FIELDS	10U
// Turns of a handler's wait for the notification it is to clear, so that a mistake here stops nothing.
#define FLAG_TURNS	2000000UL

#define TRIALS		1000U
// The sweep: the slave's notification SWEEP_STEPS delays long, SWEEP_REPS times each. The master's read and its write
// are WINDOW_TURNS turns of a loop apart, and the steps go from before the read to past the write.
#define SWEEP_STEPS	256U
#define SWEEP_REPS	8U
#define WINDOW_TURNS	24U

static volatile cpu_ioregs_t * const _ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

// Fields since the wait under test began, and whether the disc had to end it.
static volatile uint32_t _fields;
static volatile bool _waiting;
static volatile bool _rescued;
static void (*volatile _rescue)(void);

// What the two CPUs tell each other.
static volatile uint32_t _in_handler __uncached;
static volatile uint32_t _job_ran __uncached;
static volatile uint32_t _sweep_go __uncached;
static volatile uint32_t _sweep_sent __uncached;

static void
_vblank_in(void *work __unused)
{
	if (!_waiting) {
		return;
	}

	_fields++;

	if (_fields == RESCUE_FIELDS) {
		_rescued = true;
		_rescue();
	}
}

static void
_master_rescue(void)
{
	cpu_dual_master_notify();
}

static void
_slave_rescue(void)
{
	cpu_dual_slave_notify();
}

static void
_wait_begin(void (*rescue)(void))
{
	_rescue = rescue;
	_rescued = false;
	_fields = 0;
	_waiting = true;
}

static void
_print(const char *line)
{
	printf("%s", line);
	dbgio_puts(line);
	dbgio_flush();
}

// This CPU's flag, cleared by hand as soon as the other CPU has set it. Runs from the compare match interrupt, over
// the wait that should have seen it. The match comes again every 65536 ticks, until the case that
// armed it is done: only the first one does it.
static void
_flag_lose(void)
{
	if (_in_handler != 0) {
		return;
	}
	_in_handler = 1;

	for (uint32_t turns = 0; turns < FLAG_TURNS; turns++) {
		if ((_ioregs->ftcsr & FTCSR_ICF) != 0) {
			_ioregs->ftcsr &= ~FTCSR_ICF;
			break;
		}
	}

	_in_handler = 2;
}

static void
_flag_lose_arm(void)
{
	cpu_frt_oca_set((uint16_t)(cpu_frt_count_get() + ARM_TICKS), _flag_lose);
}

// Lasts until the master is in its handler, so that this job's notification is the one it clears.
static void
_job_master_side(void *arg __unused)
{
	while (_in_handler == 0) {
	}

	_job_ran = 1;
}

static void
_job_slave_arm(void *arg __unused)
{
	_flag_lose_arm();
}

static void
_job_slave_disarm(void *arg __unused)
{
	cpu_frt_oca_clear();
}

static void
_job_slave_side(void *arg __unused)
{
	_job_ran = 1;
}

static cpu_job_id_t
_slave_post(cpu_job_run_t run)
{
	const cpu_job_t job = { .run = run, .where = CPU_JOB_SLAVE };

	return cpu_jobs_post(&job);
}

static void
_lost_print(const char *name)
{
	char line[64];

	_waiting = false;
	snprintf(line, sizeof(line), "%s %u %lu\n", name, _rescued ? 1U : 0U, (unsigned long)_job_ran);
	_print(line);
}

// The slave's "a job is done", lost.
static void
_master_case(void)
{
	_in_handler = 0;
	_job_ran = 0;
	_wait_begin(_master_rescue);

	_flag_lose_arm();
	const cpu_job_id_t id = _slave_post(_job_master_side);

	cpu_jobs_job_wait(id);
	cpu_frt_oca_clear();

	_lost_print("master");
}

// The master's "a job is handed", lost.
static void
_slave_case(void)
{
	_in_handler = 0;
	_job_ran = 0;

	cpu_jobs_job_wait(_slave_post(_job_slave_arm));

	while (_in_handler == 0) {
	}

	_wait_begin(_slave_rescue);
	cpu_jobs_job_wait(_slave_post(_job_slave_side));

	_lost_print("slave");

	cpu_jobs_job_wait(_slave_post(_job_slave_disarm));
}

static void
_flag_clear(void)
{
	while ((_ioregs->ftcsr & FTCSR_ICF) != 0) {
		_ioregs->ftcsr &= ~FTCSR_ICF;
	}
}

// The master notifies itself: SINIT is an address, whichever CPU writes it. A trial in which its own notification
// never came counts as lost in none of the lines, as _clear_case says it came in every one.
static uint32_t
_probe(bool set_before, bool set_between)
{
	uint32_t count = 0;

	for (uint32_t i = 0; i < TRIALS; i++) {
		const uint8_t mask = cpu_intc_mask_get();

		cpu_intc_mask_set(15);
		_flag_clear();

		if (set_before) {
			cpu_dual_master_notify();
			while ((_ioregs->ftcsr & FTCSR_ICF) == 0) {
			}
		}

		const uint8_t bits = _ioregs->ftcsr;

		if (set_between) {
			cpu_dual_master_notify();
			// Any on-chip access after it, so that the notification is in before the write
			(void)_ioregs->tier;
			(void)_ioregs->tier;
		}

		_ioregs->ftcsr = bits & ~(FTCSR_ICF | FTCSR_OCF);

		count += ((_ioregs->ftcsr & FTCSR_ICF) != 0) ? 1 : 0;

		_flag_clear();
		cpu_intc_mask_set(mask);
	}

	return count;
}

static void
_job_sweep(void *arg __unused)
{
	for (uint32_t i = 1; i <= SWEEP_STEPS * SWEEP_REPS; i++) {
		while (_sweep_go != i) {
		}

		// One more instruction each step: whole turns of the loop, and the rest in single instructions
		const uint32_t step = (i - 1) / SWEEP_REPS;

		for (uint32_t turns = step >> 2; turns != 0; turns--) {
			cpu_instr_nop();
		}

		switch (step & 3) {
			case 3:
				cpu_instr_nop();
				__fallthrough;
			case 2:
				cpu_instr_nop();
				__fallthrough;
			case 1:
				cpu_instr_nop();
				__fallthrough;
			default:
				break;
		}

		cpu_dual_master_notify();
		_sweep_sent = i;
	}
}

static void
_sweep_case(void)
{
	uint32_t lost = 0;
	uint32_t before = 0;
	uint32_t inside = 0;
	uint32_t after = 0;

	_sweep_go = 0;
	_sweep_sent = 0;

	const cpu_job_id_t id = _slave_post(_job_sweep);

	for (uint32_t i = 1; i <= SWEEP_STEPS * SWEEP_REPS; i++) {
		const uint8_t mask = cpu_intc_mask_get();

		cpu_intc_mask_set(15);
		_flag_clear();

		_sweep_go = i;

		for (uint32_t turns = WINDOW_TURNS; turns != 0; turns--) {
			cpu_instr_nop();
		}

		const uint8_t bits = _ioregs->ftcsr;

		for (uint32_t turns = WINDOW_TURNS; turns != 0; turns--) {
			cpu_instr_nop();
		}

		// _frt_oci_handler's write back: ICF goes as it was read
		_ioregs->ftcsr = bits & ~FTCSR_OCF;

		const uint8_t at_once = _ioregs->ftcsr;

		while (_sweep_sent != i) {
		}

		(void)_ioregs->tier;
		(void)_ioregs->tier;

		if ((_ioregs->ftcsr & FTCSR_ICF) == 0) {
			lost++;
		} else if ((bits & FTCSR_ICF) != 0) {
			before++;
		} else if ((at_once & FTCSR_ICF) != 0) {
			inside++;
		} else {
			after++;
		}

		cpu_intc_mask_set(mask);
	}

	cpu_jobs_job_wait(id);

	char line[64];

	snprintf(line, sizeof(line), "sweep %lu %lu %lu %lu\n", (unsigned long)lost, (unsigned long)before,
	    (unsigned long)inside, (unsigned long)after);
	_print(line);
}

int
main(void)
{
	char line[64];

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	vdp2_tvmd_display_set();
	vdp2_sync();
	vdp2_sync_wait();

	_print(VERSION "\n");

	vdp_sync_vblank_in_set(_vblank_in, NULL);
	cpu_jobs_init();

	_master_case();
	_slave_case();

	snprintf(line, sizeof(line), "clear %lu %u\n", (unsigned long)_probe(true, false), TRIALS);
	_print(line);
	snprintf(line, sizeof(line), "window %lu %u\n", (unsigned long)(TRIALS - _probe(false, true)), TRIALS);
	_print(line);
	snprintf(line, sizeof(line), "again %lu %u\n", (unsigned long)(TRIALS - _probe(true, true)), TRIALS);
	_print(line);

	_sweep_case();

	_print("done\n");

	while (true) {
		vdp2_sync();
		vdp2_sync_wait();
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 3, 7));
}
