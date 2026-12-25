/**
 *    Name:         main.c
 *    Description:  slDMACopy's and DMA_ScuMemCopy's record replayed on libsgl: which of the cache's old values are
 *                  left after each copy (#938, #981, records/dma_purge.txt) and how many bytes slDMACopy writes
 *                  (#1042, records/dma_count.txt); the numbers go out over the SCI and sdk/tests/sgl_dma.py compares
 *                  them with the records
 *    Version:      0.2.0
 *    Created:      22-12-2026
 *    Modified:     25-12-2026 (0.2.0: the two records, in their own order, #981 and #1042)
 *    Author:       Sebastian Toyos
 *
 *    A DMA writes memory and not the cache (SH7604 Hardware Manual 8.5.2, p. 227). Each case is the record's: the
 *    destination (its first and last 512 bytes, all of it when shorter), the 4 lines after its end and a 512-byte block
 *    that has nothing to do with the copy, the witness, hold old values and are read through the cache; the lines after
 *    and the witness are then changed in memory alone, by cache-through writes. What is printed counts longwords that
 *    still read old: at the copy's return and at its end (slDMAWait, or the SCU's level 0 at rest in DSTA).
 *
 *    The controls: SGL_DMA_CONTROL_NOPURGE makes slDMACopy's copies with Janus's call, which leaves the purge to the
 *    program, SGL_DMA_CONTROL_ROUNDED gives it the count rounded down to a multiple of 4, and SGL_DMA_CONTROL_SCUPURGE
 *    purges after DMA_ScuMemCopy.
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <sgl.h>

#define LONGS(bytes)		((bytes) / sizeof(uint32_t))
#define UNCACHED(p)		((volatile uint32_t *)(CPU_CACHE_THROUGH | (uintptr_t)(p)))

/* The record's sizes, each twice, and its blocks. */
#define SIZE_MAX_BYTES		32768
#define TIMES			2
#define END_BYTES		512
#define AFTER_BYTES		(4 * CPU_CACHE_LINE_SIZE)
#define WITNESS_BYTES		512
#define CACHE_ENTRIES_BYTES	CPU_CACHE_WAY_SIZE

/* SR's I3-I0 with every interrupt but the NMI held (SH7604 Hardware Manual 2.1.2, p. 16). */
#define MASK_ALL		15

#define SOURCE_VALUE(i)		(0xA5000000UL + (i))
#define OLD_VALUE(i)		(0x11000000UL + (i))
#define CHANGED_VALUE(i)	(0x22000000UL + (i))

/* The SCU's sources: half of each VRAM up, past what slInitSystem writes there. */
#define SOURCE_VDP1		UNCACHED(VDP1_VRAM(0x40000))
#define SOURCE_VDP2		UNCACHED(VDP2_VRAM_ADDR(2, 0x00000))
/* libsgl's DMAC channel and SCU level (system.c, SGL_DMA_CHANNEL and SGL_SCU_DMA_LEVEL). */
#define TEST_DMAC_CHANNEL	0
#define TEST_SCU_LEVEL		0

/* dma_count.txt: every count from 0 to 100, the destination filled with 5A, the source 00, 01, 02 and so on; and the
 * color RAM it wrote. */
#define COUNT_MAX		100
#define COUNT_FILL		0x5A
#define COUNT_SPARE		28
#define COUNT_CRAM		0x25F00800UL
/* Printed for a copy whose bytes aren't the source's. */
#define COUNT_WRONG		0xFF

typedef enum {
	COPY_DMAC,
	COPY_SCU,
	COPY_LOOP,
	COPY_LOOP_PURGE
} copy_t;

/* The destination and what follows it fill the cache's entries from the first; the witness is in the ways' second half,
 * so that no entry holds more of these blocks than its 4 ways. */
static uint32_t _dst[LONGS(SIZE_MAX_BYTES + AFTER_BYTES)] __aligned(CACHE_ENTRIES_BYTES);
static uint32_t _witnesses[LONGS(CACHE_ENTRIES_BYTES)] __aligned(CACHE_ENTRIES_BYTES);
static uint32_t _src[LONGS(SIZE_MAX_BYTES)] __aligned(32);

static uint8_t _count_dst[COUNT_MAX + COUNT_SPARE + 4] __aligned(32);
static uint8_t _count_src[COUNT_MAX + 8] __aligned(32);

