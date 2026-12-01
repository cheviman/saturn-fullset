/**
 *    Name:         slave.c
 *    Description:  A failure on the slave SH-2 with the master in each state that could keep it from showing it
 *                  (#368): its interrupts masked, its own NMI handler, its own failure
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    Built once for each case (CMakeLists.txt). level.h says what the "frame N" marks are.
 */

#include <stdint.h>
#include <stdlib.h>

#include <janus.h>

#include <cpu/job.h>

#include "level.h"

#define CASE_MASKED	0	// outside a job, with the master in a loop of its own and its interrupts masked
#define CASE_OWN_NMI	1	// in a job the master waits for, in a program with its own NMI handler
#define CASE_OWN_NMI_OUT 2	// the control: as CASE_MASKED, in a program with its own NMI handler
#define CASE_BOTH	3	// the master fails while the slave's failure is on its way
#define CASE_MASTER	4	// the master fails, and the slave is well and busy in a job
#define CASE_STACK	5	// in a job, a stack overflow
#define CASE_ABORT	6	// in a job, abort()
#define CASE_CLOCK	8	// as CASE_MASKED, at 352 dots: the crash's 320 change the clock, whose end is an NMI
#define CASE_CLOCK_MASTER 9	// as CASE_MASTER, at 352 dots
#define CASE_LATE	10	// the slave's NMI comes late, once the master has taken a crash
#define CASE_NMI	7	// the control: an NMI with no failure goes to the handler the vector had

#ifndef SLAVE_CASE
#error "SLAVE_CASE is set by CMakeLists.txt: one of the cases above"
#endif

#if SLAVE_CASE == CASE_CLOCK
#undef SLAVE_CASE
#define SLAVE_CASE	CASE_MASKED
#define HORZ		VDP2_TVMD_HORZ_NORMAL_B
#elif SLAVE_CASE == CASE_CLOCK_MASTER
#undef SLAVE_CASE
#define SLAVE_CASE	CASE_MASTER
#define HORZ		VDP2_TVMD_HORZ_NORMAL_B
#else
#define HORZ		VDP2_TVMD_HORZ_NORMAL_A
#endif

// Deeper than the slave's stack, and the compiler sees an end (stack/main.c).
#define STACK_DEPTH		0x10000

static volatile uint32_t _address = MISALIGNED_ADDRESS;
static volatile uint32_t _zero;

#if (SLAVE_CASE == CASE_OWN_NMI) || (SLAVE_CASE == CASE_OWN_NMI_OUT)
static void __interrupt_handler
own_nmi(void)
{
}
#endif

#if SLAVE_CASE == CASE_NMI
static volatile uint32_t _nmis;

static void __interrupt_handler
first_nmi(void)
{
	_nmis = _nmis + 1;
}

// Before Janus's start puts its NMI entry in the vector.
void
user_early_init(void)
{
	cpu_intc_ihr_set(CPU_INTC_INTERRUPT_NMI, first_nmi);
}
#endif

#if (SLAVE_CASE != CASE_MASTER) && (SLAVE_CASE != CASE_NMI) && (SLAVE_CASE != CASE_LATE)
static uint32_t LEVEL
slave_fails(uint32_t value)
{
#if SLAVE_CASE == CASE_STACK
	volatile uint8_t frame[32];

	frame[value % 32] = (uint8_t)value;
	if (value < STACK_DEPTH) {
		value += slave_fails(value + 1) + frame[value % 32];
	}
#elif SLAVE_CASE == CASE_ABORT
	if (value != _zero) {
		abort();						// ABORT: frame 0
	}
#else
	value += *(volatile uint32_t *)_address;			// ADDRESS: frame 0
	value ^= _zero;
#endif
	return value;
}
#endif

#if SLAVE_CASE == CASE_LATE
#include "crash-asm.h"

// Janus's flags (kernel/crash/crash-internal.h).
extern volatile uint32_t __crash_slave_failed;
extern volatile uint32_t __crash_master_state;

// What a failed slave can do, at a time that doesn't depend on chance. It reads the master's state before it asks
// for the NMI, and the master may take the crash in between, a few cycles. Here the master has failed by itself,
// and this waits for its state, sets the flag and asks for the NMI. The NMI's entry finds what it would find then.
// The flag is down again long before the master's text ends and looks at it.
#define LATE_TURNS	10000

static void
slave_entry(void)
{
	while (__crash_master_state != CRASH_MASTER_TAKEN) {
	}

	__crash_slave_failed = 1;
	smpc_smc_nmireq_call();

	for (volatile uint32_t turn = 0; turn < LATE_TURNS; turn++) {
	}

	__crash_slave_failed = 0;
}
#elif (SLAVE_CASE == CASE_MASKED) || (SLAVE_CASE == CASE_OWN_NMI_OUT) || (SLAVE_CASE == CASE_BOTH)
static void
slave_entry(void)
{
	_zero = slave_fails(_zero + 1) & _zero;				// ADDRESS: frame 1
}
#else
static void __used
job_run(void *arg)
{
	uint32_t * const out = arg;

#if (SLAVE_CASE == CASE_MASTER) || (SLAVE_CASE == CASE_NMI)
	for (;;) {
		*out = _zero;
	}
#else
	*out = slave_fails(_zero + 1) + 1;				// ANY: frame 1
#endif
}
#endif

#if (SLAVE_CASE == CASE_BOTH) || (SLAVE_CASE == CASE_MASTER) || (SLAVE_CASE == CASE_LATE)
static uint32_t LEVEL
master_fails(uint32_t value)
{
	__asm__ volatile (OP_UNDEFINED);				// MASTER: frame 0

	return (value + _zero);
}
#endif

int
main(void)
{
	static uint32_t _out;

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_puts(RUNNING_TEXT "\n");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();

#if (SLAVE_CASE == CASE_OWN_NMI) || (SLAVE_CASE == CASE_OWN_NMI_OUT)
	cpu_intc_ihr_set(CPU_INTC_INTERRUPT_NMI, own_nmi);
#endif

#if (SLAVE_CASE == CASE_MASKED) || (SLAVE_CASE == CASE_OWN_NMI_OUT) || (SLAVE_CASE == CASE_BOTH) || \
    (SLAVE_CASE == CASE_LATE)
	(void)_out;
	cpu_dual_slave_set(slave_entry);
	cpu_intc_mask_set(15);
	cpu_dual_slave_notify();
#if SLAVE_CASE == CASE_BOTH
	// The slave has an NMI to ask for once its failure is known, and this fails first.
	_zero = master_fails(_zero) & _zero;
#elif SLAVE_CASE == CASE_LATE
	_zero = master_fails(_zero) & _zero;
#endif
#else
	cpu_jobs_init();

	const cpu_job_t job = {
		.run = job_run,
		.arg = &_out,
		.arg_size = sizeof(_out),
		.out = &_out,
		.out_size = sizeof(_out),
		.where = CPU_JOB_SLAVE
	};

	(void)cpu_jobs_post(&job);
#if SLAVE_CASE == CASE_MASTER
	vdp2_tvmd_vblank_in_next_wait(2);
	_zero = master_fails(_zero) & _zero;
#elif SLAVE_CASE == CASE_NMI
	smpc_smc_nmireq_call();
	smpc_smc_nmireq_call();
	vdp2_tvmd_vblank_in_next_wait(2);
	dbgio_printf("NMIs the first handler took: %lu\n", (unsigned long)_nmis);
	dbgio_flush();
	vdp2_sync();
#else
	cpu_jobs_wait();
#endif
#endif

	while (true) {
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, HORZ, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 7));
	vdp2_tvmd_display_set();
}
