/**
 *    Name:         frt.h
 *    Description:  Stands in for Janus's cpu/frt.h when flash.h is built on the PC (flash_test): the FRT's count and
 *                  its ticks in 1 ms come from the test's clock, which moves as flash.h reads FRC and reaches the
 *                  flash, so the test sees how long flash.h waits.
 *    Version:      0.1.0
 *    Created:      18-12-2026
 *    Modified:     18-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef FLASH_TEST_CPU_FRT_H
#define FLASH_TEST_CPU_FRT_H

#include <stdint.h>

// FRC, 16 bits, as the test's clock has it now.
uint16_t cpu_frt_count_get(void);

// The ticks of 1 ms at the test's clock and divisor, rounded to the nearest as Janus's are; 0 for an external clock.
uint16_t cpu_frt_count_1ms_get(void);

#endif
