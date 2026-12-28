/**
 *    Name:         crash.c
 *    Description:  A program's failure on either SH-2 (#25, #368): its report, the hand-off of the slave's to the
 *                  master, and its text, the same on the SCI and on the screen
 *    Version:      0.4.2
 *    Created:      30-11-2026
 *    Modified:     24-12-2026 (0.4.2: a program without symbols has no reader of them, #1033)
 *                  05-12-2026 (#25: SF_PASSES, the notification taken by cpu_dual too)
 *                  09-12-2026 (0.4.0, #583: the NMI's entry only when the start's description asks for the screen)
 *                  14-12-2026 (0.4.1, #778: the slave gives back the SMPC's lock once it has asked for the NMI)
 *    Author:       Sebastian Toyos
 *
 *    Each CPU that fails goes through the same steps: its frames, its text on its own SCI, and then, the master, the
 *    screen. The slave can't do the screen: the VDP2's state is in the master's hands, and the first thing the
 *    screen does, turning the slave off, only the master may do (SMPC User's Manual ST-169-R1, table 2.5, p. 20). So
 *    the slave leaves its report in memory and asks for the master's NMI, and the master sends the text through its
 *    SCI too and shows it.
 *
 *    The NMI is what reaches a master in any state: waiting in the job system or in the program's own loop, with
 *    its interrupts masked, or asleep. Nothing here measures how long a job takes, so a slow one is never taken for
 *    a failed one. The limits below only bound what a CPU that has already failed waits for.
 *
 *    The report and the flags are in the cache-through partition, with one writer each, so no cache is between the
 *    two CPUs. What a report points at is the program's constants.
 */

// Every program links this and only a crash runs it: the smallest code, not the fastest.
#pragma GCC optimize ("Os")

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <cpu/cache.h>
#include <cpu/dual.h>
#include <cpu/intc.h>
#include <cpu/map.h>

#include <scu/map.h>

#include <smpc/map.h>
#include <smpc/smc.h>

#include <cpu-internal.h>

#include "crash-internal.h"

#define MASK_ALL		15	// SR's I3-I0: every interrupt but the NMI

// What a crash's own code may take of a stack whose top it runs on, a stack overflow's (cpu_exceptions.sx), until
// its frames are read: nothing in there is the program's any more.
#define CRASH_STACK_ROOM	1024UL

// SF's bit (ST-169-R1, p. 6, and figure 2.1, p. 14): 1 while the SMPC runs a command. The rest of SF is undefined.
#define SMPC_SF_BUSY		0x01

// How many passes of its loop the slave waits for SF: past the SMPC's longest commands, the reset's and the clock
// change's, "100 msec +" (ST-169-R1, table 2.1, p. 12), 101.2 ms on a console for a CKCHG352 (#421's 362,162 FRT
// ticks at phi/8, emu/src/system_bus/system_bus.cpp). A pass is five instructions, MOV.B, TST #imm, BT/S not taken,
// DT in its slot and BF taken: 7 states at least (SH7604 hardware manual, table 2.17, pp. 35-41), and more by the
// SMPC's bus cycle, which no manual gives (//?). At 7 states and the fastest clock, 28.6364 MHz (ST-169-R1, table
// 1.1, p. 3), a million passes are 244 ms, twice the console's figure and some. 300,000 were 73 ms at that bound,
// under it (#25, 05-12-2026). A longer wait costs nothing while the SMPC answers: the loop ends when SF clears.
#define SF_PASSES		1000000UL
// How many passes the slave waits for the master to answer the NMI, past NMIREQ's 30 us (table 2.1): 73 ms or more
// by the same count, as this loop is five instructions of the same states, its read the uncached flag.
#define ANSWER_PASSES		300000UL
// A command is lost if the master issues its own between this CPU's look at SF and its write, so it is asked again.
#define NMI_TRIES		4

// How many passes the master waits for the slave to have sent its text: past a working SCI's longest (the FIFO's
// 1,024 characters and the crash's, some 4 seconds at 9,600 bit/s). A slave that never says it makes the screen come
// 16 seconds later on the native (989 fields). After that the screen is worth more than the rest of its text.
#define SENT_PASSES		30000000UL

// A failure inside the crash's own code, at most, before the CPU stops.
#define NESTED_MAX		4

typedef enum {
	STEP_NONE,
	STEP_TRACE,
	STEP_SERIAL,
	STEP_SCREEN,
	STEP_STOP
} step_t;

