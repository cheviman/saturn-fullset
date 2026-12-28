/**
 *    Name:         first.c
 *    Description:  cd_first_read's overlay (#1111): a function whose answer main.c knows.
 *    Version:      0.1.0
 *    Created:      28-12-2026
 *    Modified:     28-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

uint32_t first_run(uint32_t x);

uint32_t
first_run(uint32_t x)
{
	return x + 1111;
}
