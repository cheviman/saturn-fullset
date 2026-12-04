/**
 *    Name:         smpc_test.c
 *    Description:  Host-side tests for the SMPC peripheral parser: feeds INTBACK frames through the
 *                  System Manager handler and checks that __smpc_peripheral_ports[0] and [1] list the
 *                  correct devices, catching issue #77 (peripherals behind a multitap missing from the
 *                  list).
 *    Version:      0.1.2
 *    Created:      20-11-2026
 *    Modified:     03-12-2026
 *    Author:       Sebastian Toyos
 */

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <sys/queue.h>

#include <scu/ic.h>
#include <vdp2/tvmd.h>
#include <smpc/map.h>
#include <smpc/peripheral.h>

#include "memb.h"
#include "memb-internal.h"

// The parser defines the two-port array; the test reads it directly.
extern smpc_peripheral_port_t __smpc_peripheral_ports[];

// --- Link stubs (same bodies as mm_test.c) ---

// memb.c calls memalign for dynamic pools; the test never allocates one, so NULL is correct.
void *memalign(size_t alignment, size_t size) {
	(void)alignment;
	(void)size;
	return NULL;
}

// Set pools are not exercised; returning -1 tells the caller the request failed.
int __memb_memb_request_init(memb_t *memb, void *pool, const memb_request_t *request) {
	(void)memb;
	(void)pool;
	(void)request;
	return -1;
}

int __memb_memb_request_alloc(memb_t *memb, const memb_request_t *request) {
	(void)memb;
	(void)request;
	return -1;
}

// --- Reporting ---

static int g_failed = 0;
static int g_fail_count = 0;

static int ok(const char *name) {
	printf("ok   %s\n", name);
	return 0;
}

#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
static int failf(const char *name, const char *fmt, ...) {
	va_list args;
	printf("FAIL %s: ", name);
	va_start(args, fmt);
	vprintf(fmt, args);
	va_end(args);
	printf("\n");
	g_failed = 1;
	g_fail_count++;
	return 1;
}

// --- SMPC register bank and shims ---

// The SMPC's registers run from SMPC(0x01) to SMPC(0x7F) (smpc/map.h); 0x80 bytes covers the range
// plus the base so address - SMPC_BASE is always a valid index.
#define SMPC_REG_SPAN	0x80
#define SMPC_BASE		SMPC(0)

static uint8_t g_smpc_regs[SMPC_REG_SPAN];

// The test calls the handler directly; this stores whatever the parser installed.
static scu_ic_ihr_t g_handler = NULL;

uint8_t host_smpc_read8(unsigned long address) {
	if (address < SMPC_BASE || address >= SMPC_BASE + SMPC_REG_SPAN) {
		failf("smpc_register_access", "address 0x%08lX outside the SMPC", address);
		return 0;
	}
	return g_smpc_regs[address - SMPC_BASE];
}

void host_smpc_write8(unsigned long address, uint8_t value) {
	if (address < SMPC_BASE || address >= SMPC_BASE + SMPC_REG_SPAN) {
		failf("smpc_register_access", "address 0x%08lX outside the SMPC", address);
		return;
	}
	g_smpc_regs[address - SMPC_BASE] = value;
}

void scu_ic_ihr_set(scu_ic_interrupt_t vector, scu_ic_ihr_t ihr) {
	// Only the System Manager vector drives the peripheral parser; other vectors are irrelevant here.
	if (vector == SCU_IC_INTERRUPT_SYSTEM_MANAGER) {
		g_handler = ihr;
	}
}

void scu_ic_mask_chg(uint32_t and_mask, uint32_t or_mask) {
	// No interrupt controller on the PC; the test invokes g_handler directly.
	(void)and_mask;
	(void)or_mask;
}

// No interrupt controller on the PC, and the test never runs the VBLANK-IN path that drops a lost INTBACK (#443)
void scu_ic_status_chg(uint32_t and_mask, uint32_t or_mask) {
	(void)and_mask;
	(void)or_mask;
}

// The SR's interrupt mask the handler raises around its answer (#443): a variable on the PC
static uint8_t g_intc_mask = 0;

uint8_t cpu_intc_mask_get(void) {
	return g_intc_mask;
}

void cpu_intc_mask_set(uint8_t mask) {
	g_intc_mask = mask;
}

// The Stunner's VDP2 latch (host/vdp2/tvmd.h): no VDP2 on the PC, and the test never runs the VBLANK-IN path
// that uses it.
void vdp2_tvmd_external_latch_set(bool enable) {
	(void)enable;
}