// A CPU's own state in its crash.
typedef struct {
	// The crash it is showing: its own, or on the master the slave's.
	const crash_t *shown;
	uint32_t step;
	// The last failure inside the crash's own code, and how many there have been. From the first on, the text has
	// no names and no title, since one of them may be what failed.
	uint32_t nested_count;
	const char *nested_name;
	uint32_t nested_pc;
} progress_t;

// By cpu_which_t. Each one's CPU writes it, and the master reads the slave's report once it is posted.
static crash_t _crashes[2] __uncached;
static progress_t _progress[2] __uncached;

// The slave has sent its text and stopped.
static volatile uint32_t _slave_sent __uncached;

// __used: cpu_exceptions.sx's NMI entry reads them, which LTO doesn't see.
volatile uint32_t __used __crash_slave_failed __uncached;
volatile uint32_t __used __crash_master_state __uncached;
cpu_intc_ihr_t __used __crash_nmi_previous;

// Where `satsym embed` writes the size and the sum of the table it adds at the end of the program's binary, after
// .bss (janus.x's ___end), so a
// binary with the table holds .bss as zeros (#1112): it looks for the symbol and the mark. Volatile, as what is here isn't what the compiler saw.
typedef struct {
	char mark[4];
	uint32_t size;
	uint32_t sum;
} symbols_t;

const volatile symbols_t __used __crash_symbols = {
	.mark = JSYM_EMBED_MARK,
	.size = 0,
	.sum  = 0
};

static void _run(cpu_which_t which) __noreturn;

// ============================================================================
//   THE SYMBOLS
// ============================================================================
uint32_t
__crash_symbols_size_get(void)
{
	return __crash_symbols.size;
}

bool
__crash_symbols_open(jsym_t *sym, const char **reason)
{
	extern uint8_t __crash_symbols_start[] __asm__ ("___end");

	const uint32_t size = __crash_symbols.size;

	// The second: a table put in a program whose link didn't ask for the reader (#1033)
	if ((size == 0) || (jsym_open == NULL)) {
		*reason = "this program has no symbols";
		return false;
	}

	// The size is in the program's memory too (#410): one written over would have the sum read past work RAM, up to
	// 4 GB, before a single character of the text went out. The table lies between ___end and the end of high work
	// RAM, and satsym embed makes its size a multiple of JSYM_EMBED_ALIGN.
	if ((size > (HWRAM(HWRAM_SIZE) - (uint32_t)__crash_symbols_start)) || ((size % JSYM_EMBED_ALIGN) != 0)) {
		*reason = "the symbols' size was overwritten";
		return false;
	}

	// A crashed program may have written over it, and a name or a line from there would be made up.
	if ((jsym_sum(__crash_symbols_start, size) != __crash_symbols.sum) ||
	    !jsym_open(sym, __crash_symbols_start, size)) {
		*reason = "the symbols were overwritten";
		return false;
	}

	return true;
}

// ============================================================================
//   THE TEXT
// ============================================================================
void
__crash_hex_put(uint32_t value, crash_puts_t puts)
{
	char digits[9];

	for (uint32_t i = 0; i < 8; i++) {
		digits[i] = "0123456789ABCDEF"[(value >> (28 - (i * 4))) & 0xF];
	}
	digits[8] = '\0';

	puts(digits);
}

static void
_decimal_put(uint32_t value, crash_puts_t puts)
{
	char digits[11];
	char *digit = &digits[sizeof(digits) - 1];

	*digit = '\0';

	do {
		digit--;
		*digit = (char)('0' + (value % 10));
		value /= 10;
	} while (value != 0);

	puts(digit);
}

// The registers, three a line, 38 columns of the screen's 40.
static void
_registers_put(const cpu_registers_t *regs, crash_puts_t puts)
{
	static const char _names[][5] = {
		"r0  ", "r1  ", "r2  ",
		"r3  ", "r4  ", "r5  ",
		"r6  ", "r7  ", "r8  ",
		"r9  ", "r10 ", "r11 ",
		"r12 ", "r13 ", "r14 ",
		"sp  ", "pr  ", "pc  ",
		"sr  ", "gbr ", "vbr ",
		"mch ", "mcl "
	};
	const uint32_t others[] = {
		regs->sp, regs->pr, regs->pc,
		regs->sr, regs->gbr, regs->vbr,
		regs->mach, regs->macl
	};
	const uint32_t general = sizeof(regs->r) / sizeof(regs->r[0]);
	const uint32_t count = sizeof(_names) / sizeof(_names[0]);

	for (uint32_t i = 0; i < count; i++) {
		puts(_names[i]);
		__crash_hex_put((i < general) ? regs->r[i] : others[i - general], puts);
		puts((((i % 3) == 2) || (i == (count - 1))) ? "\n" : " ");
	}
}

