/**
 *    Name:         abort.c
 *    Description:  abort(): the crash screen, with what called it (#25). libyaul's masked the interrupts and
 *                  stopped. GCC calls it for a NULL dereference it can see.
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 */

#include <sys/cdefs.h>

#include <crash/crash-internal.h>

static void
_title_put(const crash_t *crash __unused, crash_puts_t puts)
{
	puts("abort() called\n");
}

// From abort_entry.sx, with the registers as they are at the call. __used: only that file names it, and GCC takes
// abort for a builtin, so its call can show up after LTO has dropped this.
void __noreturn __used
__crash_abort(const cpu_registers_t *regs)
{
	__crash(regs, _title_put, NULL, CRASH_AT_CALL);
}
