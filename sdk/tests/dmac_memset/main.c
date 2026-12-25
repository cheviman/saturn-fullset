/**
 *    Name:         main.c
 *    Description:  cpu_dmac_memset with every count of bytes from 0 to 100 (#1054): how many bytes each call wrote, in
 *                  work RAM and in color RAM, over the SCI for sdk/tests/dmac_memset.py
 *    Version:      0.1.0
 *    Created:      25-12-2026
 *    Modified:     25-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#define TEST_CHANNEL		0
#define TEST_COUNT_MAX		100
#define TEST_BYTES		(TEST_COUNT_MAX + 28)
/* No byte of the value is the fill, nor the one before it. */
#define TEST_VALUE		0xA1B2C3D4UL
#define TEST_FILL		0x5A
/* A place of color RAM the text's palettes aren't in. */
#define TEST_CRAM		VDP2_CRAM(0x0800)
/* Printed for a call whose bytes aren't the value's. */
#define TEST_WRONG		0xFF

static uint32_t _dst[TEST_BYTES / sizeof(uint32_t)] __aligned(32);

/* How many bytes from the start on no longer are the fill, by the last one; read around the cache, 16 bits at a time as
 * color RAM needs. */
static uint8_t
_written(const volatile uint16_t *memory)
{
	uint32_t written = 0;
	uint8_t bytes[TEST_BYTES];

	for (uint32_t i = 0; i < (TEST_BYTES / sizeof(uint16_t)); i++) {
		const uint16_t word = memory[i];

		bytes[2 * i] = (uint8_t)(word >> 8);
		bytes[(2 * i) + 1] = (uint8_t)word;
	}
	for (uint32_t i = 0; i < TEST_BYTES; i++) {
		if (bytes[i] != TEST_FILL) {
			written = i + 1;
		}
	}
	for (uint32_t i = 0; i < written; i++) {
		if (bytes[i] != (uint8_t)(TEST_VALUE >> (24 - (8 * (i % sizeof(uint32_t)))))) {
			return TEST_WRONG;
		}
	}
	return (uint8_t)written;
}

static void
_counts(const char *name, void *dst, uint32_t step)
{
	volatile uint16_t * const memory = (volatile uint16_t *)(CPU_CACHE_THROUGH | (uintptr_t)dst);

	printf("%s:", name);
	for (uint32_t bytes = 0; bytes <= TEST_COUNT_MAX; bytes += step) {
		for (uint32_t i = 0; i < (TEST_BYTES / sizeof(uint16_t)); i++) {
			memory[i] = (TEST_FILL << 8) | TEST_FILL;
		}
		cpu_dmac_memset(TEST_CHANNEL, dst, TEST_VALUE, bytes);
		printf(" %u", _written(memory));
	}
	printf("\n");
}

int
main(void)
{
	printf("start\n");
	_counts("wram", _dst, 1);
	_counts("wram+4", &_dst[1], 1);
	_counts("cram", (void *)TEST_CRAM, 2);
	printf("end\n");

	while (true) {
	}

	return 0;
}
