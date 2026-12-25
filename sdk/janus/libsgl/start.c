/**
 *    Name:         start.c
 *    Description:  SGL's start (#269, #583): the description Janus's start runs a program on the SGL face with, in
 *                  place of Janus's own, from spec/sgl/system.md (#260, #364)
 *    Version:      0.5.0
 *    Created:      09-12-2026
 *    Modified:     25-12-2026 (0.5.0: frt_clock_div is SGL's, #1055)
 *                  25-12-2026 (0.4.0: intc is the BIOS's, #536)
 *                  09-12-2026
 *                  13-12-2026 (stack_end left unknown, #663)
 *                  14-12-2026 (0.2.0: stack_end above the transfer list, from TransList and MasterStack, #746)
 *                  21-12-2026 (0.3.0: heap_end is the link's symbol, #932)
 *    Author:       Sebastian Toyos
 *
 *    libsgl has no start of its own: a program on the SGL face starts through Janus's janus-crt0 and __sys_init
 *    (sgl-main.specs), and this object, pulled from libsgl.a before libjanus.a's (-lsgl first in the group), gives
 *    __sys_init SGL's choices (kernel/sys/init.h). Each one is SGL's measured value, given as Janus's option:
 *
 *    - chips: SYS_START_CHIPS_LEFT. Between the end of the constructors and main SGL's start accesses no chip
 *      register, and what the BIOS left in VDP1 VRAM and color RAM stays (system.md, "What SGL's start does before
 *      main", "The state slInitSystem and the frames leave"): slInitSystem starts Janus's chips (system.c).
 *    - exceptions: SYS_START_EXCEPTIONS_BIOS. slInitSystem and the 8 frames after it change none of the master's
 *      128 vectors, 4 to 12 among them (system.md, "The exception vectors", #364). Janus's screen comes with
 *      sys_crash_screen_set (sys/init.h), before slInitSystem or after it.
 *    - stack: MasterStack, R15 at main (060FFC00 with the default work area, workarea.c).
 *    - stack_end: the first multiple of the guard's size (CPU_UBC_STACK_GUARD_SIZE) at or above the transfer list's
 *      end, TransList + SGL_TRANS_LIST_SIZE: 060FB900 with the default work area. The master's stack is the system
 *      area above the list (system.md, "The system area: the transfer list and the master's stack", #746), so a
 *      stack that reaches the list's end has used its room. Not TransList: the list's 240 bytes are the list's, not
 *      the stack's. SGL's slTransferEntry writes them with the CPU (system.md); libsgl's keeps its table on Janus's
 *      heap (#788) and leaves them to the program, and a guard there would stop a program that writes them. Rounded
 *      up, not down: the guard watches a whole block (cpu/ubc.h), and the block below 060FB900 holds the list. The 16
 *      bytes from the list's end to the guard go unwatched: a stack going down writes the guard's block before
 *      them. The end is the program's own variables', read before any constructor of the program's
 *      (_sgl_master_stack_end_set), not sgl_layout.h's values: a program with a work area of its own places them.
 *      No guard (NULL, as before #746) when the list isn't in the area below the stack, or leaves no block of the
 *      guard's size below MasterStack: system.md gives the stack's end only for the list at the area's start, below
 *      the stack. Janus's screen and the guard come with sys_crash_screen_set (exceptions, below).
 *    - gbr: MasterStack too, GBR at main (060FFC00), with the master's thread-local block that far above it.
 *    - sr: SGL_START_SR, 000000F0 at main: every interrupt masked, and so from the constructors' end on.
 *    - heap_end: ___janus_sgl_heap_end, a symbol of the link's: SGL_SYSTEM_START, the heap below SGL's system area
 *      (system.md, "The memory map"), in sgl-layout.sx's, and lower in SaturnRingLib's link, whose own heap takes the rest
 *      (srl/sgl.linker, #932).
 *
 *    - intc: SYS_START_INTC_BIOS. SGL writes none of the master's vector number and level registers: what the BIOS, or
 *      the program before slInitSystem, left there stays (system.md, "The on-chip modules' vectors and levels", #536).
 *      A program that asks Janus for a service's interrupt gets Janus's number in that service's register, and gives it
 *      its level. The slave's are Janus's (SGL's are the BIOS's): its functions run as Janus's jobs, on the FRT's ICI.
 *    - frt_clock_div: CPU_FRT_CLOCK_DIV_128. SGL leaves the master's FRC counting the clock / 128 (peripheral.md,
 *      "Several commands in a frame", #948; #1055), and a program may read FRC as SGL's do. Janus's services read the
 *      divisor and stay right, in ticks of 4.8 us in place of 0.3; a program that wants them finer calls
 *      cpu_frt_init(CPU_FRT_CLOCK_DIV_8) after slInitSystem. The slave's stays Janus's. //? The slave's under SGL isn't
 *      measured, nor whether SGL writes the master's or leaves what it finds: slInitSystem writes it here.
 *
 *    The rest is Janus's start, unmeasured on SGL's side or Janus's choice where SGL's differs:
 *
 *    - The start runs on Janus's IP stack (___master_stack) with every interrupt masked, from janus-crt0 to main.
 *      SaturnRingLib's start file, which isn't SGL's, ran on the BIOS's (R15 06001FE4, SR 00000001, system.md):
 *      what a constructor sees of R15 and SR is Janus's.
 *    - main gets argc 0 and argv { NULL } (#499, #567), and its return exits with its value: //? how SGL's start
 *      reaches main and what happens if main returns are not measured (system.md).
 *    - VBR stays 06000000, as SGL leaves it.
 */

