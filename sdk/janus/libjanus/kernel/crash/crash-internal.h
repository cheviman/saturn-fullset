/**
 *    Name:         crash-internal.h
 *    Description:  What happens when a program fails on either SH-2 (#25, #368): an exception, a failed assert or
 *                  abort(). Its report, the hand-off of the slave's to the master, its text and its screen.
 *    Version:      0.2.0
 *    Created:      30-11-2026
 *    Modified:     24-12-2026 (0.2.0: the symbols' reader only in a program with symbols, #1033)
 *    Author:       Sebastian Toyos
 *
 *    The CPU that fails writes its report (the registers and the addresses of its frames) and sends its text
 *    through its own SCI. The screen is always the master's: the VDP2 and its state are the master's, and only the
 *    master may turn the slave off (SMPC User's Manual ST-169-R1, table 2.5, p. 20). docs/decisions.md says why each
 *    piece is as it is.
 */

#ifndef _KERNEL_CRASH_INTERNAL_H_
#define _KERNEL_CRASH_INTERNAL_H_

#include <stdbool.h>
#include <stdint.h>

#include <sys/cdefs.h>

#include <cpu/registers.h>

#include "crash-asm.h"
#include "jsym.h"

// A report's frames, at most. The screen has rows for some fifteen; the SCI gets them all.
#define CRASH_FRAMES		24

// A call's return address is past its delay slot (SH7604 hardware manual, table 2.16).
#define CRASH_CALL_SIZE		4UL

typedef struct crash crash_t;

typedef void (*crash_puts_t)(const char *text);

// Writes the report's first lines: what failed. The report carries it as a function so that the text of an assert
// is only in a program that has asserts (#26).
typedef void (*crash_title_t)(const crash_t *crash, crash_puts_t puts);

// CRASH_AT_*
typedef uint32_t crash_at_t;

// What ended the list of frames.
typedef enum crash_end {
	// The program's first function (__sys_init's main, the slave's loop): the list is whole.
	CRASH_END_BASE,
	// The last frame's caller isn't known: it has no unwind data, or what it says can't be right.
	CRASH_END_UNKNOWN,
	// More frames than CRASH_FRAMES.
	CRASH_END_MORE
} crash_end_t;

struct crash {
	cpu_registers_t regs;
	crash_title_t title_put;
	// The exception's name; NULL for the others.
	const char *name;
	crash_at_t at;
	// Nothing of the stack from here up is the program's any more.
	uint32_t stack_limit;
	// The address to look up for each frame: the instruction that failed, then each call. The first one is
	// `near` when the instruction that failed isn't known and the address is the saved PC.
	uint32_t frames[CRASH_FRAMES];
	uint32_t frame_count;
	uint32_t end;
	bool near;
	// PR may be the caller's (the first frame has no unwind data), so the text says where it points.
	bool pr_shown;
};

/// The failure of the CPU that calls it. `regs` is a cpu_registers_t below the frames it describes, or at the top of
/// the same stack (a stack overflow's: cpu_exceptions.sx).
__noreturn extern void __crash(const cpu_registers_t *regs, crash_title_t title_put, const char *name, crash_at_t at);

/// A number as eight hexadecimal digits, for a title.
extern void __crash_hex_put(uint32_t value, crash_puts_t puts);

/// "Exception occurred: <name>", the title of an exception.
extern void __crash_exception_title_put(const crash_t *crash, crash_puts_t puts);

// The slave's, set once its report is written, and the master's, a CRASH_MASTER_*, whichever crash it takes. Each
// has one writer, and both are in the cache-through partition, so each CPU reads what the other wrote.
extern volatile uint32_t __crash_slave_failed;
extern volatile uint32_t __crash_master_state;

/// Shows the slave's crash. Called on the master, by the NMI's entry (cpu_exceptions.sx) or __crash_slave_check.
__noreturn extern void __crash_slave_take(void);

/// On the master, where it waits for the slave (cpu_job.c): the NMI has already stopped it if the slave failed,
/// unless the program has its own NMI handler, and then this shows the crash.
extern void __crash_slave_check(void);

/// The crash's state, before anything can fail; and with nmi, __crash_nmi_set (cpu_init.c: the start's description's
/// exceptions, #583).
extern void __crash_init(bool nmi);

/// Puts the NMI's entry in the master's vector table, ahead of the one it had, which gets the NMIs that aren't a
/// crash's.
extern void __crash_nmi_set(void);

/// The symbols' reader (jsym.c) is in a program with symbols and in no other (#1033): a weak reference takes nothing out
/// of the archive, and the build of a program that will have its table asks for JSYM_LINK_SYMBOL (saturn.cmake,
/// build.post.bin.mk). __crash_symbols_open says no when it isn't there, and nothing calls it with no table.
#pragma weak jsym_sum
#pragma weak jsym_open
#pragma weak jsym_where
#pragma weak jsym_inline
#pragma weak jsym_rule

/// The program's symbol table, or false with why in *reason: the program has none, its size was overwritten (past
/// the end of high work RAM, or not a multiple of JSYM_EMBED_ALIGN, #410), or the table was.
extern bool __crash_symbols_open(jsym_t *sym, const char **reason);

/// The size of the table at the end of the program, which the heap starts after: 0 for none.
extern uint32_t __crash_symbols_size_get(void);

/// Fills the report's frames from its registers and its stack. With no table there is only the failure's.
extern void __crash_trace(crash_t *crash, const jsym_t *sym);

/// The screen: its VDP2 state, empty, then its text, then it is shown. Only the master's. Nothing here allocates
/// memory or needs the program's own state, and dbgio is left alone.
extern void __crash_screen_start(void);
extern void __crash_screen_puts(const char *text);
extern void __crash_screen_show(void);

#endif /* !_KERNEL_CRASH_INTERNAL_H_ */
