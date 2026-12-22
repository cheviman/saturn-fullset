/**
 *    Name:         fix16_mat33-internal.h
 *    Description:  What the 3x3 and 4x3 products share (#927): the instructions of a row times a column read where it
 *                  is. Private to gamemath: not installed.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef _JANUS_GAMEMATH_FIX16_MAT33_INTERNAL_H_
#define _JANUS_GAMEMATH_FIX16_MAT33_INTERNAL_H_

/* A row of m0 times a column of m1: three mac.l, whose 64-bit sum's bits 16 to 47 are the element, as
 * fix16_vec3_inline_dot takes them. For an __asm__ whose operands are %[row] and %[column], the pointers mac.l steps by
 * one element, and %[high], a word to work in.
 *
 * m1 lies row by row, so a column's elements are 12 bytes apart, and add #8 brings the pointer to the next one: the
 * matrix needs no transposed copy on the stack, 9 loads and 9 stores that go to memory through a write buffer of one
 * word (SH7604 Hardware Manual 7.11.2, pp.210-211). After the third, 24 back is the next column's first element.
 *
 * Every mac.l stands at a multiple of 4: the SH-2 fetches its instructions two at a time, and the data access of one
 * that stands at the other half meets a fetch in the cache and waits a cycle for it (#75). So the macro starts at the
 * other half, and what stands between two of them is an even number of instructions. The caller puts what it has to do
 * meanwhile between a last mac.l and the reads of MACH and MACL, which wait for the multiplier (table 2.13). */
#define FIX16_MAT33_ASM_COLUMN_MACS \
	"\tclrmac\n" \
	"\tmac.l @%[column]+, @%[row]+\n" \
	"\tadd #8, %[column]\n" \
	"\tmac.l @%[column]+, @%[row]+\n" \
	"\tadd #8, %[column]\n" \
	"\tmac.l @%[column]+, @%[row]+\n"

/* The step to the next column, and the row again from its start. */
#define FIX16_MAT33_ASM_COLUMN_NEXT	"\tadd #-24, %[column]\n"
#define FIX16_MAT33_ASM_ROW_AGAIN	"\tadd #-12, %[row]\n"

#endif /* !_JANUS_GAMEMATH_FIX16_MAT33_INTERNAL_H_ */
