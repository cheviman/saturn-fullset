/**
 *    Name:         host.c
 *    Description:  scu/dma_rules.h on the host (#1154): each rule broken one at a time, with the transfer beside it
 *                  that keeps it. sdk/tests/dma_refused.py builds and runs it.
 *    Version:      0.1.0
 *    Created:      29-12-2026
 *    Modified:     29-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>

#include <scu/dma_rules.h>

/* The addresses, as a program has them: work RAM-H and low work RAM cached, the chips cache-through */
#define HIGH	0x06004000UL
#define LOW	0x00200000UL
#define CART	0x22000000UL
#define CS2	0x25890000UL
#define VDP1	0x25C00000UL
#define VDP2	0x25E00000UL
#define SCU	0x25FE0000UL

#define BIG	SCU_DMA_DIRECT_LEN_MAX_LEVEL_0
#define SMALL	SCU_DMA_DIRECT_LEN_MAX_LEVEL_1_2

static int _bad;

static void
_check(const char *name, scu_dma_refusal_t got, scu_dma_refusal_t expected)
{
	if (got != expected) {
		printf("bad %s: %d, not %d\n", name, (int)got, (int)expected);
		_bad++;
	}
}

int
main(void)
{
	/* The control: what the SCU takes */
	_check("high to VDP2", scu_dma_refusal_get(VDP2, HIGH, 64, BIG), SCU_DMA_REFUSAL_NONE);
	_check("high uncached to VDP1", scu_dma_refusal_get(VDP1, HIGH | 0x20000000UL, 64, BIG), SCU_DMA_REFUSAL_NONE);
	_check("cartridge to VDP1", scu_dma_refusal_get(VDP1, CART, 64, BIG), SCU_DMA_REFUSAL_NONE);
	_check("cartridge to high", scu_dma_refusal_get(HIGH, CART, 64, BIG), SCU_DMA_REFUSAL_NONE);
	_check("CD block to high", scu_dma_refusal_get(HIGH, CS2, 64, BIG), SCU_DMA_REFUSAL_NONE);
	_check("VDP2 to high", scu_dma_refusal_get(HIGH, VDP2, 64, BIG), SCU_DMA_REFUSAL_NONE);
	_check("odd ends", scu_dma_refusal_get(VDP2 + 3, HIGH + 1, 5, BIG), SCU_DMA_REFUSAL_NONE);
	_check("level 0's most", scu_dma_refusal_get(VDP2, CART, BIG, BIG), SCU_DMA_REFUSAL_NONE);
	_check("level 1's most", scu_dma_refusal_get(VDP2, HIGH, SMALL, SMALL), SCU_DMA_REFUSAL_NONE);

	/* One rule broken at a time */
	_check("source in low work RAM", scu_dma_refusal_get(VDP2, LOW, 64, BIG), SCU_DMA_REFUSAL_SOURCE);
	_check("source in low work RAM uncached", scu_dma_refusal_get(VDP2, LOW | 0x20000000UL, 64, BIG),
	    SCU_DMA_REFUSAL_SOURCE);
	_check("source in the SCU's registers", scu_dma_refusal_get(VDP2, SCU, 64, BIG), SCU_DMA_REFUSAL_SOURCE);
	_check("source in the cache's array", scu_dma_refusal_get(VDP2, 0xC0000000UL, 64, BIG), SCU_DMA_REFUSAL_SOURCE);
	_check("source running out of the A-bus", scu_dma_refusal_get(HIGH, 0x258FFFF0UL, 64, BIG),
	    SCU_DMA_REFUSAL_SOURCE);
	_check("destination in low work RAM", scu_dma_refusal_get(LOW, VDP2, 64, BIG), SCU_DMA_REFUSAL_DESTINATION);
	_check("destination in the SCU's registers", scu_dma_refusal_get(SCU, HIGH, 64, BIG),
	    SCU_DMA_REFUSAL_DESTINATION);
	_check("destination running out of the B-bus", scu_dma_refusal_get(0x25FBFFF0UL, HIGH, 64, BIG),
	    SCU_DMA_REFUSAL_DESTINATION);
	_check("destination on the A-bus", scu_dma_refusal_get(CART, HIGH, 64, BIG), SCU_DMA_REFUSAL_DESTINATION_A_BUS);
	_check("work RAM-H to work RAM-H", scu_dma_refusal_get(HIGH + 0x100, HIGH, 64, BIG), SCU_DMA_REFUSAL_SAME_BUS);
	_check("B-bus to B-bus", scu_dma_refusal_get(VDP2, VDP1, 64, BIG), SCU_DMA_REFUSAL_SAME_BUS);
	_check("size 0", scu_dma_refusal_get(VDP2, HIGH, 0, BIG), SCU_DMA_REFUSAL_LENGTH);
	_check("size past level 0's", scu_dma_refusal_get(VDP2, CART, BIG + 1, BIG), SCU_DMA_REFUSAL_LENGTH);
	_check("size past level 1's", scu_dma_refusal_get(VDP2, HIGH, SMALL + 1, SMALL), SCU_DMA_REFUSAL_LENGTH);

	/* The indirect table */
	_check("table on 32 bytes", scu_dma_table_refusal_get(HIGH), SCU_DMA_REFUSAL_NONE);
	_check("table cache-through", scu_dma_table_refusal_get(HIGH | 0x20000000UL), SCU_DMA_REFUSAL_NONE);
	_check("table on 16 bytes", scu_dma_table_refusal_get(HIGH + 16), SCU_DMA_REFUSAL_TABLE_ALIGN);
	_check("table in low work RAM", scu_dma_table_refusal_get(LOW), SCU_DMA_REFUSAL_TABLE);

	printf("dma_rules: %d bad\n", _bad);

	return (_bad == 0) ? 0 : 1;
}