// A function's name as its source has it: GCC adds what a C or a C++ name can't have, a dot and what it did
// (".lto_priv.0", ".constprop.0", ".part.0").
static void
_function_put(const char *name, crash_puts_t puts)
{
	char ch[2] = { '\0', '\0' };

	for (const char *c = name; (*c != '\0') && ((*c != '.') || (c == name)); c++) {
		ch[0] = *c;
		puts(ch);
	}
}

// " file.c:34" and the line's end, or " ?" when the table has no line.
static void
_line_put(const char *file, uint32_t line, crash_puts_t puts)
{
	if (file == NULL) {
		puts(" ?\n");
		return;
	}

	puts(" ");
	puts(file);
	puts(":");
	_decimal_put(line, puts);
	puts("\n");
}

// "0600512C function file.c:34", with a ? for the function or for the line the table doesn't have. No code is at an
// odd address, whatever function is around it. A function GCC inlined there is a line of its own, at the same
// address, before the one it was inlined into, which is at the line of the call (#398).
static void
_frame_put(uint32_t address, const jsym_t *sym, crash_puts_t puts)
{
	jsym_where_t where;

	__crash_hex_put(address, puts);

	if ((sym == NULL) || ((address & 1) != 0) || !jsym_where(sym, address, &where)) {
		puts(" ?\n");
		return;
	}

	const char *file = where.file;
	uint32_t line = where.line;
	jsym_inline_t call;

	for (uint32_t level = 0; jsym_inline(sym, address, level, &call); level++) {
		puts(" ");
		_function_put(call.function, puts);
		_line_put(file, line, puts);
		__crash_hex_put(address, puts);
		file = call.file;
		line = call.line;
	}

	puts(" ");
	_function_put(where.function, puts);
	_line_put(file, line, puts);
}

static void
_frames_put(const crash_t *crash, bool names, crash_puts_t puts)
{
	jsym_t table;
	const char *reason = NULL;
	const jsym_t * const sym = (names && __crash_symbols_open(&table, &reason)) ? &table : NULL;

	const uint32_t count = crash->frame_count;
	jsym_where_t where;

	for (uint32_t i = 0; i < count; i++) {
		if ((i == 0) && crash->near) {
			puts("near ");
		}
		_frame_put(crash->frames[i], sym, puts);
	}

	// The call PR comes from, if it is one, when it may or may not be what called the first frame.
	const uint32_t call = crash->regs.pr - CRASH_CALL_SIZE;

	if (crash->pr_shown && (sym != NULL) && ((call & 1) == 0) && jsym_where(sym, call, &where)) {
		puts("pr? ");
		_frame_put(call, sym, puts);
	}

	switch (crash->end) {
	case CRASH_END_BASE:
		break;
	case CRASH_END_MORE:
		puts("...\n");
		break;
	default:
		puts("?");
		if (reason != NULL) {
			puts(" (");
			puts(reason);
			puts(")");
		}
		puts("\n");
		break;
	}
}

void
__crash_exception_title_put(const crash_t *crash, crash_puts_t puts)
{
	puts("Exception occurred: ");
	puts(crash->name);
	puts("\n");
}

static void
_text_put(cpu_which_t which, crash_puts_t puts)
{
	const crash_t * const crash = _progress[which].shown;
	const bool names = (_progress[which].nested_count == 0);
	const bool slave = (crash == &_crashes[CPU_SLAVE]);

	if (names) {
		crash->title_put(crash, puts);
	} else {
		puts("This crash's text failed too: ");
		puts((_progress[which].nested_name != NULL) ? _progress[which].nested_name : "assert or abort()");
		puts(", pc ");
		__crash_hex_put(_progress[which].nested_pc, puts);
		puts("\n");
	}

	puts(slave ? "On the slave SH-2:\n" : "On the master SH-2:\n");
	_registers_put(&crash->regs, puts);
	_frames_put(crash, names, puts);

	// The master's own crash, with the slave's before it could be shown: either may be why the other failed.
	if (!slave && (which == CPU_MASTER) && (__crash_slave_failed != 0)) {
		puts("The slave SH-2 failed too:\n");
		if (names) {
			_crashes[CPU_SLAVE].title_put(&_crashes[CPU_SLAVE], puts);
		}
		_frames_put(&_crashes[CPU_SLAVE], names, puts);
	}
}