bool vdp2_tvmd_external_latch_get(uint16_t *hcnt, uint16_t *vcnt) {
	(void)hcnt;
	(void)vcnt;
	return false;
}

static void reg_set(unsigned long address, uint8_t value) {
	g_smpc_regs[address - SMPC_BASE] = value;
}

// --- Hardware values (ST-169; the test never uses the parser header's ID_* or PORT_STATUS_* macros
//     because libyaul's headers name and number them differently) ---

#define PORT_NOTHING	0xF0	/* port status: nothing connected (ST-169 figure 3.14) */
#define PORT_DIRECT		0xF1	/* port status: one peripheral straight on the port */
#define PORT_SEGA_TAP	0x04	/* port status: multitap ID 0 (SEGA Tap), 4 connectors (ST-169 table 3.7) */
#define PORT_6P			0x16	/* port status: multitap ID 1 (6P), 6 connectors */
#define ID_PAD_BYTE		0x02	/* SATURN standard pad: type 0, 2 data bytes (ST-169 table 3.18) */
#define ID_3D_PAD_BYTE	0x16	/* 3D Control Pad: type 1, 6 data bytes */
#define ID_MOUSE_BYTE	0xE3	/* SATURN mouse: type E, 3 data bytes (ST-169 table 3.16) */
#define ID_EMPTY_BYTE	0xFF	/* a multitap connector with nothing on it (ST-169 figure 3.19) */
#define PAD_DATA_SIZE		2	/* data bytes of the low nibble of ID_PAD_BYTE */
#define ANALOG_PAD_DATA_SIZE	6	/* data bytes of the low nibble of ID_3D_PAD_BYTE */
#define MOUSE_DATA_SIZE		3	/* data bytes of the low nibble of ID_MOUSE_BYTE */
#define SR_STATUS_BATCH		0x60	/* bit 7 0: this batch is the SMPC status; bit 5 NPE 1: peripheral data follows */
#define SR_LAST_PERIPHERAL	0xC0	/* bit 7 1: peripheral data; bit 5 NPE 0: nothing left (the native emulator's
										sequence, emu/src/system_bus/system_bus.cpp, measured against games) */

// --- Frame delivery ---

// Deliver one INTBACK frame: status batch then peripheral batch, then let the parser process it.
static void deliver_frame(const uint8_t *bytes, size_t count) {
	if (g_handler == NULL) {
		failf("handler", "smpc_peripheral_init installed no System Manager handler");
		return;
	}
	if (count > SMPC_OREGS) {
		failf("frame", "%u bytes do not fit one OREG batch", (unsigned)count);
		return;
	}

	// Status batch: all OREGs zero, SR says "status, more data follows".
	for (int i = 0; i < SMPC_OREGS; i++) {
		reg_set(OREG(i), 0x00);
	}
	reg_set(SMPC(SR), SR_STATUS_BATCH);
	g_handler();

	// Peripheral batch: the frame bytes fill the OREGs; the remainder is zeroed.
	//? What fills the OREGs past the data on real hardware is not known; 0x00 is read only by a
	//  parser that has gone out of step.
	for (size_t i = 0; i < (size_t)SMPC_OREGS; i++) {
		if (i < count) {
			reg_set(OREG((int)i), bytes[i]);
		} else {
			reg_set(OREG((int)i), 0x00);
		}
	}
	reg_set(SMPC(SR), SR_LAST_PERIPHERAL);
	g_handler();

	// Janus returns bool, libyaul void; a statement works for both.
	smpc_peripheral_process();
}

// --- Expectation types ---

#define MAX_EXPECTED_DATA	6
#define MAX_CONNECTORS		6
#define CASE_COUNT			10

typedef struct expected_device {
	uint8_t connector;		// 1-based connector on the multitap; 0 when straight on the port
	uint8_t id;				// the ID byte the SMPC sent
	uint8_t size;			// data bytes
	uint8_t data[MAX_EXPECTED_DATA];
} expected_device_t;

typedef enum { EXPECT_NOTHING, EXPECT_DIRECT, EXPECT_MULTITAP } expect_kind_t;

typedef struct expected_port {
	expect_kind_t kind;
	expected_device_t direct;		// EXPECT_DIRECT
	uint8_t count;					// EXPECT_MULTITAP: devices listed
	expected_device_t list[MAX_CONNECTORS];	// EXPECT_MULTITAP, in connector order
} expected_port_t;

// --- Matching ---

