/**
 *    Name:         level.h
 *    Description:  What the crash tests' programs share (#25, #368)
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    tests/crash.py works out what a crash must show from these sources: a line marked "frame N" is the N-th
 *    frame of its program's crash, and the function around it is that frame's function. A mark may start with the
 *    value of the program's case, "CASE: frame N", when the source has several.
 */

#ifndef CRASH_LEVEL_H
#define CRASH_LEVEL_H

// Each level is a real call with a frame and a return address of its own: not inlined, not cloned, and not the
// last thing its caller does, which would be a jump.
#define LEVEL			__attribute__((noinline, noclone))

// A misaligned address: a longword there is a CPU address error (SH7604 hardware manual, table 4.6, p. 71). Read
// through a volatile, so that GCC doesn't see it: it reads a longword it knows to be misaligned a byte at a time.
#define MISALIGNED_ADDRESS	0x06004002

// Undefined code: row 1111 of the code map holds no instruction (table 2.12 to 2.17), and the console takes it as
// such (docs/decisions.md, #161). The NOP is for its line: gas gives a line to an instruction, not to a .word.
#define OP_UNDEFINED		"nop\n.word 0xFFFF\n"

// What the program leaves on its screen before the crash: a screen that still has it shows no crash.
#define RUNNING_TEXT		"the program runs"

#endif
