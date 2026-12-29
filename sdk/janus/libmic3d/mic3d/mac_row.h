/**
 *    Name:         mac_row.h
 *    Description:  A matrix's rows by one vector, the SH-2's MAC.L doing each row's three products of 32 bits in one
 *                  sum: its high word, or what is left of it without its low 16 bits (#1162)
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The row's pointer goes on to the next three numbers and the vector's stays, so a matrix's rows are as many calls
 *    in a row. gamemath's fix16_vec3_inline_dot gives the middle word of one row; a sum shifted beforehand so that its
 *    high word is the answer needs no shift nor XTRCT after it: MACH has it.
 */

/**
 * @file
 * @brief A matrix's rows by one vector with the SH-2's MAC.L (#1162): the sum's high word, or its middle one.
 */

#ifndef _MIC3D_MAC_ROW_H_
#define _MIC3D_MAC_ROW_H_

#include <stdint.h>

#include <sys/cdefs.h>

#if !defined(__sh__)
static inline int64_t
__mac_row_sum(const int32_t **row, const int32_t *by)
{
	const int32_t * const r = *row;

	*row += 3;

	return ((int64_t)r[0] * by[0]) + ((int64_t)r[1] * by[1]) + ((int64_t)r[2] * by[2]);
}
#endif

/**
 * The high word of a row's three products by a vector, summed in 64 bits. The sum must fit 64 bits.
 *
 * @param row Where the row is; left at the number after its three.
 * @param by The vector's three numbers.
 * @return The sum's upper 32 bits: the sum rounded down by 2^32.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/mac_row.h>
 * extern const int32_t matrix[3][3], vector[3]; // the program's own, the numbers scaled so their sum's high word is it
 * const int32_t *row = matrix[0];
 * const int32_t x = mac_row_high(&row, vector);
 * const int32_t y = mac_row_high(&row, vector);
 * const int32_t z = mac_row_high(&row, vector);
 * @endcode
 */
static inline int32_t __always_inline
mac_row_high(const int32_t **row, const int32_t *by)
{
#if defined(__sh__)
	int32_t high;

	__asm__ volatile ("clrmac\n"
	                  "\tmac.l @%[row]+, @%[by]+\n"
	                  "\tmac.l @%[row]+, @%[by]+\n"
	                  "\tmac.l @%[row]+, @%[by]+\n"
	                  "\tadd #-12, %[by]\n"
	                  "\tsts mach, %[high]"
	    : [high] "=&r" (high), [row] "+r" (*row), [by] "+r" (by)
	    : "m" (*(const int32_t (*)[3])*row), "m" (*(const int32_t (*)[3])by)
	    : "mach", "macl");

	return high;
#else
	return (int32_t)(__mac_row_sum(row, by) >> 32);
#endif
}

/**
 * As mac_row_high, the sum rounded down by 2^16 and kept to 32 bits: of a row and a vector in 16.16, another in 16.16.
 *
 * @param row Where the row is; left at the number after its three.
 * @param by The vector's three numbers.
 * @return The sum's bits 47 to 16.
 *
 * ### Example
 * @code{.c}
 * #include <mic3d/mac_row.h>
 * extern const int32_t matrix[3][3], vector[3]; // the program's own, 16.16
 * const int32_t *row = matrix[0];
 * const int32_t x = mac_row_middle(&row, vector);
 * @endcode
 */
static inline int32_t __always_inline
mac_row_middle(const int32_t **row, const int32_t *by)
{
#if defined(__sh__)
	int32_t middle, high;

	__asm__ volatile ("clrmac\n"
	                  "\tmac.l @%[row]+, @%[by]+\n"
	                  "\tmac.l @%[row]+, @%[by]+\n"
	                  "\tmac.l @%[row]+, @%[by]+\n"
	                  "\tadd #-12, %[by]\n"
	                  "\tsts mach, %[high]\n"
	                  "\tsts macl, %[middle]\n"
	                  "\txtrct %[high], %[middle]"
	    : [middle] "=&r" (middle), [high] "=&r" (high), [row] "+r" (*row), [by] "+r" (by)
	    : "m" (*(const int32_t (*)[3])*row), "m" (*(const int32_t (*)[3])by)
	    : "mach", "macl");

	return middle;
#else
	return (int32_t)(__mac_row_sum(row, by) >> 16);
#endif
}

#endif /* !_MIC3D_MAC_ROW_H_ */
