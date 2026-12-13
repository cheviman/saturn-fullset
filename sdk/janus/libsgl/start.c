/**
 *    Name:         start.c
 *    Description:  SGL's start (#269, #583): the description Janus's start runs a program on the SGL face with, in
 *                  place of Janus's own, from spec/sgl/system.md (#260, #364)
 *    Version:      0.1.0
 *    Created:      09-12-2026
 *    Modified:     09-12-2026
 *                  13-12-2026 (stack_end left unknown, #663)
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
 *    - stack_end: not given (NULL), so the master has no stack guard on the SGL face, sys_crash_screen_set's
 *      included (#663). //? Where SGL's master stack ends is not in spec/: system.md gives the system area,
 *      SGL_SYSTEM_START to SGL_SYSTEM_END, with TransList at its start and the stack below its end, and not
 *      TransList's size. A guard at the area's start would watch TransList's first bytes, which SGL writes.
 *    - gbr: MasterStack too, GBR at main (060FFC00), with the master's thread-local block that far above it.
 *    - sr: SGL_START_SR, 000000F0 at main: every interrupt masked, and so from the constructors' end on.
 *    - heap_end: SGL_SYSTEM_START, the heap below SGL's system area (system.md, "The memory map").
 *
 *    The rest is Janus's start, unmeasured on SGL's side or Janus's choice where SGL's differs:
 *
 *    - intc: SYS_START_INTC_JANUS. //? What SGL leaves in the master's VCRs and IPRs once slInitSystem has run is not
 *      in spec/ (#536): Janus's numbers and levels, as before #583.
 *    - The start runs on Janus's IP stack (___master_stack) with every interrupt masked, from janus-crt0 to main.
 *      SaturnRingLib's start file, which isn't SGL's, ran on the BIOS's (R15 06001FE4, SR 00000001, system.md):
 *      what a constructor sees of R15 and SR is Janus's.
 *    - main gets argc 0 and argv { NULL } (#499, #567), and its return exits with its value: //? how SGL's start
 *      reaches main and what happens if main returns are not measured (system.md).
 *    - VBR stays 06000000, as SGL leaves it.
 */

#include <stddef.h>

#include <sys/init.h>

#include "include/sl_def.h"
#include "sgl_layout.h"

//ok, 09-12-2026
const sys_start_t sys_start = {
	.chips = SYS_START_CHIPS_LEFT,
	.exceptions = SYS_START_EXCEPTIONS_BIOS,
	.intc = SYS_START_INTC_JANUS,
	.stack = &MasterStack,
	.gbr = &MasterStack,
	.sr = SGL_START_SR,
	.heap_end = (void *)SGL_SYSTEM_START
};
