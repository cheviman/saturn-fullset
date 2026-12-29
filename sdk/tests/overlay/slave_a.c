/**
 *    Name:         slave_a.c
 *    Description:  sdk/tests/overlay's overlay SLAVEA (#1201): a function, a table and a variable that the slave SH-2
 *                  runs and reads. SLAVEA and SLAVEB are the same but for their values, so each sits where the other does.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include "slave_test.h"

const uint32_t slave_a_table[SLAVE_TEST_WORDS] = SLAVE_TEST_TABLE(0xA0000000UL);
uint32_t slave_a_value = 0x0000A5A5UL;

uint32_t
slave_a_code(void)
{
	return 0xAAAA0A0AUL;
}
