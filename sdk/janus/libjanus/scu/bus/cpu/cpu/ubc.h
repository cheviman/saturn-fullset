/**
 *    Name:         ubc.h
 *    Description:  The SH7604's user break controller as Janus uses it (#194): channel A guards the end of the
 *                  running CPU's stack, so a stack that runs past its size stops the program with a message
 *                  instead of writing over what lies below it. libyaul's file was an empty group.
 *    Version:      0.1.1
 *    Created:      26-11-2026
 *    Modified:     18-12-2026 (0.1.1: an example for every function, #44);
 *                  26-11-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_CPU_UBC_H_
#define _JANUS_CPU_UBC_H_

/// @file
/// @brief The SH7604's user break controller as Janus uses it: a stack guard on channel A of each CPU.
/// @details Janus takes channel A of both CPUs for the stack guard and leaves channel B to the program.

#include <sys/cdefs.h>

#include <stdint.h>

__BEGIN_DECLS

/// @defgroup CPU_UBC CPU User Break Controller
/// @{

// Each SH-2 has its own controller (SH7604 hardware manual, section 6, pp. 107-127), two channels each. Janus
// takes channel A of both CPUs for the stack guard and leaves channel B to the program, in the SH7604 mode
// (BRCR's UMD at 1), which both channels share.
//
// The guard is a break on any write by the CPU, of any size, to the lowest CPU_UBC_STACK_GUARD_SIZE bytes of
// the stack (BARA at the stack's end, BAMRA taking the guard's low address bits out of the compare, BBRA at
// CPU cycle, data access, write). Those bytes are the stack's own, so the write that trips the guard still
// lands in the stack; the handler (vector 12) then rebuilds its frame at the stack's top, writes
// "Exception occurred: Stack overflow (master)" (or "(slave)") and the stack's bounds through stderr, which is
// the CPU's SCI, and on the master shows the exception screen and stops the program. The slave stops alone:
// the screen is the master's.
//
// What the guard does not catch, from how the chip works:
// - A user break is an interrupt of level 15: with SR's mask at 15 it waits until the mask is lowered (6.3.1
//   item 3, p. 120). A stack that overflows inside a level 15 handler, or with interrupts masked, is reported
//   when the mask comes down, after the writes.
// - A function whose frame is bigger than the guard and that writes none of it near its top steps over the
//   guard. The guard catches the stack that grows a call at a time, a runaway recursion first of all.
// - The handler's own first longword and the CPU's stacking of PC and SR (12 bytes) go below the write that
//   tripped the guard: only a write in the guard's last 12 bytes puts them past the stack's end.
//
// A program that takes vector 12 for itself (channel B's breaks) gives up this report: the guard still asks
// for the interrupt, and the program's handler gets it.

/// @brief The bytes at the end of a stack that the guard watches: a power of two, since the address mask takes
/// whole bits out of the compare (6.2.2, p. 111), and the stack's end is a multiple of it.
#define CPU_UBC_STACK_GUARD_SIZE 0x100

/// @brief Puts the calling CPU's stack guard at @p stack_end, the lowest address of its stack and a multiple
/// of CPU_UBC_STACK_GUARD_SIZE. Janus calls it for each CPU at its start: the master's at main's stack's end, the
/// start's description's stack_end (sys/init.h, #663), or the end the disc was built with (IP_MASTER_STACK_ADDR -
/// IP_MASTER_STACK_SIZE) when the description gives no stack; the slave's at the end the disc was built with. A
/// program that moves its stack by hand calls it again.
/// @param stack_end Lowest address of the stack, a multiple of CPU_UBC_STACK_GUARD_SIZE.
///
/// ### Example
/// @code{.c}
/// // a program that moves to a stack of its own guards it on this CPU
/// static uint8_t stack[1024] __aligned(CPU_UBC_STACK_GUARD_SIZE);
/// cpu_ubc_stack_guard_set(stack); // its lowest bytes, the end
/// @endcode
extern void cpu_ubc_stack_guard_set(const void *stack_end);

/// @brief Takes the calling CPU's stack guard away: channel A breaks on nothing.
///
/// ### Example
/// @code{.c}
/// cpu_ubc_stack_guard_clear(); // this CPU's guard off
/// @endcode
extern void cpu_ubc_stack_guard_clear(void);

/// @}

__END_DECLS

#endif /* !_JANUS_CPU_UBC_H_ */
