/**
 *    Name:         start.c
 *    Description:  Janus's own start's description (#583): every option 0, what __sys_init did before it had options
 *    Version:      0.1.1
 *    Created:      09-12-2026
 *    Modified:     25-12-2026 (0.1.1: frt_clock_div, #1055)
 *    Author:       Sebastian Toyos
 *
 *    A member of libjanus.a of its own, not in init.o: ld takes an archive member only for a symbol still undefined
 *    when it reads the archive, so a program's own sys_start, or a library's read before libjanus.a (libsgl's, first in
 *    sgl-main.specs' group), takes its place, and this one is linked only by a program that has none.
 */

#include <cpu/frt.h>

#include <sys/init.h>

//ok, 09-12-2026
const sys_start_t sys_start = {
    .chips      = SYS_START_CHIPS_STARTED,
    .exceptions = SYS_START_EXCEPTIONS_SCREEN,
    .intc       = SYS_START_INTC_JANUS,
    .stack      = NULL,
    .gbr        = NULL,
    .sr         = SYS_START_SR_UNMASKED,
    .heap_end   = NULL,
    .frt_clock_div = CPU_FRT_CLOCK_DIV_8
};