static void
_dmac_copy(void *src, void *dst, uint32_t bytes)
{
#if defined(SGL_DMA_CONTROL_NOPURGE)
	cpu_dmac_transfer(TEST_DMAC_CHANNEL, dst, src, bytes);
#elif defined(SGL_DMA_CONTROL_ROUNDED)
	slDMACopy(src, dst, bytes & ~3UL);
#else
	slDMACopy(src, dst, bytes);
#endif
}

static void
_copy(copy_t copy, volatile uint32_t *src, uint32_t bytes)
{
	switch (copy) {
	case COPY_DMAC:
		_dmac_copy((void *)(uintptr_t)src, _dst, bytes);
		break;
	case COPY_SCU:
		DMA_ScuMemCopy(_dst, (void *)(uintptr_t)src, bytes);
#ifdef SGL_DMA_CONTROL_SCUPURGE
		cpu_cache_purge();
#endif
		break;
	case COPY_LOOP:
	case COPY_LOOP_PURGE:
		for (uint32_t i = 0; i < LONGS(bytes); i++) {
			UNCACHED(_dst)[i] = src[i];
		}
		if (copy == COPY_LOOP_PURGE) {
			cpu_cache_purge();
		}
		break;
	}
}

static void
_copy_wait(copy_t copy)
{
	if (copy == COPY_DMAC) {
		slDMAWait();
	} else if (copy == COPY_SCU) {
		while (scu_dma_level_busy(TEST_SCU_LEVEL) != 0) {
		}
	}
}

/* How many of the longwords from first to last, not included, still read old. */
static uint32_t
_old(const volatile uint32_t *at, uint32_t first, uint32_t last)
{
	uint32_t old = 0;

	for (uint32_t i = first; i < last; i++) {
		if (at[i] == OLD_VALUE(i)) {
			old++;
		}
	}
	return old;
}

/* The destination's first and last 512 bytes through the cache, all of it when it is shorter; 512 bytes are both, and
 * counted twice, as the record has them. */
static uint32_t
_old_ends(uint32_t longs)
{
	if (longs < LONGS(END_BYTES)) {
		return _old(_dst, 0, longs);
	}
	return _old(_dst, 0, LONGS(END_BYTES)) + _old(_dst, longs - LONGS(END_BYTES), longs);
}

static void
_fill(volatile uint32_t *at, uint32_t first, uint32_t last, uint32_t value)
{
	for (uint32_t i = first; i < last; i++) {
		at[i] = value + i;
	}
}

static void
_purge_case(uint32_t part, copy_t copy, volatile uint32_t *src, uint32_t bytes, bool second)
{
	const uint32_t longs = LONGS(bytes);
	const uint32_t end = longs + LONGS(AFTER_BYTES);
	uint32_t * const witness2 = _witnesses;
	uint32_t * const witness = &_witnesses[LONGS(WITNESS_BYTES)];
	uint32_t second_old = 0;
	uint32_t second_end = 0;
	/* No interrupt inside a case: the frame's work would push lines of its own into the cache. */
	const uint8_t mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);
	_copy_wait(copy);
	_fill(src, 0, longs, SOURCE_VALUE(0));
	_fill(UNCACHED(_dst), 0, end, OLD_VALUE(0));
	_fill(UNCACHED(witness), 0, LONGS(WITNESS_BYTES), OLD_VALUE(0));
	_fill(UNCACHED(witness2), 0, LONGS(WITNESS_BYTES), OLD_VALUE(0));
	cpu_cache_purge();

	const uint32_t cached = _old_ends(longs);
	(void)_old(_dst, longs, end);
	(void)_old(witness, 0, LONGS(WITNESS_BYTES));
	_fill(UNCACHED(_dst), longs, end, CHANGED_VALUE(0));
	_fill(UNCACHED(witness), 0, LONGS(WITNESS_BYTES), CHANGED_VALUE(0));
	const uint32_t cached_after = _old(_dst, longs, end);
	const uint32_t cached_witness = _old(witness, 0, LONGS(WITNESS_BYTES));

	_copy(copy, src, bytes);

	const uint32_t memory = _old(UNCACHED(_dst), 0, longs);
	const uint32_t cache = _old_ends(longs);
	const uint32_t witness_old = _old(witness, 0, LONGS(WITNESS_BYTES));

	if (second) {
		(void)_old(witness2, 0, LONGS(WITNESS_BYTES));
		_fill(UNCACHED(witness2), 0, LONGS(WITNESS_BYTES), CHANGED_VALUE(0));
		second_old = _old(witness2, 0, LONGS(WITNESS_BYTES));
	}

	_copy_wait(copy);

	if (second) {
		second_end = _old(witness2, 0, LONGS(WITNESS_BYTES));
	}

	const uint32_t end_memory = _old(UNCACHED(_dst), 0, longs);
	const uint32_t end_cache = _old_ends(longs);
	const uint32_t end_witness = _old(witness, 0, LONGS(WITNESS_BYTES));
	const uint32_t end_after = _old(_dst, longs, end);

	cpu_intc_mask_set(mask);
	printf("purge %lu:", (unsigned long)part);
	if (second) {
		printf(" %lu %lu", (unsigned long)second_old, (unsigned long)second_end);
	}
	printf(" %lu %lu %lu %lu %lu %lu %lu %lu %lu %lu %lu\n", (unsigned long)bytes, (unsigned long)cached,
	    (unsigned long)cached_after, (unsigned long)cached_witness, (unsigned long)memory, (unsigned long)cache,
	    (unsigned long)witness_old, (unsigned long)end_memory, (unsigned long)end_cache, (unsigned long)end_witness,
	    (unsigned long)end_after);
}

