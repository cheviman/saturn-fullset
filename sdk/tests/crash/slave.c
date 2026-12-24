/**
 *    Name:         slave.c
 *    Description:  A failure on the slave SH-2 with the master in each state that could keep it from showing it
 *                  (#368): its interrupts masked, its own NMI handler, its own failure, the NMI in its own failure's
 *                  entry (#411), its own NMI handler and master entry (#25); and the slave's failure inside an SMPC
 *                  hold (#778)
 *    Version:      0.4.2
 *    Created:      30-11-2026
 *    Modified:     05-12-2026 (#25: CASE_OWN_ENTRY)
 *                  14-12-2026 (0.4.0, #778: CASE_HOLD)
 *                  23-12-2026 (0.4.1: HOLD_TICKS 80, not 48)
 *                  24-12-2026 (0.4.2: CASE_HOLD sweeps its compare, #966)
 *    Author:       Sebastian Toyos
 *
 *    Built once for each case (CMakeLists.txt). level.h says what the "frame N" marks are.
 */

#include <assert.h>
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
#define CASE_ENTRY	11	// the master fails and the slave's NMI comes while it is in its crash's entry (#411)
#define CASE_ENTRY_ASSERT 12	// as CASE_ENTRY, the master's failure an assert
#define CASE_ENTRY_OUT	13	// the control: the master waits as long, in its own code, before it fails
#define CASE_OWN_ENTRY	14	// as CASE_OWN_NMI_OUT, with its own master entry (cpu_dual_master_set) and the master's
				// interrupts unmasked: the slave's last call, the notification, comes to that entry (#25)
#define CASE_HOLD	15	// as CASE_MASKED, the slave failing inside an SMPC hold: in a handler that comes while the
				// command it holds the lock for runs (#778)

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

#if (SLAVE_CASE == CASE_OWN_NMI) || (SLAVE_CASE == CASE_OWN_NMI_OUT) || (SLAVE_CASE == CASE_OWN_ENTRY)
static void __interrupt_handler
own_nmi(void)
{
}
#endif

#if SLAVE_CASE == CASE_OWN_ENTRY
// What the program's own entry says it took. Before #25's check in cpu_dual.c, the failed slave's notification came
// here as one of the program's, and the crash was never shown.
#define ENTRY_TEXT		"the master's entry took a notification"

static volatile uint32_t _entries;

