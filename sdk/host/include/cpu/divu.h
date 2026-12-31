/**
 *    Name:         divu.h
 *    Description:  cpu/divu.h for a build of a game's logic on the PC (#27): the SH-2's division unit in C, with the
 *                  same results, for gamemath
 *    Version:      0.1.1
 *    Created:      21-12-2026
 *    Modified:     31-12-2026 (0.1.1: two negatives whose quotient is exactly 2^31 don't overflow, #519, #1254)
 *                  21-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef HOST_CPU_DIVU_H
#define HOST_CPU_DIVU_H

#include <stdint.h>

#include <sys/cdefs.h>

#include <gamemath/fix16.h>

/* The overflow's quotients (SH7604 Hardware Manual 10.3.3, p.293, OVFIE at 0): past signed 32 bits the positive
 * side's or the negative side's end. */
#define HOST_DIVU_QUOTIENT_MAX		INT32_MAX
#define HOST_DIVU_QUOTIENT_MIN		INT32_MIN

/* The unit's quotient register, DVDNTL, and its remainder, DVDNTH: one unit, as each SH-2 has one. */
extern uint32_t __host_divu_quotient;
extern uint32_t __host_divu_remainder;

static inline void __always_inline
cpu_divu_64_32_set(uint32_t dividendh, uint32_t dividendl, uint32_t divisor)
{
	const int64_t dividend = (int64_t)(((uint64_t)dividendh << 32) | dividendl);
	const int64_t by = (int32_t)divisor;

	/* The unit overflows when the dividend's magnitude in ones' complement (the dividend, or ~dividend when
	 * negative) is 2^31 times the divisor's or more (10.3.3, p.293, as the console runs it, #519): so two negatives
	 * whose quotient is exactly 2^31 don't, and give H'80000000. A divisor of 0 and -2^63 / -1 are among the
	 * overflows. */
	const uint64_t magnitude = (uint64_t)((dividend < 0) ? ~dividend : dividend);
	const uint64_t divisor_magnitude = (uint64_t)((by < 0) ? -by : by);

	if ((by == 0) || (magnitude >= (divisor_magnitude << 31))) {
		/* //? A divisor of 0 overflows too (#519), to a side the manual doesn't give: the dividend's here, as the
		 * native emulator takes it. */
		const int negative = (dividend < 0) != (by < 0);

		__host_divu_quotient = (uint32_t)(negative ? HOST_DIVU_QUOTIENT_MIN : HOST_DIVU_QUOTIENT_MAX);
		/* //? The remainder after an overflow is what the unit had worked out so far (p.293): not worked out here. */
		__host_divu_remainder = 0;
		return;
	}

	__host_divu_quotient = (uint32_t)(dividend / by);
	__host_divu_remainder = (uint32_t)(int32_t)(dividend % by);
}

static inline void __always_inline
cpu_divu_32_32_set(uint32_t dividend, uint32_t divisor)
{
	/* Writing DVDNT extends the dividend's sign into DVDNTH. */
	cpu_divu_64_32_set((uint32_t)-(int32_t)(dividend >> 31), dividend, divisor);
}

static inline void __always_inline
cpu_divu_fix16_split(fix16_t dividend, uint32_t *dh, uint32_t *dl)
{
	/* The dividend times 2^16 in 64 bits: its integer part with the sign, and its fraction on top of the low word. */
	*dh = ((uint32_t)dividend >> 16) | ((dividend < 0) ? 0xFFFF0000U : 0U);
	*dl = (uint32_t)dividend << 16;
}

static inline void __always_inline
cpu_divu_fix16_set(fix16_t dividend, fix16_t divisor)
{
	uint32_t dh;
	uint32_t dl;

	cpu_divu_fix16_split(dividend, &dh, &dl);
	cpu_divu_64_32_set(dh, dl, (uint32_t)divisor);
}

static inline uint32_t __always_inline
cpu_divu_quotient_get(void)
{
	return __host_divu_quotient;
}

static inline uint32_t __always_inline
cpu_divu_remainder_get(void)
{
	return __host_divu_remainder;
}

#endif /* !HOST_CPU_DIVU_H */