// ============================================================================
//   BETWEEN THE TWO CPUS
// ============================================================================
// The slave's report and its flag: what is before this is in memory before what is after it. The compiler is all
// there is to hold back, as the writes are cache-through, and the CPU waits for each one.
static inline void __always_inline
_barrier(void)
{
	__asm__ volatile ("" : : : "memory");
}

// Asks for the master's NMI, until the master says it has taken the crash. smpc_smc_call isn't used because it
// waits for ever, and an SMPC that doesn't answer must not keep the slave from sending its text.
static void
_master_ask(void)
{
	volatile uint8_t * const sf = (volatile uint8_t *)SMPC(SF);

	for (uint32_t i = 0; i < NMI_TRIES; i++) {
		for (uint32_t pass = 0; (pass < SF_PASSES) && ((*sf & SMPC_SF_BUSY) != 0); pass++) {
		}

		// The master may have failed by itself, and it is showing its own crash: this one's text goes with it.
		if (__crash_master_state != CRASH_MASTER_RUNS) {
			return;
		}

		*sf = SMPC_SF_BUSY;
		MEMORY_WRITE(8, SMPC(COMREG), SMPC_SMC_NMIREQ);

		for (uint32_t pass = 0; pass < ANSWER_PASSES; pass++) {
			if (__crash_master_state != CRASH_MASTER_RUNS) {
				return;
			}
		}
	}

	// No answer: the program has its own NMI handler. A master that waits in the job system watches for the
	// slave's notification too, and looks at the flag (cpu_job.c). So does the notification's handler of a program
	// with its own master entry, before it calls that entry (cpu_dual.c, cpu_dual_master_set).
	cpu_dual_master_notify();
}

// On the master: until the slave has sent its text, as turning it off would cut it.
static void
_slave_wait(void)
{
	if (__crash_slave_failed == 0) {
		return;
	}

	for (uint32_t pass = 0; (pass < SENT_PASSES) && (_slave_sent == 0); pass++) {
	}
}

void
__crash_init(bool nmi)
{
	// janus.x loads .uncached with the program. A program's own script may not, and what is in memory then must
	// not look like a crash.
	__crash_slave_failed = 0;
	__crash_master_state = CRASH_MASTER_RUNS;
	_slave_sent = 0;
	_progress[CPU_MASTER].step = STEP_NONE;
	_progress[CPU_SLAVE].step = STEP_NONE;

	// Without it the NMI stays the BIOS's (SYS_START_EXCEPTIONS_BIOS, #583): the slave's failure is still shown on its
	// own SCI, and the master's screen waits for sys_crash_screen_set.
	if (nmi) {
		__crash_nmi_set();
	}
}

void
__crash_nmi_set(void)
{
	extern void __exception_nmi(void);

	const cpu_intc_ihr_t previous = cpu_intc_ihr_get(CPU_INTC_INTERRUPT_NMI);

	if (previous != __exception_nmi) {
		__crash_nmi_previous = previous;
		cpu_intc_ihr_set(CPU_INTC_INTERRUPT_NMI, __exception_nmi);
	}
}

// ============================================================================
//   THE STEPS
// ============================================================================
static void
_trace(cpu_which_t which)
{
	jsym_t table;
	const char *reason;

	__crash_trace(&_crashes[which], __crash_symbols_open(&table, &reason) ? &table : NULL);
}

static void
_serial(cpu_which_t which)
{
	if (which == CPU_SLAVE) {
		_barrier();
		__crash_slave_failed = 1;
		// Before the text, so the program stops as it was: what it would do with a slave that doesn't answer
		// may fail too.
		_master_ask();
		// A hold of the SMPC's lock this CPU failed in would never be given back, and the master's screen sends
		// CDOFF and SSHOFF under the lock (__reset): given back once the NMI is asked for, as until then the hold
		// kept other commands from meeting the request (#778). With no hold this changes nothing. SF needs nothing:
		// a hold writes its command under the take's mask (#779), so SF is the command's and clears when it ends,
		// as the NMIREQ's does.
		smpc_smc_abandon();
	}

	_text_put(which, __cpu_sci_tx_crash_puts);
}