static void
own_entry(void)
{
	_entries = _entries + 1;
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

// The entry's pause (#411): CMakeLists.txt builds CASE_ENTRY's and CASE_ENTRY_ASSERT's discs with copies of
// Janus's crash entries, assembled with CRASH_TEST_ENTRY_PAUSE (kernel/crash/crash-asm.h). On the master the entry
// waits there until the slave has failed, and then for CRASH_TEST_PAUSE_TURNS turns, past the slave's NMI. At 1 the
// pause is the entry's first instruction, where the NMI's entry finds the master's PC; at 2 it is the last before
// the call to C, after the master's crash is taken. Before #411 the NMI took the slave's crash at either one and
// never came back: only the slave's was shown.
#if (SLAVE_CASE == CASE_ENTRY) || (SLAVE_CASE == CASE_ENTRY_ASSERT) || (SLAVE_CASE == CASE_ENTRY_OUT)
extern volatile uint32_t __crash_slave_failed;
#endif

// CASE_ENTRY_OUT's pause: as long as the entry's, in turns of a loop of C that take more cycles than the entry's DT
// and BF.
#define OUT_TURNS	250000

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

#if SLAVE_CASE == CASE_HOLD
// SF's bit 0: 1 while a command runs (ST-169-R1, section 2.2's flows).
#define SF_BUSY			0x01

// The slave's compare, this many of its FRT's ticks after it is set. How long the slave takes from there to the command
// depends on where the code falls and on what its cache holds, so the compare isn't one but a sweep: from one that comes
// before the command, a few ticks later each time, each with a command of its own, until one falls inside the hold.
// Janus runs the slave's FRT at phi/8, 0.28 to 0.30 us a tick (phi 26.8741 or 28.6364 MHz, ST-169-R1, table 1.1, p. 3):
// SNDOFF's 30 us (table 2.1, p. 12) are 100 ticks, so steps of 8 can't jump over them. One compare of 48 ticks, and then
// one of 80, passed or failed with the layout (#966).
#define HOLD_TICKS_FIRST	16
#define HOLD_TICKS_LAST		512
#define HOLD_TICKS_STEP		8

// FTCSR's OCFA (SH7604 hardware manual 11.2.5, p. 301): a 0 written once it has been read as 1 clears it.
#define FTCSR_OCFA		0x08

static volatile uint32_t _hold_ticks;

// Never called: the vector is hold_interrupt's (main sets it), and cpu_frt_oca_set only sets the compare and turns
// its interrupt on, for which it wants a handler of its own.
static void
hold_unused(void)
{
}

// In the slave's vector itself, which only the master can set (scu/bus/cpu/cpu-internal.h, #26), so that the frames
// are this handler's and not those of Janus's FRT dispatcher. The master's interrupts are masked and it sends no
// command, so SF at 1 is the slave's own command: its hold has taken the lock and hasn't read the result.
static void __interrupt_handler
hold_interrupt(void)
{
	if ((MEMORY_READ(8, SMPC(SF)) & SF_BUSY) == 0) {
		// Outside the hold: slave_entry() tries a later one.
		MEMORY_WRITE_AND(8, CPU(FTCSR), (uint8_t)~FTCSR_OCFA);
		return;
	}

	_zero = slave_fails(_zero + 1) & _zero;				// HOLD: frame 1
}

// SNDOFF, a 30 us command (table 2.1), as the slave's smpc_race sends it: the compare comes while the hold waits for
// it to end. SNDOFF again with the sound CPU off changes nothing. Janus's own smpc_smc_call, so that a tree from before #778 builds this disc as it is (crash.py --sdk).
static void
slave_entry(void)
{
	for (_hold_ticks = HOLD_TICKS_FIRST; _hold_ticks <= HOLD_TICKS_LAST; _hold_ticks += HOLD_TICKS_STEP) {
		cpu_frt_oca_set((uint16_t)(cpu_frt_count_get() + _hold_ticks), hold_unused);

		(void)smpc_smc_sndoff_call();
	}

	// None fell inside: the crash's title is abort()'s, and crash.py fails the disc.
	abort();
}
#elif SLAVE_CASE == CASE_LATE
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
#elif (SLAVE_CASE == CASE_MASKED) || (SLAVE_CASE == CASE_OWN_NMI_OUT) || (SLAVE_CASE == CASE_BOTH) || \
    (SLAVE_CASE == CASE_ENTRY) || (SLAVE_CASE == CASE_ENTRY_ASSERT) || (SLAVE_CASE == CASE_ENTRY_OUT) || \
    (SLAVE_CASE == CASE_OWN_ENTRY)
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

#if (SLAVE_CASE == CASE_BOTH) || (SLAVE_CASE == CASE_MASTER) || (SLAVE_CASE == CASE_LATE) || \
    (SLAVE_CASE == CASE_ENTRY) || (SLAVE_CASE == CASE_ENTRY_OUT)
static uint32_t LEVEL
master_fails(uint32_t value)
{
#if SLAVE_CASE == CASE_ENTRY_OUT
	while (__crash_slave_failed == 0) {
	}
	for (volatile uint32_t turn = 0; turn < OUT_TURNS; turn++) {
	}
#endif
	__asm__ volatile (OP_UNDEFINED);				// MASTER: frame 0

	return (value + _zero);
}
#elif SLAVE_CASE == CASE_ENTRY_ASSERT
static uint32_t LEVEL
master_fails(uint32_t value)
{
	assert(value == (_zero + 1));					// ENTRYASSERT: frame 0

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

#if (SLAVE_CASE == CASE_OWN_NMI) || (SLAVE_CASE == CASE_OWN_NMI_OUT) || (SLAVE_CASE == CASE_OWN_ENTRY)
	cpu_intc_ihr_set(CPU_INTC_INTERRUPT_NMI, own_nmi);
#endif

#if (SLAVE_CASE == CASE_MASKED) || (SLAVE_CASE == CASE_OWN_NMI_OUT) || (SLAVE_CASE == CASE_BOTH) || \
    (SLAVE_CASE == CASE_LATE) || (SLAVE_CASE == CASE_ENTRY) || (SLAVE_CASE == CASE_ENTRY_ASSERT) || \
    (SLAVE_CASE == CASE_ENTRY_OUT) || (SLAVE_CASE == CASE_HOLD)
	(void)_out;
#if SLAVE_CASE == CASE_HOLD
	cpu_intc_ihr_set(CPU_INTC_INTERRUPT_SLAVE_BASE + CPU_INTC_INTERRUPT_FRT_OCI, hold_interrupt);
#endif
	cpu_dual_slave_set(slave_entry);
	cpu_intc_mask_set(15);
	cpu_dual_slave_notify();
#if SLAVE_CASE == CASE_BOTH
	// The slave has an NMI to ask for once its failure is known, and this fails first.
	_zero = master_fails(_zero) & _zero;
#elif SLAVE_CASE == CASE_LATE
	_zero = master_fails(_zero) & _zero;
#elif SLAVE_CASE == CASE_ENTRY
	// Fails at once, and waits in its crash's entry for the slave's failure and its NMI.
	_zero = master_fails(_zero) & _zero;
#elif SLAVE_CASE == CASE_ENTRY_ASSERT
	_zero = master_fails(_zero) & _zero;
#elif SLAVE_CASE == CASE_ENTRY_OUT
	// Waits for the slave's failure and its NMI before it fails: the slave's crash is the one shown.
	_zero = master_fails(_zero) & _zero;
#endif
#elif SLAVE_CASE == CASE_OWN_ENTRY
	(void)_out;
	cpu_dual_master_set(own_entry);
	cpu_dual_slave_set(slave_entry);
	cpu_dual_slave_notify();
	// Unmasked, so the notification's interrupt comes. With #25's check the slave's crash is taken in it and this
	// never ends.
	while (_entries == 0) {
	}
	dbgio_puts(ENTRY_TEXT "\n");
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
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