// Compare one parsed peripheral against the expected device.
// On the first mismatch, prints the port, connector, field, expected and got values.
static bool device_matches(const char *name, int port, const smpc_peripheral_t *p, const expected_device_t *e, bool behind_tap) {
	if ((int)p->connected != 1) {
		failf(name, "port %d connector %d: connected is %d, expected 1", port, (int)e->connector, (int)p->connected);
		return false;
	}
	if ((int)p->type != (int)e->id) {
		failf(name, "port %d connector %d: type is 0x%02X, expected 0x%02X", port, (int)e->connector, (unsigned)p->type, (unsigned)e->id);
		return false;
	}
	if ((int)p->size != (int)e->size) {
		failf(name, "port %d connector %d: size is %d, expected %d", port, (int)e->connector, (int)p->size, (int)e->size);
		return false;
	}
	for (int j = 0; j < (int)e->size; j++) {
		if (p->data[j] != (uint8_t)(e->data[j] ^ TEST_DATA_XOR)) {
			failf(name, "port %d connector %d: data[%d] is 0x%02X, expected 0x%02X",
				  port, (int)e->connector, j,
				  (unsigned)p->data[j], (unsigned)(e->data[j] ^ TEST_DATA_XOR));
			return false;
		}
	}
	if (behind_tap && (int)p->port != (int)e->connector) {
		failf(name, "port %d: connector field is %d, expected %d", port, (int)p->port, (int)e->connector);
		return false;
	}
	return true;
}

// Compare one port's parsed state against the expected port.
static bool port_matches(const char *name, int port_index, const expected_port_t *e) {
	const smpc_peripheral_port_t *pp = &__smpc_peripheral_ports[port_index];
	int port = port_index + 1;

	switch (e->kind) {
	case EXPECT_NOTHING:
		if (pp->peripheral->connected != 0) {
			failf(name, "port %d: peripheral->connected is %d, expected 0", port, (int)pp->peripheral->connected);
			return false;
		}
		if (!TAILQ_EMPTY(&pp->peripherals)) {
			failf(name, "port %d: peripheral list is not empty", port);
			return false;
		}
		return true;

	case EXPECT_DIRECT:
		if (!device_matches(name, port, pp->peripheral, &e->direct, false)) {
			return false;
		}
		if (!TAILQ_EMPTY(&pp->peripherals)) {
			int stale = 0;
			const smpc_peripheral_t *p;
			TAILQ_FOREACH(p, &pp->peripherals, peripherals) {
				stale++;
				if (stale >= 16) break;
			}
			failf(name, "port %d: %d stale devices listed", port, stale);
			return false;
		}
		return true;

	case EXPECT_MULTITAP: {
		int listed = 0;
		const smpc_peripheral_t *p;
		TAILQ_FOREACH(p, &pp->peripherals, peripherals) {
			if (listed >= 16) break;
			if (listed < (int)e->count) {
				if (!device_matches(name, port, p, &e->list[listed], true)) {
					return false;
				}
				if (p->parent != pp) {
					failf(name, "port %d connector %d: parent pointer mismatch", port, (int)e->list[listed].connector);
					return false;
				}
			}
			listed++;
		}
		if (listed != (int)e->count) {
			failf(name, "port %d: listed %d devices, expected %u", port, listed, (unsigned)e->count);
			return false;
		}
		if ((int)pp->peripheral->connected != (int)e->count) {
			failf(name, "port %d: peripheral->connected is %d, expected %u", port, (int)pp->peripheral->connected, (unsigned)e->count);
			return false;
		}
		return true;
	}
	}
	return true;
}

// Run one case: deliver the frame, then check both ports.
static void run_case(const char *name, const uint8_t *bytes, size_t count, const expected_port_t *port1, const expected_port_t *port2) {
	deliver_frame(bytes, count);
	if (port_matches(name, 0, port1) && port_matches(name, 1, port2)) {
		ok(name);
	}
}

// --- Test cases ---
// The 6P cases keep each port to 15 bytes or fewer, because the 6P is read in the SMPC's 15-byte
// port mode (ST-169 table 3.9) and the test does not guess what that mode does to longer data;
// cases 1, 2, 3 and 10 are the control (a pad straight on the port, whose answer is known).

// Case 1: a standard pad straight on port 1, nothing on port 2.
static const uint8_t case1_bytes[] = {
	PORT_DIRECT, ID_PAD_BYTE, 0x7E, 0xFC,
	PORT_NOTHING
};
static const expected_port_t case1_port1 = {
	.kind = EXPECT_DIRECT,
	.direct = { .connector = 0, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7E, 0xFC } },
};
static const expected_port_t case1_port2 = {
	.kind = EXPECT_NOTHING,
};

