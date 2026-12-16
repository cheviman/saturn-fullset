/**
 *    Name:         dram_cart_test.c
 *    Description:  Host-side test of Janus's RAM cartridge detection (dram-cart.c, #29): a modelled A-bus and SCU
 *                  register pair stand in for the hardware so dram_cart_init() runs on the PC. Checks that a 4 MB
 *                  cartridge (the SAROO's default ID 5CH) and a 1 MB mirrored cartridge (ID 5AH) are detected with
 *                  the right size and base address, that no cartridge restores the SCU registers, and that the A-bus
 *                  settings dram-cart.c writes have CS0's and CS1's external wait bits on (A0EWT, #29).
 *    Version:      0.1.1
 *    Created:      08-12-2026
 *    Modified:     16-12-2026 (0.1.1: the file ends with a newline: clang stopped on -Wnewline-eof under -pedantic
 *                  -Werror, #606), 08-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <dram-cart.h>

// --- Modelled hardware ---

// The cartridge kinds _cart_insert() takes. CART_NONE has no DRAM: any access to it fails the test.
enum cart_kind {
	CART_NONE,
	CART_1M,
	CART_4M
};

// The SCU registers dram-cart.c names, at the addresses host/scu/map.h gives them (scu/map.h's ASR0 and AREF).
#define ASR0_ADDR		0x25FE00B0UL
#define AREF_ADDR		0x25FE00B8UL

// The values the test puts in ASR0 and AREF before dram_cart_init(), so a "no cartridge" case can tell whether the
// values were put back.
#define ASR0_BEFORE		0x0BADF00DUL
#define AREF_BEFORE		0x00000001UL

// The A-bus wait bits dram-cart.c must leave on. A0EWT is CS0's external wait significant bit, SCU User's Manual
// p.13 Figure 1.20 item 4 (bit 28); A1EWT is CS1's, p.64 (bit 12).
#define A0EWT			(1UL << 28)
#define A1EWT			(1UL << 12)

// The cartridge's DRAM window, CS0 0x22400000..0x227FFFFF (dram-cart/map.h's DRAM(t, b, x) at t=0, b=0..3).
#define DRAM_BASE		0x22400000UL
#define DRAM_WORDS		(0x00400000UL / 4)	// 4 MB as 32-bit words, one array for both kinds.

// The cartridge ID register, CS1(ID) = CS1(0x00FFFFFF) (dram-cart/map.h).
#define ID_ADDR			0x24FFFFFFUL

// The A-bus "dummy" area dram_cart_init() writes before anything else (dram-cart/map.h's UNKNOWN).
#define DUMMY_ADDR		0x257EFFFEUL

static int _fails = 0;
static int _checks = 0;

static enum cart_kind _kind;
static uint32_t _id_byte;
static uint32_t _asr0;
static uint32_t _aref;
static uint32_t _dram[DRAM_WORDS];

// The word a 32-bit DRAM access lands in. CART_4M is one flat 4 MB; CART_1M is two 512 KB chips, each mirrored four
// times in its 2 MB (chip = (address - DRAM_BASE) >> 21, offset within the chip = (address - DRAM_BASE) & 0x7FFFF).
static uint32_t
_dram_word(unsigned long address)
{
	const unsigned long offset = address - DRAM_BASE;

	if (_kind == CART_1M) {
		const unsigned long chip = (offset >> 21) & 1UL;

		return chip * (0x00080000UL / 4) + ((offset & 0x0007FFFFUL) / 4);
	}

	return offset / 4;
}

// A DRAM access with no cartridge: dram-cart.c must not reach here, so the test fails.
static void
_dram_unexpected(unsigned long address)
{
	printf("FAILED: DRAM access with no cartridge at 0x%lX\n", address);
	_fails++;
}

// An access the model has nothing at: dram-cart.c reached an address or a width it shouldn't, so the test fails.
static void
_unmodelled(unsigned width, unsigned long address)
{
	printf("FAILED: unmodelled access %u 0x%lX\n", width, address);
	_fails++;
}

// --- The bus host/scu/map.h sends every access to ---

uint8_t
host_bus_read8(unsigned long address)
{
	if (address == ID_ADDR) {
		return (uint8_t)_id_byte;
	}

	_unmodelled(8, address);

	return 0;
}

uint16_t
host_bus_read16(unsigned long address)
{
	_unmodelled(16, address);

	return 0;
}

uint32_t
host_bus_read32(unsigned long address)
{
	if (address == ASR0_ADDR) {
		return _asr0;
	}

	if (address == AREF_ADDR) {
		return _aref;
	}

	if (address >= DRAM_BASE && address < DRAM_BASE + 0x00400000UL) {
		if (_kind == CART_NONE) {
			_dram_unexpected(address);

			return 0;
		}

		return _dram[_dram_word(address)];
	}

	_unmodelled(32, address);

	return 0;
}

void
host_bus_write8(unsigned long address, uint32_t value)
{
	(void)value;

	_unmodelled(8, address);
}

void
host_bus_write16(unsigned long address, uint32_t value)
{
	(void)value;

	// dram_cart_init() writes 0x0001 to the A-bus "dummy" area first; the model accepts and ignores it.
	if (address == DUMMY_ADDR) {
		return;
	}

	_unmodelled(16, address);
}

void
host_bus_write32(unsigned long address, uint32_t value)
{
	if (address == ASR0_ADDR) {
		_asr0 = value;

		return;
	}

	if (address == AREF_ADDR) {
		_aref = value;

		return;
	}

	if (address >= DRAM_BASE && address < DRAM_BASE + 0x00400000UL) {
		if (_kind == CART_NONE) {
			_dram_unexpected(address);

			return;
		}

		_dram[_dram_word(address)] = value;

		return;
	}

	_unmodelled(32, address);
}

// --- Reporting ---

static void
_check(bool ok, const char *what)
{
	_checks++;

	if (ok) {
		printf("ok: %s\n", what);
	} else {
		printf("FAILED: %s\n", what);
		_fails++;
	}
}

// --- Cases ---

// Puts a cartridge in the modelled slot: the kind, the ID byte an 8-bit read of CS1(ID) gives, and DRAM cleared.
// dram_cart_init() then runs as it does on the console, over the modelled bus.
static void
_cart_insert(enum cart_kind kind, uint32_t id)
{
	_kind = kind;
	_id_byte = id;

	for (uint32_t i = 0; i < DRAM_WORDS; i++) {
		_dram[i] = 0;
	}

	_asr0 = ASR0_BEFORE;
	_aref = AREF_BEFORE;

	dram_cart_init();
}

// The A-bus settings dram-cart.c writes, for a cartridge that was detected.
//
// The SAROO holds a read with the A-bus WAIT low while its SDRAM is busy and keeps the previous read's data on the
// bus meanwhile (tpunix/SAROO FPGA/cachebus.v); with A0EWT at 0 the SCU takes that stale data for the
// read the cartridge has not answered yet. The console run of #29 (08-12-2026) crashed on it, in tlsf.c's
// "!block_is_last(block)". The control, 83546f08's dram-cart.c whose ASR0 was 0x23301FF0, must fail the first check.
static void
_check_abus(const char *name)
{
	_check((_asr0 & A0EWT) != 0,
	       "ASR0 has CS0's external wait on (A0EWT, bit 28: SCU User's Manual p.13 Figure 1.20 item 4)");
	_check((_asr0 & A1EWT) != 0,
	       "ASR0 has CS1's external wait on (A1EWT, bit 12, p.64)");

	printf("     %s: ASR0 0x%08lX\n", name, (unsigned long)_asr0);
}

int
main(void)
{
	// 1. 4 MB cartridge (ID 5CH, as the SAROO answers by default).
	_cart_insert(CART_4M, 0x5C);
	_check(dram_cart_id_get() == DRAM_CART_ID_4MIB, "4 MB cartridge: ID is DRAM_CART_ID_4MIB");
	_check(dram_cart_size_get() == 0x00400000, "4 MB cartridge: size is 0x00400000");
	_check(dram_cart_area_get() == (void *)DRAM_BASE, "4 MB cartridge: area is 0x22400000");
	_check_abus("4 MB cartridge");

	// 2. 1 MB cartridge (ID 5AH, DRAM mirrored): dram-cart.c returns the last mirrored bank of chip 0.
	_cart_insert(CART_1M, 0x5A);
	_check(dram_cart_id_get() == DRAM_CART_ID_1MIB, "1 MB cartridge: ID is DRAM_CART_ID_1MIB");
	_check(dram_cart_size_get() == 0x00100000, "1 MB cartridge: size is 0x00100000");
	_check(dram_cart_area_get() == (void *)0x22580000UL, "1 MB cartridge: area is 0x22580000");
	_check_abus("1 MB cartridge");

	// 3. No cartridge: the ID is not a RAM cartridge's, so dram-cart.c puts ASR0 and AREF back and touches no DRAM.
	_cart_insert(CART_NONE, 0xFF);
	_check(dram_cart_id_get() == DRAM_CART_ID_INVALID, "no cartridge (ID 0xFF): ID is DRAM_CART_ID_INVALID");
	_check(dram_cart_size_get() == 0, "no cartridge (ID 0xFF): size is 0");
	_check(dram_cart_area_get() == NULL, "no cartridge (ID 0xFF): area is NULL");
	_check(_asr0 == ASR0_BEFORE, "no cartridge (ID 0xFF): ASR0 put back to 0x0BADF00D");
	_check(_aref == AREF_BEFORE, "no cartridge (ID 0xFF): AREF put back to 0x00000001");

	_cart_insert(CART_NONE, 0x00);
	_check(dram_cart_id_get() == DRAM_CART_ID_INVALID, "no cartridge (ID 0x00): ID is DRAM_CART_ID_INVALID");
	_check(dram_cart_size_get() == 0, "no cartridge (ID 0x00): size is 0");
	_check(dram_cart_area_get() == NULL, "no cartridge (ID 0x00): area is NULL");
	_check(_asr0 == ASR0_BEFORE, "no cartridge (ID 0x00): ASR0 put back to 0x0BADF00D");
	_check(_aref == AREF_BEFORE, "no cartridge (ID 0x00): AREF put back to 0x00000001");

	printf("%d of %d\n", _checks - _fails, _checks);

	return _fails ? 1 : 0;
}
