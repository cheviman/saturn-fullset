/**
 *    Name:         arp_test.c
 *    Description:  Host-side test for Janus's ARP function callback setter: checks that
 *                  arp_function_callback_set clears the whole arp_callback_t from its start, not from
 *                  its ptr field (#187), and that the handler is set.
 *    Version:      0.1.0
 *    Created:      26-11-2026
 *    Modified:     26-11-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// Records the memset arp_function_callback_set makes, so the test checks its range: a static's
// neighbour can't be placed by a test, so the guard after _callback is checked as the range the clear
// writes.
// The name also keeps the compilers from expanding the clear inline, which they do with memset's own name and
// a constant size, leaving no call to record. On libyaul's code the clear runs past _callback, and GCC places
// these records after it: they come out overwritten (calls=0, measured), and the case fails all the same.
static void *g_memset_dst = NULL;
static size_t g_memset_len = 0;
static int g_memset_calls = 0;

static void *arp_test_memset(void *dst, int c, size_t len) {
	g_memset_dst = dst;
	g_memset_len = len;
	g_memset_calls++;
	return memset(dst, c, len);
}

// The SR's interrupt mask as host/cpu/intc.h keeps it.
uint8_t arp_test_sr_mask = 0;

#define memset arp_test_memset

#include "arp.c"

#undef memset

// arp.c's statics are in scope through the include above.

// A handler the test gives to arp_function_callback_set.
static void test_handler(const arp_callback_t *callback) {
	(void)callback;
}

static int g_checks = 0;
static int g_failures = 0;

static void check(const char *case_name, const char *what, bool passed) {
	g_checks++;
	if (passed) {
		printf("PASS %s: %s\n", case_name, what);
	} else {
		printf("FAIL %s: %s\n", case_name, what);
		g_failures++;
	}
}

int main(void) {
	// Fill every byte of _callback with 0xA5 so a clear that misses a byte is seen.
	for (size_t i = 0; i < sizeof(_callback); i++) {
		((uint8_t *)&_callback)[i] = 0xA5;
	}

	// Reset the memset recorder.
	g_memset_dst = NULL;
	g_memset_len = 0;
	g_memset_calls = 0;

	arp_function_callback_set(test_handler);

	// Case 1: callback_cleared: every byte of _callback is 0 after.
	bool all_zero = true;
	for (size_t i = 0; i < sizeof(_callback); i++) {
		if (((uint8_t *)&_callback)[i] != 0x00) {
			all_zero = false;
			break;
		}
	}
	check("callback_cleared", "every byte of _callback is 0 after arp_function_callback_set", all_zero);
	if (!all_zero) {
		printf("     _callback bytes:");
		for (size_t i = 0; i < sizeof(_callback); i++) {
			printf(" %02X", ((uint8_t *)&_callback)[i]);
		}
		printf("\n");
	}

	// Case 2: clear_in_bounds: the memset starts at &_callback and ends at (char *)&_callback +
	// sizeof(_callback), no byte after it.
	bool one_call = (g_memset_calls == 1);
	bool starts_at_callback = (g_memset_dst == (void *)&_callback);
	bool ends_at_callback_end = (g_memset_len == sizeof(_callback));
	bool in_bounds = one_call && starts_at_callback && ends_at_callback_end;
	check("clear_in_bounds", "memset starts at &_callback and covers exactly sizeof(_callback) bytes", in_bounds);
	if (!in_bounds) {
		printf("     calls=%d, dst=%p (expected %p), len=%zu (expected %zu)\n",
		       g_memset_calls, g_memset_dst, (void *)&_callback, g_memset_len, sizeof(_callback));
	}

	// Case 3: handler_set: _handler is the handler given.
	bool handler_ok = (_handler == test_handler);
	check("handler_set", "_handler is the handler given", handler_ok);

	if (g_failures == 0) {
		printf("all %d checks ok\n", g_checks);
	} else {
		printf("%d of %d checks failed\n", g_failures, g_checks);
	}
	return g_failures ? 1 : 0;
}