static void
_purge_part(uint32_t part, copy_t copy, volatile uint32_t *src, bool second)
{
	static const uint16_t sizes[] = { 16, 64, 512, 1024, 8192, SIZE_MAX_BYTES };

	for (uint32_t i = 0; i < (TIMES * (sizeof(sizes) / sizeof(sizes[0]))); i++) {
		_purge_case(part, copy, src, sizes[i % (sizeof(sizes) / sizeof(sizes[0]))], second);
	}
}

/* How many bytes from the destination's start on no longer are the fill, by its last one, or COUNT_WRONG when one of
 * them isn't the source's: the destination read around the cache, 16 bits at a time as color RAM needs. */
static uint8_t
_written(const volatile uint16_t *dst, const uint8_t *src)
{
	uint32_t written = 0;
	uint8_t bytes[COUNT_MAX + COUNT_SPARE];

	for (uint32_t i = 0; i < (sizeof(bytes) / sizeof(uint16_t)); i++) {
		const uint16_t word = dst[i];

		bytes[2 * i] = (uint8_t)(word >> 8);
		bytes[(2 * i) + 1] = (uint8_t)word;
	}
	for (uint32_t i = 0; i < sizeof(bytes); i++) {
		if (bytes[i] != COUNT_FILL) {
			written = i + 1;
		}
	}
	for (uint32_t i = 0; i < written; i++) {
		if (bytes[i] != src[i]) {
			return COUNT_WRONG;
		}
	}
	return (uint8_t)written;
}

static void
_count_part(uint32_t part, void *dst, uint8_t *src, uint32_t step)
{
	volatile uint16_t * const memory = (volatile uint16_t *)(CPU_CACHE_THROUGH | (uintptr_t)dst);

	printf("count %lu: ", (unsigned long)part);
	for (uint32_t bytes = 0; bytes <= COUNT_MAX; bytes += step) {
		for (uint32_t i = 0; i < ((COUNT_MAX + COUNT_SPARE) / sizeof(uint16_t)); i++) {
			memory[i] = (COUNT_FILL << 8) | COUNT_FILL;
		}
		_dmac_copy(src, dst, bytes);
		slDMAWait();
		printf("%02X", _written(memory, src));
	}
	printf("\n");
}

int
main(void)
{
	slInitSystem(TV_320x224, NULL, 1);

	/* In dma_count.txt's order. */
	for (uint32_t i = 0; i < sizeof(_count_src); i++) {
		_count_src[i] = (uint8_t)i;
	}
	_count_part(0, _count_dst, _count_src, 1);
	_count_part(1, &_count_dst[4], &_count_src[8], 1);
	_count_part(2, (void *)COUNT_CRAM, _count_src, 2);

	/* In dma_purge.txt's order. */
	_purge_part(0, COPY_DMAC, UNCACHED(_src), false);
	_purge_part(1, COPY_DMAC, UNCACHED(_src), true);
	_purge_part(2, COPY_SCU, SOURCE_VDP2, false);
	_purge_part(3, COPY_SCU, SOURCE_VDP1, false);
	_purge_part(4, COPY_SCU, UNCACHED(_src), false);
	_purge_part(5, COPY_LOOP, SOURCE_VDP2, false);
	_purge_part(6, COPY_LOOP, UNCACHED(_src), false);
	_purge_part(7, COPY_LOOP_PURGE, UNCACHED(_src), false);
	printf("end\n");

	while (true) {
	}

	return 0;
}
