/**
 *    Name:         main.c
 *    Description:  main's arguments (#499): a main(int, char *[]) prints argc, argv, argv[0] and whether argv's
 *                  array takes a write, through stdout (the master's SCI), which main_args.py checks against
 *                  C17 5.1.2.2.1. MAIN_ARGS_VOID builds a main(void) instead, MAIN_ARGS_CONTROL the old start's
 *                  registers.
 *    Version:      0.1.0
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The program judges only the write: whether argc is 0, argv a pointer into work RAM and argv[0] a null pointer
 *    is main_args.py's, from the values printed. argv is read through only when it is a longword address in work
 *    RAM: anything else, as the control may give, would stop the CPU with an address error (SH7604 hardware
 *    manual, 5.2.2) before a line said what it was.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include <scu/map.h>

// What main_args.py's lines are made of.
#define LINE_ARGC		"argc %d\n"
#define LINE_ARGV		"argv 0x%08lx\n"
#define LINE_ARGV0		"argv[0] 0x%08lx\n"
#define LINE_ARGV0_UNREAD	"argv[0] unread\n"
#define LINE_WRITABLE		"argv[0] writable %s\n"
#define LINE_VOID		"main(void) ran\n"
#define LINE_DONE		"main_args: done\n"

// A pointer's alignment: argv holds char pointers, longwords on the SH-2.
#define POINTER_ALIGNMENT	4

#ifdef MAIN_ARGS_VOID
// A main(void), the form every sample has: built with -Werror at the link (CMakeLists.txt), so a declaration of main
// in Janus's start that LTO took for another type would stop the build (-Wlto-type-mismatch).
int
main(void)
{
	printf(LINE_VOID);
	printf(LINE_DONE);

	return 0;
}
#else

static bool
_in_work_ram(uintptr_t address)
{
	const bool in_high = (address >= HWRAM(0)) && (address < HWRAM(HWRAM_SIZE));
	const bool in_low = (address >= LWRAM(0)) && (address < LWRAM(LWRAM_SIZE));

	return in_high || in_low;
}

#ifdef MAIN_ARGS_CONTROL
// The control (main_args.py --control old-call): the old rule put back. Janus's start called main through a pointer
// with no arguments (kernel/sys/init.c before #499), so a main(int, char *[]) took whatever r4 and r5 held, the SH
// calling convention's first two arguments. Measured on the native with that start, 08-12-2026: r4 0x060E6BD4, an
// address some earlier call left, and r5 0. This main(void) gets the new start's 0 and argv in r4 and r5, and a
// call with no arguments would leave them there (a first try passed every check), so it puts the old start's values
// in both and calls the test's main as the old start did, in assembly, where the compiler can't move them.
#define CONTROL_R4		0x060E6BD4UL
#define CONTROL_R5		0x00000000UL

static int _checked_main(int argc, char *argv[]);

int
main(void)
{
	register int ret __asm__ ("r0");

	__asm__ volatile ("mov %[r4], r4\n"
	                  "\tmov %[r5], r5\n"
	                  "\tjsr @%[entry]\n"
	                  "\tnop"
	    : "=r" (ret)
	    : [r4] "r" (CONTROL_R4), [r5] "r" (CONTROL_R5), [entry] "r" (_checked_main)
	    : "r1", "r2", "r3", "r4", "r5", "r6", "r7", "pr", "macl", "mach", "t", "memory");

	return ret;
}

#define MAIN_NAME	_checked_main
#define MAIN_LINKAGE	static
#else
#define MAIN_NAME	main
#define MAIN_LINKAGE
#endif /* MAIN_ARGS_CONTROL */

MAIN_LINKAGE int
MAIN_NAME(int argc, char *argv[])
{
	printf(LINE_ARGC, argc);
	printf(LINE_ARGV, (unsigned long)(uintptr_t)argv);

	const uintptr_t address = (uintptr_t)argv;

	if (!_in_work_ram(address) || ((address % POINTER_ALIGNMENT) != 0)) {
		printf(LINE_ARGV0_UNREAD);
	} else {
		char * volatile * const slot = (char * volatile *)argv;
		char * const before = slot[0];

		printf(LINE_ARGV0, (unsigned long)(uintptr_t)before);

		// C17 5.1.2.2.1p2: the program may modify argv's strings and, as every host gives it, the array (argv is
		// not a pointer to const). A value no pointer of the program has, then the value back.
		char * const marker = (char *)(uintptr_t)&argc;

		slot[0] = marker;
		const bool writable = (slot[0] == marker);
		slot[0] = before;

		printf(LINE_WRITABLE, writable ? "ok" : "bad");
	}

	printf(LINE_DONE);

	return 0;
}
#endif /* MAIN_ARGS_VOID */
