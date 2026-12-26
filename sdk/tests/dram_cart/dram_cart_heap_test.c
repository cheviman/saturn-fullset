/**
 *    Name:         dram_cart_heap_test.c
 *    Description:  Host-side test of the RAM cartridge's heap with the SAROO's 8 MB (dram_cart_heap_saroo.c, #1062):
 *                  the heap and TLSF as they are, over the PC's memory, with the detections' answers given by the test.
 *                  A case is a run of its own, as the heap is made once: "saroo4" joins the 4 MB cartridge and the 8 in
 *                  one heap, "saroo1" and "saroo0" give the 8 alone, "none4" and "none0" are a console without a SAROO,
 *                  "unasked" one with it whose program didn't ask, and "late" asks once the heap is made.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <dram-cart.h>
#include <saroo.h>

#include <mm/dram_cart_heap.h>

#define MB			0x00100000UL
// The 1 MB cartridge's area ends 1.5 MB before the SAROO's RAM (0x22680000 and 0x22800000, dram-cart.h's map).
#define CART_1M_AT		(2 * MB + MB / 2)

// The 4 MB of the cartridge and, right after them, the SAROO's 8.
static union {
	uint64_t aligned;
	uint8_t bytes[12 * MB];
} _ram;

static size_t _cart_size;
static uint8_t *_cart;
static bool _saroo;
static bool _saroo_found;
static int _looked;
static int _checks;
static int _fails;

size_t
dram_cart_size_get(void)
{
	return _cart_size;
}

void *
dram_cart_area_get(void)
{
	return _cart;
}

bool
saroo_ram_init(void)
{
	_looked++;
	_saroo_found = _saroo;
	return _saroo_found;
}

void *
saroo_ram_area_get(void)
{
	return _saroo_found ? &_ram.bytes[4 * MB] : NULL;
}

size_t
saroo_ram_size_get(void)
{
	return _saroo_found ? (8 * MB) : 0;
}

static void
_check(bool ok, const char *what)
{
	_checks++;
	_fails += ok ? 0 : 1;
	printf("%s: %s\n", ok ? "ok" : "FAILED", what);
}

// Whether the heap gives a block of the bytes, all of it inside [first, last) and writable.
static bool
_gives(size_t bytes, const uint8_t *first, const uint8_t *last)
{
	uint8_t * const block = dram_cart_malloc(bytes);

	if (block == NULL) {
		return false;
	}
	const bool inside = (block >= first) && ((block + bytes) <= last);

	if (inside) {
		memset(block, 0xA5, bytes);
	}
	dram_cart_free(block);
	return inside;
}

int
main(int argc, char **argv)
{
	const char * const name = (argc > 1) ? argv[1] : "";
	uint8_t * const start = _ram.bytes;
	uint8_t * const more = start + (4 * MB);
	uint8_t * const end = start + (12 * MB);
	const char size = (*name == '\0') ? '\0' : name[strlen(name) - 1];

	_saroo = (strncmp(name, "none", 4) != 0);
	_cart_size = (size == '1') ? MB : (size == '0') ? 0 : (4 * MB);
	_cart = (size == '1') ? (start + CART_1M_AT) : (size == '0') ? NULL : start;

	if (strcmp(name, "saroo4") == 0) {
		_check(dram_cart_heap_saroo_add(), "asked: the heap has the SAROO's RAM");
		_check(_gives(11 * MB, start, end), "a block of 11 MB, over both");
	} else if ((strcmp(name, "saroo1") == 0) || (strcmp(name, "saroo0") == 0)) {
		_check(dram_cart_heap_saroo_add(), "asked: the heap has the SAROO's RAM");
		_check(_gives(7 * MB, more, end), "a block of 7 MB in it");
		_check(!_gives(9 * MB, start, end), "and none of 9");
	} else if (strcmp(name, "none4") == 0) {
		_check(!dram_cart_heap_saroo_add(), "asked, with no SAROO: not there");
		_check(_gives(3 * MB, start, more), "the cartridge's heap as always");
		_check(!_gives(5 * MB, start, end), "of 4 MB");
	} else if (strcmp(name, "none0") == 0) {
		_check(!dram_cart_heap_saroo_add(), "asked, with no SAROO: not there");
		_check(!dram_cart_heap_present(), "and no heap");
		_check(dram_cart_malloc(4) == NULL, "nor a block");
	} else if (strcmp(name, "unasked") == 0) {
		_check(_gives(3 * MB, start, more), "a block of 3 MB in the cartridge");
		_check(!_gives(5 * MB, start, end), "none of 5: the SAROO's RAM isn't in the heap");
		_check(_looked == 0, "nor looked for");
	} else if (strcmp(name, "late") == 0) {
		_check(dram_cart_heap_present(), "the heap is made");
		// A release build's answer; a debug one stops on the assert (NDEBUG is this test's, CMakeLists.txt).
		_check(!dram_cart_heap_saroo_add(), "asked late: no");
		_check(_looked == 0, "and nothing looked for");
		_check(_gives(3 * MB, start, more), "the heap still works");
	} else {
		printf("FAILED: no case %s\n", name);
		return 2;
	}
	printf("%s: %d of %d\n", name, _checks - _fails, _checks);
	return (_fails != 0) ? 1 : 0;
}
