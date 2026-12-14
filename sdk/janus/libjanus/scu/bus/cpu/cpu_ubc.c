/**
 *    Name:         cpu_ubc.c
 *    Description:  The SH7604's user break controller (#194): the stack guard on channel A of each CPU and the
 *                  handler of vector 12 that reports a stack overflow. libyaul's file was an empty
 *                  cpu_ubc_init.
 *    Version:      0.4.0
 *    Created:      26-11-2026
 *    Modified:     30-11-2026
 *                  09-12-2026 (0.3.0: the master's left to the BIOS with the start's SYS_START_EXCEPTIONS_BIOS, #583)
 *                  13-12-2026 (0.4.0: the master's guard at main's stack, the start's description's, #663)
 *    Author:       Sebastian Toyos
 */

#include <sys/cdefs.h>

#include <assert.h>
#include <stdbool.h>

#include <cpu/dual.h>
#include <cpu/intc.h>
#include <cpu/map.h>
#include <cpu/registers.h>
#include <cpu/ubc.h>

#include <crash/crash-internal.h>

#include <sys/init.h>

#include "cpu-internal.h"

// The registers are 16 bits each (SH7604 hardware manual, table 6.1, p. 109) and are written one at a time
// with MEMORY_WRITE(16, ...): map.h's cpu_ioregs_t has BBRA, BBRB and BRCR as 32 bits, and which half of a
// longword the chip takes for a 16-bit register is not something to find out on a guard. //?

// BBRA (6.2.3, pp. 112-113).
#define BBR_CP_CPU		0x0040	// CPA0: the CPU's bus cycles
#define BBR_ID_DATA		0x0020	// IDA1: data access cycles
#define BBR_RW_WRITE		0x0008	// RWA1: write cycles
#define BBR_OFF			0x0000	// a group at 00: no break (6.3.1 item 1, p. 120)
// The guard: any write of the CPU's, whatever its size (SZA at 00).
#define BBR_STACK_GUARD		(BBR_CP_CPU | BBR_ID_DATA | BBR_RW_WRITE)

// BRCR (6.2.9, pp. 116-119).
#define BRCR_CMFCA		0x8000	// channel A matched a CPU cycle
#define BRCR_CMFPA		0x4000	// channel A matched a peripheral cycle
#define BRCR_UMD		0x1000	// the SH7604 mode: table 6.3's compare and the flags (6.3.8, p. 127)

extern void __exception_user_break_master(void);
extern void __exception_user_break_slave(void);

// main's stack, which the master's guard watches and its report names (#663): the start's description's when it gives
// one (sys/init.h's stack and stack_end), else the IP's, where main runs then. Before, the guard always watched the
// IP's: a description that put main elsewhere (libsgl's MasterStack, 060FFC00) had its overflow go unseen, and
// the report named the IP's bounds. NULL: the description gives a stack and not its end, and there is no guard.
static const void *
_master_stack_end(void)
{
	if (sys_start.stack == NULL) {
		return cpu_dual_master_stack_end_get();
	}

	return (sys_start.stack_end != NULL) ? *sys_start.stack_end : NULL;
}

static const void *
_master_stack_top(void)
{
	return (sys_start.stack == NULL) ? cpu_dual_master_stack_get() : *sys_start.stack;
}

void
__cpu_ubc_init(void)
{
	const bool master = (cpu_dual_executor_get() == CPU_MASTER);

	if (master) {
		// Both CPUs' vector 12, from the master as the SCI's are (cpu_sci.c): the BIOS's call writes either
		// CPU's vector table. With SYS_START_EXCEPTIONS_BIOS the master's 12 and its UBC stay as the BIOS left
		// them, and it has no guard, until sys_crash_screen_set calls this again (#583).
		cpu_intc_ihr_set(CPU_INTC_INTERRUPT_UBC + CPU_INTC_INTERRUPT_SLAVE_BASE, __exception_user_break_slave);
		if (!__cpu_crash_screen()) {
			return;
		}
		cpu_intc_ihr_set(CPU_INTC_INTERRUPT_UBC, __exception_user_break_master);
	}

	// Both channels off, then BRCR whole: the SH7604 mode, no flag, no sequence, no data compare, breaks
	// before execution, an external bus master's cycles left out. Channel B is the program's from here.
	MEMORY_WRITE(16, CPU(BBRA), BBR_OFF);
	MEMORY_WRITE(16, CPU(BBRB), BBR_OFF);
	MEMORY_WRITE(16, CPU(BRCR), BRCR_UMD);

	const void * const stack_end = master ? _master_stack_end() : cpu_dual_slave_stack_end_get();

	// No end known: channel A stays off, as written above.
	if (stack_end != NULL) {
		cpu_ubc_stack_guard_set(stack_end);
	}
}