// Case 2: a 3D pad straight on port 2, nothing on port 1.
static const uint8_t case2_bytes[] = {
	PORT_NOTHING,
	PORT_DIRECT, ID_3D_PAD_BYTE, 0x7D, 0xFC, 0x80, 0x81, 0x10, 0x20
};
static const expected_port_t case2_port1 = {
	.kind = EXPECT_NOTHING,
};
static const expected_port_t case2_port2 = {
	.kind = EXPECT_DIRECT,
	.direct = { .connector = 0, .id = ID_3D_PAD_BYTE, .size = ANALOG_PAD_DATA_SIZE, .data = { 0x7D, 0xFC, 0x80, 0x81, 0x10, 0x20 } },
};

// Case 3: nothing on either port.
static const uint8_t case3_bytes[] = {
	PORT_NOTHING,
	PORT_NOTHING
};
static const expected_port_t case3_port1 = {
	.kind = EXPECT_NOTHING,
};
static const expected_port_t case3_port2 = {
	.kind = EXPECT_NOTHING,
};

// Case 4: SEGA Tap on port 1 with all four connectors filled; pad straight on port 2.
static const uint8_t case4_bytes[] = {
	PORT_SEGA_TAP,
		ID_PAD_BYTE, 0x7E, 0xFC,
		ID_PAD_BYTE, 0x7D, 0xFC,
		ID_PAD_BYTE, 0x7B, 0xFC,
		ID_PAD_BYTE, 0x77, 0xFC,
	PORT_DIRECT, ID_PAD_BYTE, 0x6F, 0xFC
};
static const expected_port_t case4_port1 = {
	.kind = EXPECT_MULTITAP,
	.count = 4,
	.list = {
		{ .connector = 1, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7E, 0xFC } },
		{ .connector = 2, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7D, 0xFC } },
		{ .connector = 3, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7B, 0xFC } },
		{ .connector = 4, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x77, 0xFC } },
	},
};
static const expected_port_t case4_port2 = {
	.kind = EXPECT_DIRECT,
	.direct = { .connector = 0, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x6F, 0xFC } },
};

// Case 5: SEGA Tap on port 1 with gaps (connectors 2 and 4 empty); pad straight on port 2.
static const uint8_t case5_bytes[] = {
	PORT_SEGA_TAP,
		ID_PAD_BYTE, 0x7E, 0xFC,
		ID_EMPTY_BYTE,
		ID_PAD_BYTE, 0x7B, 0xFC,
		ID_EMPTY_BYTE,
	PORT_DIRECT, ID_PAD_BYTE, 0x6F, 0xFC
};
static const expected_port_t case5_port1 = {
	.kind = EXPECT_MULTITAP,
	.count = 2,
	.list = {
		{ .connector = 1, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7E, 0xFC } },
		{ .connector = 3, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7B, 0xFC } },
	},
};
static const expected_port_t case5_port2 = {
	.kind = EXPECT_DIRECT,
	.direct = { .connector = 0, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x6F, 0xFC } },
};

// Case 6: pad straight on port 1; SEGA Tap on port 2 with a mouse on connector 2 and a pad on 3.
static const uint8_t case6_bytes[] = {
	PORT_DIRECT, ID_PAD_BYTE, 0x7E, 0xFC,
	PORT_SEGA_TAP,
		ID_EMPTY_BYTE,
		ID_MOUSE_BYTE, 0x01, 0x10, 0x20,
		ID_PAD_BYTE, 0x7B, 0xFC,
		ID_EMPTY_BYTE
};
static const expected_port_t case6_port1 = {
	.kind = EXPECT_DIRECT,
	.direct = { .connector = 0, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7E, 0xFC } },
};
static const expected_port_t case6_port2 = {
	.kind = EXPECT_MULTITAP,
	.count = 2,
	.list = {
		{ .connector = 2, .id = ID_MOUSE_BYTE, .size = MOUSE_DATA_SIZE, .data = { 0x01, 0x10, 0x20 } },
		{ .connector = 3, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7B, 0xFC } },
	},
};

// Case 7: pad straight on port 1; 6P on port 2 with gaps (connectors 2, 3, 5 empty).
static const uint8_t case7_bytes[] = {
	PORT_DIRECT, ID_PAD_BYTE, 0x7E, 0xFC,
	PORT_6P,
		ID_PAD_BYTE, 0x7D, 0xFC,
		ID_EMPTY_BYTE,
		ID_EMPTY_BYTE,
		ID_PAD_BYTE, 0x77, 0xFC,
		ID_EMPTY_BYTE,
		ID_PAD_BYTE, 0x6F, 0xFC
};
static const expected_port_t case7_port1 = {
	.kind = EXPECT_DIRECT,
	.direct = { .connector = 0, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7E, 0xFC } },
};
static const expected_port_t case7_port2 = {
	.kind = EXPECT_MULTITAP,
	.count = 3,
	.list = {
		{ .connector = 1, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7D, 0xFC } },
		{ .connector = 4, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x77, 0xFC } },
		{ .connector = 6, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x6F, 0xFC } },
	},
};

