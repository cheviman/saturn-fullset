/**
 *    Name:         check.h
 *    Description:  What a dma_list disc writes to the native emulator's debug port, which sdk/tests/dma_list.py reads:
 *                  "start <disc>", then "ok <check>" or "bad <check> <field>=<value>...", then "end <bad lines>".
 *    Version:      0.1.0
 *    Created:      16-12-2026
 *    Modified:     16-12-2026
 *    Author:       Sebastian Toyos
 */

#ifndef DMA_LIST_CHECK_H
#define DMA_LIST_CHECK_H

#include <stdbool.h>
#include <stdint.h>

/* The byte port the native emulator's --mednafen-debug writes to a file (sdk/tests/isr_setters/main.c's) */
#define MEDNAFEN_DEBUG_PORT (0x22100001UL)

static uint32_t _bad;

static void __unused
_print(const char *text)
{
	while (*text != '\0') {
		*(volatile uint8_t *)MEDNAFEN_DEBUG_PORT = (uint8_t)*text++;
	}
}

static void __unused
_print_hex(uint32_t value, uint32_t digits)
{
	char text[9];

	for (uint32_t i = 0; i < digits; i++) {
		const uint32_t nibble = (value >> ((digits - 1 - i) * 4)) & 0xF;

		text[i] = (char)((nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10));
	}

	text[digits] = '\0';
	_print(text);
}

static void __unused
_print_dec(uint32_t value)
{
	char text[11];
	uint32_t i;
	i = sizeof(text) - 1;
	text[i] = '\0';

	do {
		text[--i] = (char)('0' + (value % 10));
		value /= 10;
	} while (value != 0);

	_print(&text[i]);
}

static void __unused
_check(bool ok, const char *name, const char *field, uint32_t value)
{
	if (ok) {
		_print("ok ");
		_print(name);
		_print("\n");

		return;
	}

	_bad++;

	_print("bad ");
	_print(name);
	_print(" ");
	_print(field);
	_print("=");
	_print_dec(value);
	_print("\n");
}

#endif /* !DMA_LIST_CHECK_H */
