/**
 *    Name:         arp_test.c
 *    Description:  Host-side test for Janus's ARP function callback setter: checks that
 *                  arp_function_callback_set clears the whole arp_callback_t from its start, not from
 *                  its ptr field (#187), and that the handler is set. And that arp_busy_status,
 *                  arp_byte_read and arp_byte_xchg reach only the Comms Link's three registers, with
 *                  the write to OUTPUT as their one write, the acknowledge (#205): the bus they see
 *                  is a model of the card written from Charles MacDonald's "EMS Action Replay Plus
 *                  notes" and "Comms Link hardware notes", which records every access.
 *    Version:      0.2.1
 *    Created:      26-11-2026
 *    Modified:     23-12-2026 (0.2.1: builds with Clang, on macOS too, #979)
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "arp-internal.h"

// The Comms Link's registers as Charles MacDonald's notes give them ($02080001, $02100001 and $02180001
// officially, reached at $22xx0001), not through arp-internal.h's ARP(), OUTPUT, STATUS and INPUT: the
// reference is the notes, not the code under test. No other address belongs to the link; 0x22000001, where
// libyaul's arp_busy_status wrote, is a byte of the cartridge's flash.
#define CARD_OUTPUT  0x22080001UL
#define CARD_STATUS  0x22100001UL
#define CARD_INPUT   0x22180001UL

// The byte the PC has written and the one the Saturn answers with: two values with no bit pattern in common
// with each other or with the status register's 0xFE/0xFF, so one taken for another is seen.
#define TEST_BYTE_INPUT  0x5A
#define TEST_BYTE_OUTPUT 0xC3

// The registers are bytes: every access of the link is 8 bits wide.
#define ACCESS_WIDTH 8

// The accesses kept in the record. A case makes three at the most; one past the array is counted, not kept.
#define ACCESS_MAX 32

struct arp_test_access {
	bool write;
	int width;
	uint32_t addr;
	uint32_t value;
};

static struct arp_test_access g_accesses[ACCESS_MAX];
static int g_access_count = 0;

// The card: its flag (STATUS's bit 0: the PC wrote a byte the Saturn has not answered), the PC's byte and the
// last byte the Saturn wrote.
static bool g_card_flag = false;
static uint8_t g_card_input = 0;
static uint8_t g_card_output = 0;

// An access to any other address, over all the cases: the first one is kept to print.
static bool g_stray_address_found = false;
static uint32_t g_stray_address = 0;

static void card_reset(bool flag, uint8_t input) {
	g_card_flag = flag;
	g_card_input = input;
	g_card_output = 0;
	g_access_count = 0;
	memset(g_accesses, 0, sizeof(g_accesses));
}

static void record_access(bool write, int width, uint32_t addr, uint32_t value) {
	if (g_access_count < ACCESS_MAX) {
		g_accesses[g_access_count].write = write;
		g_accesses[g_access_count].width = width;
		g_accesses[g_access_count].addr = addr;
		g_accesses[g_access_count].value = value;
	}
	g_access_count++;

	if (addr != CARD_OUTPUT && addr != CARD_STATUS && addr != CARD_INPUT) {
		if (!g_stray_address_found) {
			g_stray_address_found = true;
			g_stray_address = addr;
		}
	}
}

// A read changes nothing on the card (the notes' table of the flags: "Saturn data port access, Read: no
// effect"). STATUS's other seven bits read 1.
uint8_t arp_test_bus_read(int width, uint32_t addr) {
	record_access(false, width, addr, 0);
	if (addr == CARD_STATUS) {
		return 0xFE | (g_card_flag ? 1 : 0);
	}
	if (addr == CARD_INPUT) {
		return g_card_input;
	}
	return 0xFF;
}

// The write to OUTPUT is the acknowledge: the cartridge raises ACK and the card latches the byte and clears
// its flag on that edge. A write anywhere else does nothing to the card.
void arp_test_bus_write(int width, uint32_t addr, uint32_t value) {
	record_access(true, width, addr, value);
	if (addr == CARD_OUTPUT) {
		g_card_output = (uint8_t)(value & 0xFF);
		g_card_flag = false;
	}
}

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

// Provide a no-op for __builtin_unreachable, which MSVC does not define and arp.c uses in its
// default case. The function is never reached in the test's cases. GCC and Clang have it, and Clang refuses a definition.
#if defined(_MSC_VER) && !defined(__clang__)
void __builtin_unreachable(void) {
	(void)0;
}
#endif

// arp.c casts uint32_t to void* and vice versa, which MSVC warns about on 64-bit. Suppress these
// for the included arp.c only.
#pragma warning(push)
#pragma warning(disable: 4312)
#pragma warning(disable: 4311)

// macOS's string.h makes memset a macro.
#undef memset
#define memset arp_test_memset

#include "arp.c"

#undef memset

#pragma warning(pop)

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

	// ---- #205: the Comms Link's handshake ----

	// Case 4: busy_when_no_byte: with the card's flag at 0 the status is read once and that is all.
	card_reset(false, 0);
	bool busy_result = arp_busy_status();
	bool busy_one_access = (g_access_count == 1);
	bool busy_read_status = (g_access_count == 1 &&
	                          !g_accesses[0].write &&
	                          g_accesses[0].width == ACCESS_WIDTH &&
	                          g_accesses[0].addr == CARD_STATUS);
	bool busy_passed = busy_result && busy_one_access && busy_read_status;
	check("busy_when_no_byte", "arp_busy_status returns true with no byte, one read of CARD_STATUS", busy_passed);
	if (!busy_passed) {
		printf("     busy_result=%d, access_count=%d", busy_result, g_access_count);
		if (g_access_count > 0) {
			printf(", access[0]: write=%d width=%d addr=0x%08X",
			       g_accesses[0].write, g_accesses[0].width, g_accesses[0].addr);
		}
		printf("\n");
	}

	// Case 5: ready_makes_no_write: with a byte waiting, reading the status is still all. libyaul's code
	// writes 0x00 to 0x22000001 here.
	card_reset(true, TEST_BYTE_INPUT);
	bool ready_result = arp_busy_status();
	bool ready_one_access = (g_access_count == 1);
	bool ready_read_status = (g_access_count == 1 &&
	                           !g_accesses[0].write &&
	                           g_accesses[0].width == ACCESS_WIDTH &&
	                           g_accesses[0].addr == CARD_STATUS);
	bool ready_no_write = true;
	for (int i = 0; i < g_access_count; i++) {
		if (g_accesses[i].write) {
			ready_no_write = false;
			break;
		}
	}
	bool ready_passed = (!ready_result) && ready_one_access && ready_read_status && ready_no_write;
	check("ready_makes_no_write", "arp_busy_status returns false with byte, one read of CARD_STATUS, no write", ready_passed);
	if (!ready_passed) {
		printf("     ready_result=%d, access_count=%d", ready_result, g_access_count);
		for (int i = 0; i < g_access_count; i++) {
			if (g_accesses[i].write) {
				printf(", write: addr=0x%08X width=%d value=0x%08X",
				       g_accesses[i].addr, g_accesses[i].width, g_accesses[i].value);
			}
		}
		printf("\n");
	}

	// Case 6: xchg_acknowledges_on_output: the Saturn's routine of the notes: read the status until it is 1,
	// read the byte, write the byte.
	card_reset(true, TEST_BYTE_INPUT);
	uint8_t xchg_result = arp_byte_xchg(TEST_BYTE_OUTPUT);
	bool xchg_return = (xchg_result == TEST_BYTE_INPUT);
	bool xchg_three_accesses = (g_access_count == 3);
	bool xchg_seq_ok = xchg_three_accesses &&
	                    !g_accesses[0].write &&
	                    g_accesses[0].width == ACCESS_WIDTH &&
	                    g_accesses[0].addr == CARD_STATUS &&
	                    !g_accesses[1].write &&
	                    g_accesses[1].width == ACCESS_WIDTH &&
	                    g_accesses[1].addr == CARD_INPUT &&
	                    g_accesses[2].write &&
	                    g_accesses[2].width == ACCESS_WIDTH &&
	                    g_accesses[2].addr == CARD_OUTPUT &&
	                    g_accesses[2].value == TEST_BYTE_OUTPUT;
	bool xchg_flag_cleared = (!g_card_flag);
	bool xchg_output_set = (g_card_output == TEST_BYTE_OUTPUT);
	bool xchg_passed = xchg_return && xchg_three_accesses && xchg_seq_ok && xchg_flag_cleared && xchg_output_set;
	check("xchg_acknowledges_on_output", "arp_byte_xchg returns input, 3 accesses in order, flag cleared, output set", xchg_passed);
	if (!xchg_passed) {
		printf("     xchg_result=0x%02X, access_count=%d", xchg_result, g_access_count);
		for (int i = 0; i < g_access_count && i < ACCESS_MAX; i++) {
			printf("\n     access[%d]: %s width=%d addr=0x%08X value=0x%08X",
			       i, g_accesses[i].write ? "write" : "read",
			       g_accesses[i].width, g_accesses[i].addr, g_accesses[i].value);
		}
		printf("\n     flag=%d, output=0x%02X", g_card_flag, g_card_output);
		printf("\n");
	}

	// Case 7: read_acknowledges_on_output: the byte read is the one sent back, which acknowledges it.
	card_reset(true, TEST_BYTE_INPUT);
	uint8_t read_result = arp_byte_read();
	bool read_return = (read_result == TEST_BYTE_INPUT);
	bool read_three_accesses = (g_access_count == 3);
	bool read_seq_ok = read_three_accesses &&
	                   !g_accesses[0].write &&
	                   g_accesses[0].width == ACCESS_WIDTH &&
	                   g_accesses[0].addr == CARD_STATUS &&
	                   !g_accesses[1].write &&
	                   g_accesses[1].width == ACCESS_WIDTH &&
	                   g_accesses[1].addr == CARD_INPUT &&
	                   g_accesses[2].write &&
	                   g_accesses[2].width == ACCESS_WIDTH &&
	                   g_accesses[2].addr == CARD_OUTPUT &&
	                   g_accesses[2].value == TEST_BYTE_INPUT;
	bool read_flag_cleared = (!g_card_flag);
	bool read_passed = read_return && read_three_accesses && read_seq_ok && read_flag_cleared;
	check("read_acknowledges_on_output", "arp_byte_read returns input, 3 accesses in order, flag cleared", read_passed);
	if (!read_passed) {
		printf("     read_result=0x%02X, access_count=%d", read_result, g_access_count);
		for (int i = 0; i < g_access_count && i < ACCESS_MAX; i++) {
			printf("\n     access[%d]: %s width=%d addr=0x%08X value=0x%08X",
			       i, g_accesses[i].write ? "write" : "read",
			       g_accesses[i].width, g_accesses[i].addr, g_accesses[i].value);
		}
		printf("\n     flag=%d", g_card_flag);
		printf("\n");
	}

	// Case 8: only_the_three_registers: over the four cases above.
	bool only_regs_passed = !g_stray_address_found;
	check("only_the_three_registers", "all accesses go to CARD_OUTPUT, CARD_STATUS or CARD_INPUT", only_regs_passed);
	if (!only_regs_passed) {
		printf("     stray address: 0x%08X\n", g_stray_address);
	}

	if (g_failures == 0) {
		printf("all %d checks ok\n", g_checks);
	} else {
		printf("%d of %d checks failed\n", g_failures, g_checks);
	}
	return g_failures ? 1 : 0;
}