#include <stddef.h>
#include <stdint.h>

#include <cpu/frt.h>
#include <cpu/ubc.h>

#include <sys/init.h>

#include "include/sl_def.h"
#include "sgl_layout.h"

// The constructors' priority the end is set at: GCC keeps 0 to 100 for the implementation (its manual, the constructor
// attribute) and janus-c++.x runs a lower number first, so every constructor of the program's own, 101 and up and the
// default ones, finds it set, as kernel/mm/lwram_image.c's LWRAM_IMAGE_PRIORITY does.
#define SGL_START_STACK_END_PRIORITY	100

// main's stack's end (sys/init.h's stack_end): NULL, no guard, until _sgl_master_stack_end_set runs, and after it
// when the program's TransList and MasterStack leave no end.
static const void *_sgl_master_stack_end;

// Janus's heap's end (heap_end above).
extern uint8_t __janus_sgl_heap_end[];

//ok, 09-12-2026
const sys_start_t sys_start = {
	.chips = SYS_START_CHIPS_LEFT,
	.exceptions = SYS_START_EXCEPTIONS_BIOS,
	.intc = SYS_START_INTC_BIOS,
	.stack = &MasterStack,
	.stack_end = &_sgl_master_stack_end,
	.gbr = &MasterStack,
	.sr = SGL_START_SR,
	.heap_end = __janus_sgl_heap_end,
	.frt_clock_div = CPU_FRT_CLOCK_DIV_128
};

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wprio-ctor-dtor"

// From _init (__sys_init, sys/init.h step 6), long before the guard is put anywhere: on the SGL face that is when the
// chips start after sys_crash_screen_set (cpu_ubc.c's __cpu_ubc_init). TransList and MasterStack are initialized data
// by then, the BSS cleared and the data in place (step 2).
//ok, 14-12-2026
static void __attribute__ ((constructor (SGL_START_STACK_END_PRIORITY)))
_sgl_master_stack_end_set(void)
{
	const uintptr_t list = (uintptr_t)TransList;
	const uintptr_t top = (uintptr_t)MasterStack;

	// The list in the system area, below the stack: from the area's start up to MasterStack. Anywhere else system.md
	// gives no end.
	if ((list < SGL_SYSTEM_START) || (list >= top)) {
		return;
	}

	const uintptr_t end = (list + SGL_TRANS_LIST_SIZE + (CPU_UBC_STACK_GUARD_SIZE - 1)) &
	    ~(uintptr_t)(CPU_UBC_STACK_GUARD_SIZE - 1);

	// The guard's block must end at or below the stack's top: past it, it would watch what lies above the stack (the
	// master's thread-local block, at GBR = MasterStack), whose writes are no overflow. A stack with no room above
	// the block trips the guard at main's first write, as an overflow should.
	if ((end + CPU_UBC_STACK_GUARD_SIZE) > top) {
		return;
	}

	_sgl_master_stack_end = (const void *)end;
}

#pragma GCC diagnostic pop
