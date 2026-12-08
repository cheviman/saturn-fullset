/**
 *    Name:         main.c
 *    Description:  sdk/tests/lwram_sections' program (#502, #532): code, read-only data, data and zeroed data
 *                  placed in low work RAM, in the source (janus.x's .lwram.* sections) and by name
 *                  (LOW_WORK_RAM_SECTIONS, zeroed data too), read back by a constructor and by main; each check's
 *                  result goes out through printf over the master's SCI. With LWRAM_SECTIONS_CONTROL nothing is
 *                  placed there (the control).
 *    Version:      0.2.0
 *    Created:      07-12-2026
 *    Modified:     08-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include <janus.h>

#include <mm/lwram.h>

#include "lwram_sections.h"

#ifdef LWRAM_SECTIONS_CONTROL
#define IN_LWRAM(kind, name)
#else
#define IN_LWRAM(kind, name)	__attribute__ ((section (".lwram." kind "." name)))
#endif

// The partition bits, A31-A29 (SH7604 hardware manual, table 8.2, p. 216): an address in any partition is the
// same memory as its cached one.
#define PARTITION_MASK		0xE0000000UL

// Placed in the source. noinline and called through a volatile pointer: a copy LTO inlined into main would run
// from high work RAM and say nothing of low work RAM's.
IN_LWRAM("text", "lwram_sections_add") int __noinline
lwram_sections_add(int a, int b)
{
	return a + b;
}

IN_LWRAM("rodata", "lwram_sections_rodata") const uint32_t lwram_sections_rodata[LWRAM_SECTIONS_WORDS] = {
	LWRAM_SECTIONS_RODATA_0, LWRAM_SECTIONS_RODATA_1, LWRAM_SECTIONS_RODATA_2, LWRAM_SECTIONS_RODATA_3
};

IN_LWRAM("data", "lwram_sections_data") uint32_t lwram_sections_data[LWRAM_SECTIONS_WORDS] = {
	LWRAM_SECTIONS_DATA_0, LWRAM_SECTIONS_DATA_1, LWRAM_SECTIONS_DATA_2, LWRAM_SECTIONS_DATA_3
};

IN_LWRAM("bss", "lwram_sections_bss") uint32_t lwram_sections_bss[LWRAM_SECTIONS_BSS_WORDS];

// Placed by name: plain sections (.text.lwram_sections_by_name_mul, .rodata.lwram_sections_by_name_table) that
// CMakeLists.txt's LOW_WORK_RAM_SECTIONS patterns name.
const int lwram_sections_by_name_table[LWRAM_SECTIONS_TABLE_SIZE] = { LWRAM_SECTIONS_TABLE };

int __noinline
lwram_sections_by_name_mul(int x)
{
	return lwram_sections_by_name_table[x % LWRAM_SECTIONS_TABLE_SIZE] * x;
}

// Zeroed data placed by name (#532): .bss.lwram_sections_by_name_zeroed, which a .bss pattern sends to .lwram.bss,
// zeroed by the loader and in no file.
uint32_t lwram_sections_by_name_zeroed[LWRAM_SECTIONS_ZEROED_WORDS];

// What the constructor saw, in high work RAM: the loader runs at priority 100, before it.
static int _ctor_sum;
static int _ctor_mul;

static int (*volatile _add)(int, int) = lwram_sections_add;
static int (*volatile _mul)(int) = lwram_sections_by_name_mul;

static void __attribute__ ((constructor (101)))
_ctor(void)
{
	_ctor_sum = _add(LWRAM_SECTIONS_ADD_A, LWRAM_SECTIONS_ADD_B);
	_ctor_mul = _mul(LWRAM_SECTIONS_MUL_X);
}

// Before the loader: the data and the zeroed data hold a pattern then, so that what the checks read is what the
// loader wrote, not what the memory held at power on.
void
user_early_init(void)
{
	volatile uint32_t *data = lwram_sections_data;
	volatile uint32_t *bss = lwram_sections_bss;
	volatile uint32_t *zeroed = lwram_sections_by_name_zeroed;

	for (size_t i = 0; i < LWRAM_SECTIONS_WORDS; i++) {
		data[i] = LWRAM_SECTIONS_FILL;
	}

	for (size_t i = 0; i < LWRAM_SECTIONS_BSS_WORDS; i++) {
		bss[i] = LWRAM_SECTIONS_FILL;
	}

	for (size_t i = 0; i < LWRAM_SECTIONS_ZEROED_WORDS; i++) {
		zeroed[i] = LWRAM_SECTIONS_FILL;
	}
}

static bool
_in_lwram(const volatile void *p)
{
	const uintptr_t address = (uintptr_t)p & ~PARTITION_MASK;

	return (address >= LWRAM(0)) && (address < LWRAM(LWRAM_SIZE));
}

static void
_check(const char *name, bool ok, uint32_t value)
{
	printf("lwram_sections: %s %s %08lX\n", name, ok ? "PASS" : "FAIL", (unsigned long)value);
}

int
main(void)
{
	const volatile uint32_t *rodata = lwram_sections_rodata;
	const volatile uint32_t *data = lwram_sections_data;
	const volatile uint32_t *bss = lwram_sections_bss;
	const volatile uint32_t *zeroed = lwram_sections_by_name_zeroed;

	_check("addr_text", _in_lwram((const void *)_add), (uint32_t)(uintptr_t)_add);
	_check("addr_by_name_text", _in_lwram((const void *)_mul), (uint32_t)(uintptr_t)_mul);
	_check("addr_by_name_rodata", _in_lwram(lwram_sections_by_name_table),
	    (uint32_t)(uintptr_t)lwram_sections_by_name_table);
	_check("addr_rodata", _in_lwram(rodata), (uint32_t)(uintptr_t)rodata);
	_check("addr_data", _in_lwram(data), (uint32_t)(uintptr_t)data);
	_check("addr_bss", _in_lwram(bss), (uint32_t)(uintptr_t)bss);
	_check("addr_by_name_bss", _in_lwram(zeroed), (uint32_t)(uintptr_t)zeroed);

	const int sum = _add(LWRAM_SECTIONS_ADD_A, LWRAM_SECTIONS_ADD_B);
	_check("call_text", sum == LWRAM_SECTIONS_ADD_SUM, (uint32_t)sum);
	const int mul = _mul(LWRAM_SECTIONS_MUL_X);
	_check("call_by_name", mul == LWRAM_SECTIONS_MUL_RESULT, (uint32_t)mul);
	_check("ctor", (_ctor_sum == LWRAM_SECTIONS_ADD_SUM) && (_ctor_mul == LWRAM_SECTIONS_MUL_RESULT),
	    (uint32_t)_ctor_mul);

	const uint32_t expected_rodata[LWRAM_SECTIONS_WORDS] = {
		LWRAM_SECTIONS_RODATA_0, LWRAM_SECTIONS_RODATA_1, LWRAM_SECTIONS_RODATA_2, LWRAM_SECTIONS_RODATA_3
	};
	const uint32_t expected_data[LWRAM_SECTIONS_WORDS] = {
		LWRAM_SECTIONS_DATA_0, LWRAM_SECTIONS_DATA_1, LWRAM_SECTIONS_DATA_2, LWRAM_SECTIONS_DATA_3
	};
	bool rodata_ok = true;
	bool data_ok = true;
	uint32_t data_bad = 0;

	for (size_t i = 0; i < LWRAM_SECTIONS_WORDS; i++) {
		rodata_ok = rodata_ok && (rodata[i] == expected_rodata[i]);

		if (data[i] != expected_data[i]) {
			data_ok = false;
			data_bad = data[i];
		}
	}
	_check("rodata", rodata_ok, rodata[0]);
	_check("data", data_ok, data_bad);

	bool bss_ok = true;
	uint32_t bss_bad = 0;

	for (size_t i = 0; i < LWRAM_SECTIONS_BSS_WORDS; i++) {
		if (bss[i] != 0) {
			bss_ok = false;
			bss_bad = bss[i];
		}
	}
	_check("bss_zero", bss_ok, bss_bad);

	bool zeroed_ok = true;
	uint32_t zeroed_bad = 0;

	for (size_t i = 0; i < LWRAM_SECTIONS_ZEROED_WORDS; i++) {
		if (zeroed[i] != 0) {
			zeroed_ok = false;
			zeroed_bad = zeroed[i];
		}
	}
	_check("by_name_bss_zero", zeroed_ok, zeroed_bad);

	// The heap starts after the program's sections there (janus.x's ___lwram_end) and ends at the stack's end.
	extern uint8_t __lwram_end[];
	const uint8_t *block = lwram_malloc(LWRAM_SECTIONS_BLOCK);
	const void *stack_end_address = cpu_dual_master_stack_end_get();
	const uintptr_t stack_end = (uintptr_t)stack_end_address & ~PARTITION_MASK;

	_check("heap", (block != NULL) && ((uintptr_t)block >= (uintptr_t)__lwram_end) &&
	    ((uintptr_t)block + LWRAM_SECTIONS_BLOCK <= stack_end), (uint32_t)(uintptr_t)block);

	printf("lwram_sections: end\n");

	return 0;
}
