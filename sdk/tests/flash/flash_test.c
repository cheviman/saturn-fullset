/**
 *    Name:         flash_test.c
 *    Description:  Host-side test for Janus's flash ID getters (#892): flash_vendor_get and flash_device_get must
 *                  read two different words, the manufacturer's and the device's, from the Action Replay's two
 *                  AT29C010A in software product identification mode, and leave both chips back in normal reads.
 *                  The bus flash.h sees is a model of the two chips written from the chip's datasheet and Charles
 *                  MacDonald's notes on the cartridge, not from flash.h's macros, and it records every access.
 *    Version:      0.1.0
 *    Created:      18-12-2026
 *    Modified:     18-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <flash.h>

// The cartridge's flash as Charles MacDonald's "EMS Action Replay Plus notes" give it (SH-2 memory map of the
// cart): 256 Kbyte at 0x22000000, mirrored every 256 Kbyte, made of two Atmel AT29C010A-12PC. Accesses outside
// the first copy are failed: flash.h has no reason to reach a mirror.
#define CART_FLASH_BASE 0x22000000UL
#define CART_FLASH_SIZE 0x00040000UL

// Two 8-bit chips that fill 256 Kbyte of the 16-bit bus sit one per byte lane: each sees the bus's word address,
// its address bit 0 the bus's bit 1. The SH-2 is big-endian, so the even byte, bits 15-8, is one chip and the odd
// byte, bits 7-0, the other.
//? The wiring of the address lines is not measured on a cartridge: it is what 256 Kbyte from two 128 Kbyte chips on
//? a 16-bit bus leaves (see FLASH_CHIP_ADDRESS_SHIFT in flash/map.h, the code under test, for the same reasoning).
#define CHIP_COUNT        2
#define CHIP_ADDRESS_SHIFT 1
#define CHIP_SIZE         0x20000UL   // AT29C010A: 128K x 8 (datasheet Atmel 0394F, p. 1)

// The AT29C010A's software data protection and product identification sequences (datasheet Atmel 0394F, Software
// Product Identification Entry and Exit, p. 12): AA to 5555, 55 to 2AAA, then the command to 5555. Their note 1:
// the command address is A14-A0.
#define CHIP_COMMAND_ADDRESS_MASK 0x7FFFUL
#define CHIP_UNLOCK_ADDRESS_1     0x5555UL
#define CHIP_UNLOCK_DATA_1        0xAA
#define CHIP_UNLOCK_ADDRESS_2     0x2AAAUL
#define CHIP_UNLOCK_DATA_2        0x55
#define CHIP_COMMAND_ADDRESS      0x5555UL
#define CHIP_CMD_ID_ENTRY         0x90
#define CHIP_CMD_ID_EXIT          0xF0
// The sector write (Software Data Protection's "LOAD DATA A0 TO ADDRESS 5555", p. 10): not modelled, failed if seen.
#define CHIP_CMD_SECTOR_WRITE     0xA0

// In identification mode (same page, note 2, and Operating Modes, note 4, p. 5): A1-A15 low, A0 low gives the
// manufacturer code 0x1F (Atmel), A0 high the device code 0xD5. The boot block lockout bytes (Boot Block Lockout
// Detection, p. 4): 0x00002 and 0x1FFF2 read 0xFE while the block can be programmed.
#define CHIP_ID_ADDRESS_VENDOR    0x00000UL
#define CHIP_ID_ADDRESS_DEVICE    0x00001UL
#define CHIP_ID_VENDOR            0x1F
#define CHIP_ID_DEVICE            0xD5
#define CHIP_LOCKOUT_ADDRESS_LOW  0x00002UL
#define CHIP_LOCKOUT_ADDRESS_HIGH 0x1FFF2UL
#define CHIP_LOCKOUT_OPEN         0xFE

// The words each getter must return: both chips give their byte.
#define WORD_OF(b) ((uint16_t)(((b) << 8) | (b)))

// What the chips' arrays hold, one byte per lane: no bit pattern in common with the IDs or each other, so a read
// of the array taken for an ID is seen.
static const uint8_t ARRAY_BYTE[CHIP_COUNT] = { 0x3C, 0x69 };

// The accesses kept in the record. A getter makes seven; one past the array is counted, not kept.
#define ACCESS_MAX 32

struct flash_test_access {
	bool write;
	int width;
	uint32_t addr;
	uint32_t value;
};

static struct flash_test_access g_accesses[ACCESS_MAX];
static int g_access_count = 0;

enum chip_mode {
	CHIP_MODE_READ,
	CHIP_MODE_ID
};

// One chip: its mode and how far into the three-write sequence it is.
struct chip {
	enum chip_mode mode;
	int step;
};

static struct chip g_chips[CHIP_COUNT];

// What the model met that no datasheet sentence covers, over a case: the first one is kept to print.
static bool g_fault_found = false;
static char g_fault[160];

static void fault(const char *text, uint32_t addr, uint32_t value) {
	if (!g_fault_found) {
		g_fault_found = true;
		snprintf(g_fault, sizeof(g_fault), "%s (address 0x%08lX, value 0x%04lX)", text, (unsigned long)addr,
			(unsigned long)value);
	}
}

static void model_reset(void) {
	for (int i = 0; i < CHIP_COUNT; i++) {
		g_chips[i].mode = CHIP_MODE_READ;
		g_chips[i].step = 0;
	}
	g_access_count = 0;
	memset(g_accesses, 0, sizeof(g_accesses));
	g_fault_found = false;
	g_fault[0] = '\0';
}

static void record_access(bool write, int width, uint32_t addr, uint32_t value) {
	if (g_access_count < ACCESS_MAX) {
		g_accesses[g_access_count].write = write;
		g_accesses[g_access_count].width = width;
		g_accesses[g_access_count].addr = addr;
		g_accesses[g_access_count].value = value;
	}
	g_access_count++;
}

// The chip address a 16-bit access reaches, or false when it is not a word of the flash's first copy.
static bool chip_address(int width, uint32_t addr, uint32_t value, uint32_t *chip_addr) {
	if (width != 16) {
		fault("an access that is not 16 bits wide", addr, value);
		return false;
	}
	if (addr < CART_FLASH_BASE || addr >= CART_FLASH_BASE + CART_FLASH_SIZE || (addr & 1) != 0) {
		fault("an access outside the flash's words", addr, value);
		return false;
	}
	*chip_addr = ((addr - CART_FLASH_BASE) >> CHIP_ADDRESS_SHIFT) & (CHIP_SIZE - 1);
	return true;
}

static void chip_write(struct chip *chip, uint32_t chip_addr, uint8_t data, uint32_t addr, uint32_t value) {
	const uint32_t command_addr = chip_addr & CHIP_COMMAND_ADDRESS_MASK;

	if (chip->step == 0 && command_addr == CHIP_UNLOCK_ADDRESS_1 && data == CHIP_UNLOCK_DATA_1) {
		chip->step = 1;
		return;
	}
	if (chip->step == 1 && command_addr == CHIP_UNLOCK_ADDRESS_2 && data == CHIP_UNLOCK_DATA_2) {
		chip->step = 2;
		return;
	}
	if (chip->step == 2 && command_addr == CHIP_COMMAND_ADDRESS) {
		chip->step = 0;
		if (data == CHIP_CMD_ID_ENTRY) {
			chip->mode = CHIP_MODE_ID;
		} else if (data == CHIP_CMD_ID_EXIT) {
			chip->mode = CHIP_MODE_READ;
		} else if (data == CHIP_CMD_SECTOR_WRITE) {
			fault("a sector write, which the model doesn't hold", addr, value);
		} else {
			fault("a command the datasheet doesn't give", addr, value);
		}
		return;
	}
	chip->step = 0;
	fault("a write out of the unlock sequence", addr, value);
}

static uint8_t chip_read(const struct chip *chip, int lane, uint32_t chip_addr, uint32_t addr) {
	if (chip->mode == CHIP_MODE_READ) {
		return ARRAY_BYTE[lane];
	}
	if (chip_addr == CHIP_ID_ADDRESS_VENDOR) {
		return CHIP_ID_VENDOR;
	}
	if (chip_addr == CHIP_ID_ADDRESS_DEVICE) {
		return CHIP_ID_DEVICE;
	}
	if (chip_addr == CHIP_LOCKOUT_ADDRESS_LOW || chip_addr == CHIP_LOCKOUT_ADDRESS_HIGH) {
		return CHIP_LOCKOUT_OPEN;
	}
	// The datasheet gives no other address in identification mode.
	fault("a read in identification mode at an address the datasheet doesn't give", addr, 0);
	return 0x00;
}

uint32_t flash_test_bus_read(int width, uint32_t addr) {
	record_access(false, width, addr, 0);
	uint32_t chip_addr;
	if (!chip_address(width, addr, 0, &chip_addr)) {
		return 0xFFFF;
	}
	const uint8_t high = chip_read(&g_chips[0], 0, chip_addr, addr);
	const uint8_t low = chip_read(&g_chips[1], 1, chip_addr, addr);
	return ((uint32_t)high << 8) | low;
}

void flash_test_bus_write(int width, uint32_t addr, uint32_t value) {
	record_access(true, width, addr, value);
	uint32_t chip_addr;
	if (!chip_address(width, addr, value, &chip_addr)) {
		return;
	}
	chip_write(&g_chips[0], chip_addr, (uint8_t)((value >> 8) & 0xFF), addr, value);
	chip_write(&g_chips[1], chip_addr, (uint8_t)(value & 0xFF), addr, value);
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

static bool chips_in_read_mode(void) {
	for (int i = 0; i < CHIP_COUNT; i++) {
		if (g_chips[i].mode != CHIP_MODE_READ || g_chips[i].step != 0) {
			return false;
		}
	}
	return true;
}

// The one read a getter makes, or false when it made none or more than one.
static bool only_read(uint32_t *addr) {
	int reads = 0;
	const int kept = (g_access_count < ACCESS_MAX) ? g_access_count : ACCESS_MAX;
	for (int i = 0; i < kept; i++) {
		if (!g_accesses[i].write) {
			reads++;
			*addr = g_accesses[i].addr;
		}
	}
	return reads == 1;
}

// A getter's case: its word, the one read it makes and where, both chips back in normal reads, nothing the model
// doesn't know.
static uint16_t getter_case(const char *name, uint16_t (*getter)(void), uint16_t expected, uint32_t chip_addr) {
	char what[160];

	model_reset();
	const uint16_t got = getter();

	snprintf(what, sizeof(what), "returns 0x%04X (expected 0x%04X)", got, expected);
	check(name, what, got == expected);

	const uint32_t expected_addr = CART_FLASH_BASE + (chip_addr << CHIP_ADDRESS_SHIFT);
	uint32_t read_addr = 0;
	const bool one_read = only_read(&read_addr);
	snprintf(what, sizeof(what), "one read, at 0x%08lX (expected 0x%08lX, the chips' 0x%05lX)",
		(unsigned long)read_addr, (unsigned long)expected_addr, (unsigned long)chip_addr);
	check(name, what, one_read && read_addr == expected_addr);

	check(name, "both chips back in normal reads after", chips_in_read_mode());

	check(name, "nothing the datasheet doesn't cover", !g_fault_found);
	if (g_fault_found) {
		printf("     the first: %s\n", g_fault);
	}

	return got;
}

int main(void) {
	char what[160];

	// The model's own control, where the answer is known: driven by hand with the datasheet's sequences, it
	// gives the array before the entry, the two IDs in identification mode and the array again after the exit.
	model_reset();
	const uint16_t array_word = (uint16_t)((ARRAY_BYTE[0] << 8) | ARRAY_BYTE[1]);
	const uint32_t unlock_1 = CART_FLASH_BASE + (CHIP_UNLOCK_ADDRESS_1 << CHIP_ADDRESS_SHIFT);
	const uint32_t unlock_2 = CART_FLASH_BASE + (CHIP_UNLOCK_ADDRESS_2 << CHIP_ADDRESS_SHIFT);
	const uint32_t command = CART_FLASH_BASE + (CHIP_COMMAND_ADDRESS << CHIP_ADDRESS_SHIFT);
	const uint32_t vendor_addr = CART_FLASH_BASE + (CHIP_ID_ADDRESS_VENDOR << CHIP_ADDRESS_SHIFT);
	const uint32_t device_addr = CART_FLASH_BASE + (CHIP_ID_ADDRESS_DEVICE << CHIP_ADDRESS_SHIFT);
	const uint16_t before = (uint16_t)flash_test_bus_read(16, vendor_addr);
	flash_test_bus_write(16, unlock_1, WORD_OF(CHIP_UNLOCK_DATA_1));
	flash_test_bus_write(16, unlock_2, WORD_OF(CHIP_UNLOCK_DATA_2));
	flash_test_bus_write(16, command, WORD_OF(CHIP_CMD_ID_ENTRY));
	const uint16_t model_vendor = (uint16_t)flash_test_bus_read(16, vendor_addr);
	const uint16_t model_device = (uint16_t)flash_test_bus_read(16, device_addr);
	flash_test_bus_write(16, unlock_1, WORD_OF(CHIP_UNLOCK_DATA_1));
	flash_test_bus_write(16, unlock_2, WORD_OF(CHIP_UNLOCK_DATA_2));
	flash_test_bus_write(16, command, WORD_OF(CHIP_CMD_ID_EXIT));
	const uint16_t after = (uint16_t)flash_test_bus_read(16, vendor_addr);
	snprintf(what, sizeof(what), "array 0x%04X, vendor 0x%04X, device 0x%04X, array 0x%04X (expected 0x%04X, 0x%04X, "
		"0x%04X, 0x%04X)", before, model_vendor, model_device, after, array_word, WORD_OF(CHIP_ID_VENDOR),
		WORD_OF(CHIP_ID_DEVICE), array_word);
	check("model", what, before == array_word && model_vendor == WORD_OF(CHIP_ID_VENDOR) &&
		model_device == WORD_OF(CHIP_ID_DEVICE) && after == array_word && !g_fault_found);
	if (g_fault_found) {
		printf("     the first: %s\n", g_fault);
	}

	// The getters. libyaul's flash_device_get read the vendor's word (#892): built against it (FLASH_DIR), the
	// device case reads 0x1F1F at 0x22000000 and fails, which is this test's control.
	const uint16_t vendor = getter_case("vendor", flash_vendor_get, WORD_OF(CHIP_ID_VENDOR), CHIP_ID_ADDRESS_VENDOR);
	const uint16_t device = getter_case("device", flash_device_get, WORD_OF(CHIP_ID_DEVICE), CHIP_ID_ADDRESS_DEVICE);

	snprintf(what, sizeof(what), "the two words differ (vendor 0x%04X, device 0x%04X)", vendor, device);
	check("both", what, vendor != device);

	printf("%d checks, %d failed\n", g_checks, g_failures);
	return (g_failures == 0) ? 0 : 1;
}