void
cpu_ubc_stack_guard_set(const void *stack_end)
{
	const uint32_t address = (uint32_t)stack_end;

	assert((address & (CPU_UBC_STACK_GUARD_SIZE - 1)) == 0);

	// Off while the address changes, so no cycle is compared with half of it.
	MEMORY_WRITE(16, CPU(BBRA), BBR_OFF);
	MEMORY_WRITE(16, CPU(BARAH), address >> 16);
	MEMORY_WRITE(16, CPU(BARAL), address & 0xFFFF);
	// The guard's low address bits are out of the compare (6.2.2, p. 111): every address of the block matches.
	MEMORY_WRITE(16, CPU(BAMRAH), 0x0000);
	MEMORY_WRITE(16, CPU(BAMRAL), CPU_UBC_STACK_GUARD_SIZE - 1);
	// Channel A's flags to 0: they are set by a match and stay until 0 is written (6.3.1 item 5, p. 120).
	MEMORY_WRITE(16, CPU(BRCR), MEMORY_READ(16, CPU(BRCR)) & ~(BRCR_CMFCA | BRCR_CMFPA));
	MEMORY_WRITE(16, CPU(BBRA), BBR_STACK_GUARD);
	// Before the new setting takes effect, do a dummy read of the last register that was written to.
	// The updated settings become active after that (6.3.7 item 4, p. 126).
	(void)MEMORY_READ(16, CPU(BBRA));
}

void
cpu_ubc_stack_guard_clear(void)
{
	MEMORY_WRITE(16, CPU(BBRA), BBR_OFF);
	(void)MEMORY_READ(16, CPU(BBRA));
}

// The stack's bounds go with its overflow (sdk/tests/stack.py reads both lines).
static void
_overflow_put(const crash_t *crash, crash_puts_t puts, const char *cpu, const void *end, const void *top)
{
	puts("Exception occurred: Stack overflow (");
	puts(cpu);
	puts(")\nstack 0x");
	__crash_hex_put((uint32_t)end, puts);
	puts("-0x");
	__crash_hex_put((uint32_t)top, puts);
	puts(", sp = 0x");
	__crash_hex_put(crash->regs.sp, puts);
	puts(", pc = 0x");
	__crash_hex_put(crash->regs.pc, puts);
	puts("\n");
}

static void
_master_overflow_put(const crash_t *crash, crash_puts_t puts)
{
	_overflow_put(crash, puts, "master", _master_stack_end(), _master_stack_top());
}

static void
_slave_overflow_put(const crash_t *crash, crash_puts_t puts)
{
	_overflow_put(crash, puts, "slave", cpu_dual_slave_stack_end_get(), cpu_dual_slave_stack_get());
}

// Vector 12 on either CPU, from cpu_exceptions.sx's trampolines, which have already moved R15 to the stack's
// top and built `regs` there: the stack below is the one that overflowed, and nothing returns to it.
void __used __noreturn
__exception_user_break(const cpu_registers_t *regs)
{
	const uint16_t brcr = MEMORY_READ(16, CPU(BRCR));

	// Both channels off before anything is called: this handler's own writes must not ask for the break again.
	MEMORY_WRITE(16, CPU(BBRA), BBR_OFF);
	MEMORY_WRITE(16, CPU(BBRB), BBR_OFF);

	const bool master = (cpu_dual_executor_get() == CPU_MASTER);

	// Channel A is the guard's alone, so its flag says which break this is. The crash is the slave's too: its
	// master would wait for it for ever (#368).
	if ((brcr & (BRCR_CMFCA | BRCR_CMFPA)) != 0) {
		__crash(regs, master ? _master_overflow_put : _slave_overflow_put, "Stack overflow", CRASH_AT_NEAR);
	}

	__crash(regs, __crash_exception_title_put, "User break", CRASH_AT_NEAR);
}
