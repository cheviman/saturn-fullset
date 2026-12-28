/**
 *    Name:         main.c
 *    Description:  sdk/tests/bss_overflow's program (#501): an array of BSS_OVERFLOW_SIZE bytes in .bss, or with
 *                  BSS_OVERFLOW_UNCACHED in the cache-through partition (cpu/cache.h's __uncached), which
 *                  CMakeLists.txt sizes per program, so that one fits in high work RAM and the others run past its end.
 *    Version:      0.3.0
 *    Created:      07-12-2026
 *    Modified:     07-12-2026
 *                  14-12-2026 (0.2.0: BSS_OVERFLOW_HEAP_END, #552's control, a description of its own)
 *                  28-12-2026 (0.3.0: where heap_end is in sys_start, #1129)
 *    Author:       Sebastian Toyos
 */

#include <stddef.h>
#include <stdint.h>

#include <cpu/cache.h>

#if defined(BSS_OVERFLOW_HEAP_END) || defined(BSS_OVERFLOW_SGL_READS)
#include <sys/init.h>
#endif

#ifdef BSS_OVERFLOW_SGL_READS
/* #552: the SGL programs read the heap's end their start description gives and TransList (libsgl's workarea.c)
 * through volatile pointers, so that LTO keeps both objects and their names for nm: unread, sys_start is folded into
 * __sys_init and TransList dropped. */
extern const void *TransList;
volatile uintptr_t bss_overflow_layout[3];
// Where heap_end is in sys_start, for bss_overflow.py: from the compiler, so that a member added to sys_start_t doesn't
// move it under the script (#1129: it read the last word, frt_clock_div's since #1055).
const volatile uint32_t bss_overflow_heap_end_offset = offsetof(sys_start_t, heap_end);
#endif

#ifdef BSS_OVERFLOW_HEAP_END
/* #552's control: the program's own start description, which libsgl.a's start.o (SGL_SYSTEM_START as heap_end)
 * then isn't taken for, with another heap end, as a hand change to start.c would give. Only linked and read with nm,
 * never run. */
const sys_start_t sys_start = {
	.chips = SYS_START_CHIPS_LEFT,
	.heap_end = (void *)BSS_OVERFLOW_HEAP_END
};
#endif

#ifndef BSS_OVERFLOW_SIZE
#error "BSS_OVERFLOW_SIZE: the array's bytes, set by CMakeLists.txt"
#endif

// Not static and written through a volatile pointer, so that neither LTO nor --gc-sections drops the array: the test
// reads its size and address back with nm.
#ifdef BSS_OVERFLOW_UNCACHED
__uncached uint8_t bss_overflow_array[BSS_OVERFLOW_SIZE];
#else
uint8_t bss_overflow_array[BSS_OVERFLOW_SIZE];
#endif

int
main(void)
{
	volatile uint8_t *array = bss_overflow_array;

	array[0] = 1;
	array[BSS_OVERFLOW_SIZE - 1] = 2;
#ifdef BSS_OVERFLOW_SGL_READS
	bss_overflow_layout[0] = (uintptr_t)*(void * const volatile *)&sys_start.heap_end;
	bss_overflow_layout[1] = (uintptr_t)*(const void * const volatile *)&TransList;
	// Read, so that neither LTO nor --gc-sections drops it.
	bss_overflow_layout[2] = bss_overflow_heap_end_offset;
#endif

	return array[0] + array[BSS_OVERFLOW_SIZE - 1];
}