// Case 8: 6P on port 1 with a 3D pad on connector 1 and a standard pad on connector 6;
//         pad straight on port 2.
static const uint8_t case8_bytes[] = {
	PORT_6P,
		ID_3D_PAD_BYTE, 0x7D, 0xFC, 0x80, 0x81, 0x10, 0x20,
		ID_EMPTY_BYTE,
		ID_EMPTY_BYTE,
		ID_EMPTY_BYTE,
		ID_EMPTY_BYTE,
		ID_PAD_BYTE, 0x77, 0xFC,
	PORT_DIRECT, ID_PAD_BYTE, 0x6F, 0xFC
};
static const expected_port_t case8_port1 = {
	.kind = EXPECT_MULTITAP,
	.count = 2,
	.list = {
		{ .connector = 1, .id = ID_3D_PAD_BYTE, .size = ANALOG_PAD_DATA_SIZE, .data = { 0x7D, 0xFC, 0x80, 0x81, 0x10, 0x20 } },
		{ .connector = 6, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x77, 0xFC } },
	},
};
static const expected_port_t case8_port2 = {
	.kind = EXPECT_DIRECT,
	.direct = { .connector = 0, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x6F, 0xFC } },
};

// Case 9: SEGA Tap on both ports, each with one gap.
static const uint8_t case9_bytes[] = {
	PORT_SEGA_TAP,
		ID_PAD_BYTE, 0x7E, 0xFC,
		ID_EMPTY_BYTE,
		ID_EMPTY_BYTE,
		ID_PAD_BYTE, 0x7B, 0xFC,
	PORT_SEGA_TAP,
		ID_EMPTY_BYTE,
		ID_PAD_BYTE, 0x77, 0xFC,
		ID_EMPTY_BYTE,
		ID_EMPTY_BYTE
};
static const expected_port_t case9_port1 = {
	.kind = EXPECT_MULTITAP,
	.count = 2,
	.list = {
		{ .connector = 1, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7E, 0xFC } },
		{ .connector = 4, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7B, 0xFC } },
	},
};
static const expected_port_t case9_port2 = {
	.kind = EXPECT_MULTITAP,
	.count = 1,
	.list = {
		{ .connector = 2, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x77, 0xFC } },
	},
};

// Case 10: same frame as case 1, delivered after the multitap frames. A pad straight on the port
//          must leave no device from an earlier frame listed.
static const uint8_t case10_bytes[] = {
	PORT_DIRECT, ID_PAD_BYTE, 0x7E, 0xFC,
	PORT_NOTHING
};
static const expected_port_t case10_port1 = {
	.kind = EXPECT_DIRECT,
	.direct = { .connector = 0, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7E, 0xFC } },
};
static const expected_port_t case10_port2 = {
	.kind = EXPECT_NOTHING,
};

// --- main ---

int main(void) {
	memset(g_smpc_regs, 0, sizeof g_smpc_regs);
	smpc_peripheral_init();

	run_case("control_direct_pad_port1", case1_bytes, sizeof case1_bytes, &case1_port1, &case1_port2);
	run_case("control_direct_analog_port2", case2_bytes, sizeof case2_bytes, &case2_port1, &case2_port2);
	run_case("control_nothing", case3_bytes, sizeof case3_bytes, &case3_port1, &case3_port2);
	run_case("tap_full_port1", case4_bytes, sizeof case4_bytes, &case4_port1, &case4_port2);
	run_case("tap_gaps_port1", case5_bytes, sizeof case5_bytes, &case5_port1, &case5_port2);
	run_case("tap_mouse_port2", case6_bytes, sizeof case6_bytes, &case6_port1, &case6_port2);
	run_case("sixp_gaps_port2", case7_bytes, sizeof case7_bytes, &case7_port1, &case7_port2);
	run_case("sixp_analog_port1", case8_bytes, sizeof case8_bytes, &case8_port1, &case8_port2);
	run_case("two_taps", case9_bytes, sizeof case9_bytes, &case9_port1, &case9_port2);
	run_case("control_direct_pad_port1_again", case10_bytes, sizeof case10_bytes, &case10_port1, &case10_port2);

	if (g_failed) {
		printf("%d of %d checks failed\n", g_fail_count, CASE_COUNT);
	}
	return g_failed ? 1 : 0;
}
