/**
 *    Name:         slave_test.h
 *    Description:  What the slave's overlay test (#1201) and its overlays SLAVEA and SLAVEB share.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef SLAVE_TEST_H
#define SLAVE_TEST_H

#include <stdint.h>

// 8 words, two cache lines: enough to be told from the other overlay's, and a small part of the slave's 4 KB.
#define SLAVE_TEST_WORDS		8
#define SLAVE_TEST_TABLE(seed)		{ (seed) + 1, (seed) + 2, (seed) + 3, (seed) + 4, \
					  (seed) + 5, (seed) + 6, (seed) + 7, (seed) + 8 }
// The table's sum: 8 times the seed, and 1 to 8.
#define SLAVE_TEST_SUM(seed)		((uint32_t)(8UL * (seed)) + 36UL)

#define SLAVE_TEST_A_SEED		0xA0000000UL
#define SLAVE_TEST_B_SEED		0xB0000000UL
#define SLAVE_TEST_A_CODE		0xAAAA0A0AUL
#define SLAVE_TEST_B_CODE		0xBBBB0B0BUL
#define SLAVE_TEST_A_VALUE		0x0000A5A5UL

extern const uint32_t slave_a_table[SLAVE_TEST_WORDS];
extern const uint32_t slave_b_table[SLAVE_TEST_WORDS];
extern uint32_t slave_a_value;
extern uint32_t slave_b_value;
extern uint32_t slave_a_code(void);
extern uint32_t slave_b_code(void);

#endif /* SLAVE_TEST_H */