static void
_screen(cpu_which_t which)
{
	// The slave's is the master's.
	if (which == CPU_SLAVE) {
		return;
	}

	_slave_wait();

	// The text took far longer than an NMI the slave had asked for (30 us, ST-169-R1, table 2.1, p. 12), so it
	// has come by now. What is left may be a clock change's: __reset() goes back to 320 dots.
	__crash_master_state = CRASH_MASTER_SHOWS;

	__crash_screen_start();
	_text_put(which, __crash_screen_puts);
	__crash_screen_show();
}

// Goes on from the CPU's step. Each step is the CPU's once it starts it, so a failure in one comes back here, by
// __crash, and goes on from it: the step again without names, and the one after it if it fails again.
static void __noreturn
_run(cpu_which_t which)
{
	progress_t * const progress = &_progress[which];

	if (progress->step == STEP_TRACE) {
		_trace(which);
		_barrier();
		progress->step = STEP_SERIAL;
	}

	if (progress->step == STEP_SERIAL) {
		_serial(which);
		_barrier();
		progress->step = STEP_SCREEN;
	}

	if (progress->step == STEP_SCREEN) {
		_screen(which);
		_barrier();
		progress->step = STEP_STOP;
	}

	if (which == CPU_SLAVE) {
		_slave_sent = 1;
	}

	// Not abort(), which would come back here. The interrupts are masked.
	while (true) {
	}
}

void __used
__crash(const cpu_registers_t *regs, crash_title_t title_put, const char *name, crash_at_t at)
{
	cpu_intc_mask_set(MASK_ALL);

	const cpu_which_t which = cpu_dual_executor_get();

	progress_t * const progress = &_progress[which];

	if (which == CPU_MASTER) {
		// From here on the NMI's entry doesn't take the slave's crash. Each entry in assembly has stored it already,
		// before its jump to C (crash-asm.h, #411): this is a caller's from C.
		__crash_master_state = CRASH_MASTER_TAKEN;
	}

	if (progress->step != STEP_NONE) {
		progress->nested_count++;
		progress->nested_name = name;
		progress->nested_pc = regs->pc;

		// The frames are what they were when they failed, and never a second time. The text gets one more
		// try in each of its two places.
		if (progress->step == STEP_TRACE) {
			progress->step = STEP_SERIAL;
		} else if ((progress->nested_count > 1) && (progress->step < STEP_STOP)) {
			progress->step++;
		}
		if (progress->nested_count > NESTED_MAX) {
			progress->step = STEP_STOP;
		}

		_run(which);
	}

	crash_t * const crash = &_crashes[which];

	const uint32_t regs_address = (uint32_t)regs;

	crash->regs = *regs;
	crash->title_put = title_put;
	crash->name = name;
	crash->at = at;
	crash->frame_count = 0;
	crash->end = CRASH_END_UNKNOWN;
	crash->near = false;
	crash->pr_shown = false;
	// The registers are below the stack they come from, or at its top, where it is being written over.
	crash->stack_limit = (regs_address > regs->sp) ? (regs_address - CRASH_STACK_ROOM) : UINT32_MAX;

	progress->shown = crash;
	progress->nested_count = 0;
	progress->nested_name = NULL;

	_barrier();

	progress->step = STEP_TRACE;

	// What the other CPU wrote isn't in this one's cache (SH7604 hardware manual, 8.5.2 and 8.5.3, p. 227).
	cpu_cache_purge();

	_run(which);
}

void __used
__crash_slave_take(void)
{
	cpu_intc_mask_set(MASK_ALL);

	progress_t * const progress = &_progress[CPU_MASTER];

	progress->shown = &_crashes[CPU_SLAVE];
	progress->nested_count = 0;
	progress->nested_name = NULL;
	progress->step = STEP_SERIAL;

	_barrier();

	// The slave's answer: it stops asking.
	__crash_master_state = CRASH_MASTER_TAKEN;

	cpu_cache_purge();

	_run(CPU_MASTER);
}

// __used: a copy of cpu_job.c or cpu_dual.c that a program builds calls this once LTO has dropped it.
void __used
__crash_slave_check(void)
{
	if (__crash_slave_failed != 0) {
		__crash_slave_take();
	}
}
