/**
 *    Name:         main.c
 *    Description:  sdk/tests/bss_overflow's program (#501): an array of BSS_OVERFLOW_SIZE bytes in .bss, or with
 *                  BSS_OVERFLOW_UNCACHED in the cache-through partition (cpu/cache.h's __uncached), which
 *                  CMakeLists.txt sizes per program, so that one fits in high work RAM and the others run past its end.
 *    Version:      0.1.0
 *    Created:      07-12-2026
 *    Modified:     07-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

#include <cpu/cache.h>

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

	return array[0] + array[BSS_OVERFLOW_SIZE - 1];
}
