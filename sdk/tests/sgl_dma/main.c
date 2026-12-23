/**
 *    Name:         main.c
 *    Description:  slDMACopy's and DMA_ScuMemCopy's cache test (#938): a destination the cache holds is read again,
 *                  through the cache, after each copy; the lines go out over the SCI and sdk/tests/sgl_dma.py reads
 *                  them
 *    Version:      0.1.0
 *    Created:      22-12-2026
 *    Modified:     22-12-2026
 *    Author:       Sebastian Toyos
 *
 *    A DMA writes memory and not the cache (SH7604 Hardware Manual 8.5.2, p. 227). Each case fills the destination,
 *    reads it all so the cache holds it (its last 4 KB, when it is larger), copies other values there and counts the
 *    longwords that aren't the source's: through the cache, and in memory by the cache-through partition, which must
 *    be right in the control too. Two sizes: one purged by its lines and one larger than the cache, counted from its
 *    end, where the lines the cache still holds are (from its start, each miss would put one of them out first).
 *    The SCU's source is in VDP1 VRAM: its DMA goes from one bus to another, not from work RAM-H to itself.
 *
 *    SGL_DMA_CONTROL makes the same copies with Janus's calls, which leave the purge to the program: the cache's count
 *    must not be 0.
 */

#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <sgl.h>

#define SMALL_BYTES		64
#define LARGE_BYTES		8192
#define LONGS(bytes)		((bytes) / sizeof(uint32_t))
#define SOURCE_VALUE(i)		(0xA5000000UL + (i))
#define OLD_VALUE(i)		(0x11000000UL + (i))
/* libsgl's channel and level (system.c, SGL_DMA_CHANNEL and SGL_SCU_DMA_LEVEL). */
#define TEST_DMAC_CHANNEL	0
#define TEST_SCU_LEVEL		0
/* The SCU's source: half of VDP1 VRAM up, past what slInitSystem writes there. */
#define TEST_VDP1_SOURCE	((volatile uint32_t *)VDP1_VRAM(0x40000))

static uint32_t _src[LONGS(LARGE_BYTES)] __aligned(16);
static uint32_t _dst[LONGS(LARGE_BYTES)] __aligned(16);

static void
_dmac_copy(uint32_t bytes)
{
#ifdef SGL_DMA_CONTROL
	cpu_dmac_transfer(TEST_DMAC_CHANNEL, _dst, _src, bytes);
	cpu_dmac_transfer_wait(TEST_DMAC_CHANNEL);
#else
	slDMACopy(_src, _dst, bytes);
	slDMAWait();
#endif
}

static void
_scu_copy(uint32_t bytes)
{
#ifdef SGL_DMA_CONTROL
	scu_dma_transfer(TEST_SCU_LEVEL, _dst, (void *)(uintptr_t)TEST_VDP1_SOURCE, bytes);
	scu_dma_transfer_wait(TEST_SCU_LEVEL);
#else
	DMA_ScuMemCopy(_dst, (void *)(uintptr_t)TEST_VDP1_SOURCE, bytes);
#endif
}

static uint32_t
_wrong(const volatile uint32_t *at, uint32_t longs)
{
	uint32_t wrong = 0;

	for (uint32_t i = longs; i-- > 0;) {
		if (at[i] != SOURCE_VALUE(i)) {
			wrong++;
		}
	}
	return wrong;
}

static void
_case(const char *name, void (*copy)(uint32_t bytes), uint32_t bytes)
{
	const uint32_t longs = LONGS(bytes);
	volatile uint32_t * const cached = _dst;
	const volatile uint32_t * const memory = (const volatile uint32_t *)(CPU_CACHE_THROUGH | (uintptr_t)_dst);

	for (uint32_t i = 0; i < longs; i++) {
		_src[i] = SOURCE_VALUE(i);
		TEST_VDP1_SOURCE[i] = SOURCE_VALUE(i);
		cached[i] = OLD_VALUE(i);
	}
	for (uint32_t i = 0; i < longs; i++) {
		(void)cached[i];
	}
	copy(bytes);

	const uint32_t by_cache = _wrong(cached, longs);
	const uint32_t in_memory = _wrong(memory, longs);

	printf("%s bytes=%lu cache=%lu memory=%lu\n", name, (unsigned long)bytes, (unsigned long)by_cache,
	    (unsigned long)in_memory);
}

int
main(void)
{
	slInitSystem(TV_320x224, NULL, 1);

	_case("dmac", _dmac_copy, SMALL_BYTES);
	_case("dmac", _dmac_copy, LARGE_BYTES);
	_case("scu", _scu_copy, SMALL_BYTES);
	_case("scu", _scu_copy, LARGE_BYTES);
	printf("end\n");

	while (true) {
	}

	return 0;
}
