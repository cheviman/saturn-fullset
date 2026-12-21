/**
 *    Name:         big.c
 *    Description:  The overlay test's overlay BIG (#905): 4 KB of table, bigger than overlay_too_big's region of 1 KB
 *                  and smaller than overlay_big_fits' of 8 KB.
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>

extern uint32_t big_run(uint32_t x);

// Every entry different, so -fmerge-all-constants has nothing to fold.
#define BIG_ENTRIES	1024

static uint32_t _table[BIG_ENTRIES] = { [0] = 1, [BIG_ENTRIES - 1] = 2 };

uint32_t
big_run(uint32_t x)
{
	return _table[x % BIG_ENTRIES];
}
