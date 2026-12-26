/**
 *    Name:         saroo_ram.c
 *    Description:  The SAROO's 8 MB of RAM beside the RAM cartridge's 4 (#1062), saroo.h: found by the SAROO's ID and a
 *                  write and read back that leaves every word as it was. Apart from saroo.c, so a program that only asks
 *                  for this RAM doesn't link the CD block's switch.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <dram-cart/map.h>
#include <saroo.h>

/* The last longword, and the one at the start and at each address line of the area: A2 to A22. */
#define LAST_OFFSET		(SAROO_RAM_SIZE - sizeof(uint32_t))
#define LINE_FIRST		2
#define LINE_LAST		22
#define PROBE_WORDS		(1 + (LINE_LAST - LINE_FIRST) + 1)
/* An odd constant (2^32 over the golden ratio): times the offset, a different word at each. */
#define PATTERN_MULTIPLIER	0x9E3779B1UL
#define PATTERN_FIRST		0x5A0FA5F0UL

/* Where a write to the area's last longword goes if A23 isn't decoded: the RAM cartridge's last longword, and not the
 * SAROO's own area, which the lower half's would be. */
#define LAST_ADDR		(SAROO_RAM_ADDR + LAST_OFFSET)
#define LAST_WITHOUT_A23	(LAST_ADDR - SAROO_RAM_SIZE)

static bool _there = false;

static uint32_t
_probe_addr(uint32_t i)
{
	return SAROO_RAM_ADDR + ((i == 0) ? 0 : (1UL << (LINE_FIRST + i - 1)));
}

static uint32_t
_pattern(uint32_t i)
{
	return PATTERN_FIRST + (i * PATTERN_MULTIPLIER);
}

/* Whether the area's last longword is a word of its own. The other word is read before it, so the bus holds something
 * else than what was written when the answer is read. */
static bool
_last_holds(void)
{
	const uint32_t other = MEMORY_READ(32, LAST_WITHOUT_A23);
	const uint32_t was = MEMORY_READ(32, LAST_ADDR);

	MEMORY_WRITE(32, LAST_ADDR, ~other);

	const bool apart = (MEMORY_READ(32, LAST_WITHOUT_A23) == other);
	const bool holds = (MEMORY_READ(32, LAST_ADDR) == ~other);

	MEMORY_WRITE(32, LAST_ADDR, was);

	return apart && holds;
}

/* Whether the area holds a pattern a word, all written before any is read: two that are one word give one's value
 * twice. Between them the patterns put both levels on every data line. */
static bool
_holds(void)
{
	uint32_t was[PROBE_WORDS];
	bool holds = true;

	if (!_last_holds()) {
		return false;
	}

	for (uint32_t i = 0; i < PROBE_WORDS; i++) {
		const uint32_t at = _probe_addr(i);

		was[i] = MEMORY_READ(32, at);
	}
	for (uint32_t i = 0; i < PROBE_WORDS; i++) {
		const uint32_t at = _probe_addr(i);

		MEMORY_WRITE(32, at, _pattern(i));
	}
	for (uint32_t i = 0; i < PROBE_WORDS; i++) {
		const uint32_t at = _probe_addr(i);

		holds = holds && (MEMORY_READ(32, at) == _pattern(i));
	}
	for (uint32_t i = 0; i < PROBE_WORDS; i++) {
		const uint32_t at = _probe_addr(i);

		MEMORY_WRITE(32, at, was[i]);
	}

	return holds;
}

bool
saroo_ram_init(void)
{
	_there = false;

	/* Nothing is written on any other cartridge, nor with the slot empty (#1062). */
	if (!saroo_detect()) {
		return false;
	}

	/* dram_cart_init()'s settings, there or not: it takes them back when CS0 isn't a RAM cartridge, and the area is
	 * there all the same. */
	MEMORY_WRITE(32, SCU(ASR0), DRAM_CART_ASR0);
	MEMORY_WRITE(32, SCU(AREF), DRAM_CART_AREF);

	_there = _holds();

	return _there;
}

void *
saroo_ram_area_get(void)
{
	return _there ? (void *)SAROO_RAM_ADDR : NULL;
}

size_t
saroo_ram_size_get(void)
{
	return _there ? SAROO_RAM_SIZE : 0;
}
