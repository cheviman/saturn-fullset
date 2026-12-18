/**
 *    Name:         flash_test.c
 *    Description:  Host-side test for Janus's flash ID getters: flash_vendor_get and flash_device_get must read two
 *                  different words, the manufacturer's and the device's, from the Action Replay's two AT29C010A in
 *                  software product identification mode (#892), read them no sooner than 10 ms after the ID entry,
 *                  and return no sooner than 10 ms after the ID exit (#897), at each CPU clock and FRT divisor.
 *                  The bus flash.h sees is a model of the two chips written from the chip's datasheet and Charles
 *                  MacDonald's notes on the cartridge, not from flash.h's macros, and it records every access; the
 *                  FRT flash.h reads is the test's clock.
 *    Version:      0.2.0
 *    Created:      18-12-2026
 *    Modified:     18-12-2026 (0.2.0: the clock, the 10 ms pauses and the twelve clocks, #897)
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

// The same page's flow charts: "PAUSE 10 mS" after the entry's last write, before the chip is in identification
// mode, and after the exit's, before it is back in normal reads. A read sooner is failed: the datasheet doesn't say
// what the chip gives then.
#define CHIP_ID_PAUSE_MS          10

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

// ===================== The clock =====================
// The SH-2's clock phi in the four modes, as the SMPC manual gives it (ST-169-R1, p. 3, table 1.1, "DOT SEL OFF
// Status": 26.8741 and 28.6364 MHz NTSC, 26.6875 and 28.4375 MHz PAL), and the FRT's three internal divisors
// (SH7604 hardware manual, 11.2.6 TCR, p. 302: phi/8, phi/32, phi/128). Written here from the manuals, not taken
// from cpu/frt.h.
static const uint32_t CLOCK_HZ[] = { 26874100UL, 28636400UL, 26687500UL, 28437500UL };
static const char * const CLOCK_NAME[] = { "NTSC 320", "NTSC 352", "PAL 320", "PAL 352" };
static const uint32_t CLOCK_DIV[] = { 8, 32, 128 };
#define CLOCK_COUNT (sizeof(CLOCK_HZ) / sizeof(CLOCK_HZ[0]))
#define DIV_COUNT   (sizeof(CLOCK_DIV) / sizeof(CLOCK_DIV[0]))

// FRC's value when a case starts: a wait of 10 ms (up to 35,796 ticks) from here crosses 0xFFFF, so a difference
// not taken in 16 bits is seen.
#define FRC_START 0xF000U

// The ticks the test's clock moves for each read of FRC, one run of the getters with each: 1, a CPU that reads FRC
// at least once a tick (as at phi/128), where a wait one tick short of 10 ms is seen; 7, where a wait that needs
// one exact value of FRC to end is seen. And the ticks it moves for each access of the flash. The model's time is
// these steps, not the PC's.
static const uint32_t TICKS_PER_FRC_READ[] = { 1U, 7U };
#define FRC_STEP_COUNT (sizeof(TICKS_PER_FRC_READ) / sizeof(TICKS_PER_FRC_READ[0]))
#define TICKS_PER_BUS_ACCESS 1U
static uint32_t g_frc_step = 1U;

static uint64_t g_ticks = 0;        // ticks since the case started
static uint32_t g_clock_hz = 0;
static uint32_t g_clock_div = 0;
static uint16_t g_count_1ms = 0;    // what cpu_frt_count_1ms_get answers

// Whether @p ticks of the clock last at least @p ms: ticks * div / hz >= ms / 1000, in integers.
static bool ticks_reach_ms(uint64_t ticks, uint32_t ms) {
	return (ticks * g_clock_div * 1000U) >= ((uint64_t)g_clock_hz * ms);
}

uint16_t cpu_frt_count_get(void) {
	g_ticks += g_frc_step;
	return (uint16_t)(FRC_START + g_ticks);
}

uint16_t cpu_frt_count_1ms_get(void) {
	return g_count_1ms;
}

// ===================== The chips =====================

// The accesses kept in the record. A getter makes seven; one past the array is counted, not kept.
#define ACCESS_MAX 32

struct flash_test_access {
	bool write;
	int width;
	uint32_t addr;
	uint32_t value;
	uint64_t ticks;
};

static struct flash_test_access g_accesses[ACCESS_MAX];
static int g_access_count = 0;

enum chip_mode {
	CHIP_MODE_READ,
	CHIP_MODE_ID
};

// One chip: its mode, how far into the three-write sequence it is, and when its last command (entry or exit) was
// written.
struct chip {
	enum chip_mode mode;
	int step;
	bool commanded;
	uint64_t command_ticks;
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

static void model_reset(uint32_t hz, uint32_t div, uint16_t count_1ms) {
	for (int i = 0; i < CHIP_COUNT; i++) {
		g_chips[i].mode = CHIP_MODE_READ;
		g_chips[i].step = 0;
		g_chips[i].commanded = false;
		g_chips[i].command_ticks = 0;
	}
	g_access_count = 0;
	memset(g_accesses, 0, sizeof(g_accesses));
	g_fault_found = false;
	g_fault[0] = '\0';
	g_ticks = 0;
	g_clock_hz = hz;
	g_clock_div = div;
	g_count_1ms = count_1ms;
}

static void record_access(bool write, int width, uint32_t addr, uint32_t value) {
	g_ticks += TICKS_PER_BUS_ACCESS;
	if (g_access_count < ACCESS_MAX) {
		g_accesses[g_access_count].write = write;
		g_accesses[g_access_count].width = width;
		g_accesses[g_access_count].addr = addr;
		g_accesses[g_access_count].value = value;
		g_accesses[g_access_count].ticks = g_ticks;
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
			chip->commanded = true;
			chip->command_ticks = g_ticks;
		} else if (data == CHIP_CMD_ID_EXIT) {
			chip->mode = CHIP_MODE_READ;
			chip->commanded = true;
			chip->command_ticks = g_ticks;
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
	if (chip->commanded && !ticks_reach_ms(g_ticks - chip->command_ticks, CHIP_ID_PAUSE_MS)) {
		fault((chip->mode == CHIP_MODE_ID) ? "a read sooner than 10 ms after the ID entry"
			: "a read sooner than 10 ms after the ID exit", addr, 0);
		return 0x00;
	}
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

// ===================== The checks =====================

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

static void fault_print(void) {
	if (g_fault_found) {
		printf("     the first: %s\n", g_fault);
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

// The ticks of 1 ms at hz and div, rounded to the nearest: what cpu_frt_count_1ms_get answers on the console.
static uint16_t count_1ms_of(uint32_t hz, uint32_t div) {
	return (uint16_t)((hz + (div * 500U)) / (div * 1000U));
}

// A getter's case at one clock and divisor: its word, the one read it makes and where, both chips back in normal
// reads, no read sooner than 10 ms after a command, and its return no sooner than 10 ms after the exit.
static uint16_t getter_case(const char *name, uint16_t (*getter)(void), uint16_t expected, uint32_t chip_addr,
	size_t clock, size_t divisor) {
	const uint32_t hz = CLOCK_HZ[clock];
	const uint32_t div = CLOCK_DIV[divisor];
	char case_name[96];
	char what[160];

	model_reset(hz, div, count_1ms_of(hz, div));
	const uint16_t got = getter();
	const uint64_t returned = g_ticks;

	snprintf(case_name, sizeof(case_name), "%s, %s phi/%lu, FRC read every %lu ticks", name, CLOCK_NAME[clock],
		(unsigned long)div, (unsigned long)g_frc_step);

	snprintf(what, sizeof(what), "returns 0x%04X (expected 0x%04X)", got, expected);
	check(case_name, what, got == expected);

	const uint32_t expected_addr = CART_FLASH_BASE + (chip_addr << CHIP_ADDRESS_SHIFT);
	uint32_t read_addr = 0;
	const bool one_read = only_read(&read_addr);
	snprintf(what, sizeof(what), "one read, at 0x%08lX (expected 0x%08lX, the chips' 0x%05lX)",
		(unsigned long)read_addr, (unsigned long)expected_addr, (unsigned long)chip_addr);
	check(case_name, what, one_read && read_addr == expected_addr);

	check(case_name, "both chips back in normal reads after", chips_in_read_mode());

	check(case_name, "nothing the datasheet doesn't cover, no read sooner than 10 ms after a command",
		!g_fault_found);
	fault_print();

	const uint64_t since_exit = g_chips[0].commanded ? (returned - g_chips[0].command_ticks) : 0;
	snprintf(what, sizeof(what), "returns %llu ticks after the exit (10 ms is %llu ticks and more)",
		(unsigned long long)since_exit,
		(unsigned long long)(((uint64_t)hz * CHIP_ID_PAUSE_MS + (uint64_t)div * 1000U - 1U) / ((uint64_t)div * 1000U)));
	check(case_name, what, g_chips[0].commanded && ticks_reach_ms(since_exit, CHIP_ID_PAUSE_MS));

	return got;
}

static void write_sequence(uint8_t command) {
	flash_test_bus_write(16, CART_FLASH_BASE + (CHIP_UNLOCK_ADDRESS_1 << CHIP_ADDRESS_SHIFT), WORD_OF(CHIP_UNLOCK_DATA_1));
	flash_test_bus_write(16, CART_FLASH_BASE + (CHIP_UNLOCK_ADDRESS_2 << CHIP_ADDRESS_SHIFT), WORD_OF(CHIP_UNLOCK_DATA_2));
	flash_test_bus_write(16, CART_FLASH_BASE + (CHIP_COMMAND_ADDRESS << CHIP_ADDRESS_SHIFT), WORD_OF(command));
}

// Moves the clock on by the least whole ticks that make 10 ms.
static void wait_10ms_by_hand(void) {
	const uint64_t start = g_ticks;
	while (!ticks_reach_ms(g_ticks - start, CHIP_ID_PAUSE_MS)) {
		g_ticks++;
	}
}

int main(void) {
	char what[160];

	const uint32_t vendor_addr = CART_FLASH_BASE + (CHIP_ID_ADDRESS_VENDOR << CHIP_ADDRESS_SHIFT);
	const uint32_t device_addr = CART_FLASH_BASE + (CHIP_ID_ADDRESS_DEVICE << CHIP_ADDRESS_SHIFT);
	const uint16_t array_word = (uint16_t)((ARRAY_BYTE[0] << 8) | ARRAY_BYTE[1]);

	// The model's own controls, where the answer is known. Driven by hand with the datasheet's sequences and pauses,
	// it gives the array before the entry, the two IDs in identification mode and the array again after the exit,
	// with no fault.
	model_reset(CLOCK_HZ[0], CLOCK_DIV[0], count_1ms_of(CLOCK_HZ[0], CLOCK_DIV[0]));
	const uint16_t before = (uint16_t)flash_test_bus_read(16, vendor_addr);
	write_sequence(CHIP_CMD_ID_ENTRY);
	wait_10ms_by_hand();
	const uint16_t model_vendor = (uint16_t)flash_test_bus_read(16, vendor_addr);
	const uint16_t model_device = (uint16_t)flash_test_bus_read(16, device_addr);
	write_sequence(CHIP_CMD_ID_EXIT);
	wait_10ms_by_hand();
	const uint16_t after = (uint16_t)flash_test_bus_read(16, vendor_addr);
	snprintf(what, sizeof(what), "array 0x%04X, vendor 0x%04X, device 0x%04X, array 0x%04X (expected 0x%04X, 0x%04X, "
		"0x%04X, 0x%04X)", before, model_vendor, model_device, after, array_word, WORD_OF(CHIP_ID_VENDOR),
		WORD_OF(CHIP_ID_DEVICE), array_word);
	check("model", what, before == array_word && model_vendor == WORD_OF(CHIP_ID_VENDOR) &&
		model_device == WORD_OF(CHIP_ID_DEVICE) && after == array_word && !g_fault_found);
	fault_print();

	// A read one tick short of 10 ms after the entry, and one after the exit, must each be failed by the model.
	model_reset(CLOCK_HZ[0], CLOCK_DIV[0], count_1ms_of(CLOCK_HZ[0], CLOCK_DIV[0]));
	write_sequence(CHIP_CMD_ID_ENTRY);
	wait_10ms_by_hand();
	g_ticks -= TICKS_PER_BUS_ACCESS + 1U;   // the read's own access adds TICKS_PER_BUS_ACCESS: one tick short
	(void)flash_test_bus_read(16, vendor_addr);
	check("model, read 1 tick early after the entry", "failed by the model", g_fault_found);
	fault_print();

	model_reset(CLOCK_HZ[0], CLOCK_DIV[0], count_1ms_of(CLOCK_HZ[0], CLOCK_DIV[0]));
	write_sequence(CHIP_CMD_ID_ENTRY);
	wait_10ms_by_hand();
	write_sequence(CHIP_CMD_ID_EXIT);
	wait_10ms_by_hand();
	g_ticks -= TICKS_PER_BUS_ACCESS + 1U;
	(void)flash_test_bus_read(16, vendor_addr);
	check("model, read 1 tick early after the exit", "failed by the model", g_fault_found);
	fault_print();

	// The getters, at each clock and divisor. libyaul's flash_device_get read the vendor's word (#892), and until
	// #897 neither getter waited: built against those (FLASH_DIR), the cases fail, which is this test's control.
	for (size_t f = 0; f < FRC_STEP_COUNT; f++) {
		g_frc_step = TICKS_PER_FRC_READ[f];
		for (size_t c = 0; c < CLOCK_COUNT; c++) {
			for (size_t d = 0; d < DIV_COUNT; d++) {
				const uint16_t vendor = getter_case("vendor", flash_vendor_get, WORD_OF(CHIP_ID_VENDOR),
					CHIP_ID_ADDRESS_VENDOR, c, d);
				const uint16_t device = getter_case("device", flash_device_get, WORD_OF(CHIP_ID_DEVICE),
					CHIP_ID_ADDRESS_DEVICE, c, d);

				snprintf(what, sizeof(what), "the two words differ (vendor 0x%04X, device 0x%04X)", vendor,
					device);
				check("both", what, vendor != device);
			}
		}
	}
	g_frc_step = TICKS_PER_FRC_READ[0];

	// An FRT on an external clock has no millisecond (cpu_frt_count_1ms_get gives 0): the getters return, with
	// no wait, rather than hang. What the chip answers then is not judged.
	model_reset(CLOCK_HZ[0], CLOCK_DIV[0], 0);
	(void)flash_vendor_get();
	snprintf(what, sizeof(what), "flash_vendor_get returns, after %llu ticks", (unsigned long long)g_ticks);
	check("external clock", what, true);

	printf("%d checks, %d failed\n", g_checks, g_failures);
	return (g_failures == 0) ? 0 : 1;
}
