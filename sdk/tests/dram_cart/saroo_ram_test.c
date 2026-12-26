/**
 *    Name:         saroo_ram_test.c
 *    Description:  Host-side test of the SAROO's 8 MB of RAM (saroo_ram.c, #1062) over a modelled A-bus: they are found
 *                  beside a SAROO's ID when they hold what is written, whatever CS0 is set to be; with any other ID
 *                  nothing is written anywhere; memory that repeats or doesn't hold a word is not found; and after
 *                  every case, found or not, CS0 has the bytes it had. SAROO_RAM_SOURCE points it at another copy: one
 *                  without the ID check, or without the read back, must fail.
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <saroo.h>

// CS0's first 16 MB (tpunix/SAROO's FPGA/SSMaster.v): the SAROO's own 4 MB, the RAM cartridge's 4 and the free 8.
#define CS0_FIRST		0x22000000UL
#define CS0_BYTES		0x01000000UL
#define CS0_WORDS		(CS0_BYTES / 4)
#define FREE_FIRST		0x22800000UL
#define A22			0x00400000UL
#define A23			0x00800000UL

#define ASR0_ADDR		0x25FE00B0UL
#define AREF_ADDR		0x25FE00B8UL
#define ID_ADDR			0x25807000UL
#define ID_SAROO		0x5253U
#define A0EWT			(1UL << 28)
// Whatever a slot with no SAROO reads at the SAROO's ID.
#define ID_NONE			0xFFFFU

// What the slot's memory does with an access.
typedef enum model {
	MODEL_WHOLE,		// each address its own word
	MODEL_NO_A23,		// the free 8 MB are the first 8 again
	MODEL_NO_A22,		// the free 8 MB are 4, twice
	MODEL_NO_WRITE,		// a write there is lost, and a read gives the word that was there
	MODEL_OPEN,		// a read there gives the last value on the bus
	MODEL_BIT_STUCK,	// data line 13 always low there
	MODEL_LAST_SHORT	// the last longword's address isn't there
} model_t;

static uint32_t _memory[CS0_WORDS];
static uint32_t _before[CS0_WORDS];
static model_t _model;
static uint16_t _id;
static uint32_t _bus;
static uint32_t _asr0;
static uint32_t _aref;
static uint32_t _writes;
static int _checks;
static int _fails;

// saroo.c's, which this test doesn't build (it brings the CD block's switch).
bool
saroo_detect(void)
{
	return host_bus_read16(SAROO_ID_ADDR) == SAROO_ID_CODE;
}

static uint32_t *
_word(unsigned long address)
{
	if ((_model == MODEL_NO_A23) && (address >= FREE_FIRST)) {
		address &= ~A23;
	} else if ((_model == MODEL_NO_A22) && (address >= FREE_FIRST)) {
		address &= ~A22;
	}
	return &_memory[(address - CS0_FIRST) / 4];
}

static bool
_in_cs0(unsigned long address)
{
	return (address >= CS0_FIRST) && (address < (CS0_FIRST + CS0_BYTES)) && ((address % 4) == 0);
}

static void
_unmodelled(const char *what, unsigned long address)
{
	printf("FAILED: unmodelled %s 0x%lX\n", what, address);
	_fails++;
}

uint8_t
host_bus_read8(unsigned long address)
{
	_unmodelled("read8", address);
	return 0;
}

uint16_t
host_bus_read16(unsigned long address)
{
	if (address == ID_ADDR) {
		return _id;
	}
	_unmodelled("read16", address);
	return 0;
}

uint32_t
host_bus_read32(unsigned long address)
{
	if (!_in_cs0(address)) {
		_unmodelled("read32", address);
		return 0;
	}
	if ((_model != MODEL_OPEN) || (address < FREE_FIRST)) {
		_bus = *_word(address);
	}
	if ((_model == MODEL_LAST_SHORT) && (address == (CS0_FIRST + CS0_BYTES - 4))) {
		_bus = 0;
	}
	return _bus;
}

void
host_bus_write8(unsigned long address, uint32_t value)
{
	(void)value;
	_unmodelled("write8", address);
}

void
host_bus_write16(unsigned long address, uint32_t value)
{
	(void)value;
	_unmodelled("write16", address);
}

void
host_bus_write32(unsigned long address, uint32_t value)
{
	_writes++;
	if (address == ASR0_ADDR) {
		_asr0 = value;
	} else if (address == AREF_ADDR) {
		_aref = value;
	} else if (!_in_cs0(address)) {
		_unmodelled("write32", address);
	} else if (address < 0x22400000UL) {
		printf("FAILED: a write to the SAROO's own area, 0x%lX\n", address);
		_fails++;
	} else {
		_bus = value;
		if (((_model == MODEL_NO_WRITE) || (_model == MODEL_OPEN)) && (address >= FREE_FIRST)) {
			return;
		}
		if ((_model == MODEL_LAST_SHORT) && (address == (CS0_FIRST + CS0_BYTES - 4))) {
			return;
		}
		if ((_model == MODEL_BIT_STUCK) && (address >= FREE_FIRST)) {
			value &= ~(1UL << 13);
		}
		*_word(address) = value;
	}
}

static void
_check(bool ok, const char *name, const char *what)
{
	_checks++;
	_fails += ok ? 0 : 1;
	printf("%s: %s: %s\n", ok ? "ok" : "FAILED", name, what);
}

static void
_case(const char *name, model_t model, uint16_t id, bool there)
{
	uint32_t value = 0x1234567UL;

	_model = model;
	_id = id;
	_asr0 = 0;
	_aref = 0;
	_writes = 0;
	for (uint32_t i = 0; i < CS0_WORDS; i++) {
		value = (value * 1664525UL) + 1013904223UL;
		_memory[i] = value;
		// Bit 13 of the free area as the model holds it.
		if ((model == MODEL_BIT_STUCK) && (i >= ((FREE_FIRST - CS0_FIRST) / 4))) {
			_memory[i] &= ~(1UL << 13);
		}
	}
	memcpy(_before, _memory, sizeof(_before));

	const bool found = saroo_ram_init();

	_check(found == there, name, there ? "the 8 MB are there" : "not there");
	_check(saroo_ram_size_get() == (there ? 0x00800000UL : 0), name, "the size");
	_check(saroo_ram_area_get() == (there ? (void *)FREE_FIRST : NULL), name, "the area");
	_check(memcmp(_before, _memory, sizeof(_before)) == 0, name, "every byte of CS0 as it was");
	if (id != ID_SAROO) {
		_check(_writes == 0, name, "nothing written without the SAROO's ID");
	} else {
		_check(((_asr0 & A0EWT) != 0) && (_aref != 0), name, "ASR0 with CS0's external wait, and AREF, written (#29)");
	}
}

int
main(void)
{
	_check(saroo_ram_size_get() == 0, "before saroo_ram_init", "the size is 0");
	_check(saroo_ram_area_get() == NULL, "before saroo_ram_init", "the area is NULL");
	_case("a SAROO", MODEL_WHOLE, ID_SAROO, true);
	// The memory would hold it: only the ID says no. Right after a SAROO, so the last answer is forgotten too.
	_case("another cartridge over 16 MB", MODEL_WHOLE, ID_NONE, false);
	_case("an ID of 0", MODEL_WHOLE, 0, false);
	_case("the ID's bytes swapped", MODEL_WHOLE, 0x5352U, false);
	_case("A23 not decoded", MODEL_NO_A23, ID_SAROO, false);
	_case("A22 not decoded", MODEL_NO_A22, ID_SAROO, false);
	_case("writes lost", MODEL_NO_WRITE, ID_SAROO, false);
	_case("an open bus", MODEL_OPEN, ID_SAROO, false);
	_case("a data line stuck", MODEL_BIT_STUCK, ID_SAROO, false);
	_case("the last longword missing", MODEL_LAST_SHORT, ID_SAROO, false);

	printf("%d of %d\n", _checks - _fails, _checks);
	return (_fails != 0) ? 1 : 0;
}
