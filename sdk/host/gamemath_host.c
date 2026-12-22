/**
 *    Name:         gamemath_host.c
 *    Description:  The SH-2 registers gamemath's results go through, on the PC (#27): the division unit's
 *                  (include/cpu/divu.h) and MACH:MACL (include/cpu/instructions.h)
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <cpu/divu.h>
#include <cpu/instructions.h>

// Given a value: a Mac's linker takes no variable without one from a library.
uint32_t __host_divu_quotient = 0;
uint32_t __host_divu_remainder = 0;
uint64_t __host_mac = 0;
