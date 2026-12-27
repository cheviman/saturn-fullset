/**
 *    Name:         smpc_test.c
 *    Description:  Host-side tests for the SMPC peripheral parser: feeds INTBACK frames through the
 *                  System Manager handler and checks that __smpc_peripheral_ports[0] and [1] list the
 *                  correct devices, catching issue #77 (peripherals behind a multitap missing from the
 *                  list); then the *_get and *_port getters on a connected peripheral with known bytes and
 *                  on one with no data of its own, which libyaul read as every button held (#461); and the
 *                  held and released of each pad behind a multitap across INTBACKs, from its own connector's
 *                  previous bytes (#467); and a 3D pad switching between digital and analog mode, whose axes have no
 *                  previous bytes after a digital reading (#557).
 *    Version:      0.6.0
 *    Created:      20-11-2026
 *    Modified:     26-12-2026 (0.6.0: the IDs of what each port has directly on it, #1071)
 *                  23-12-2026 (0.5.0: smpc_peripheral_steady_set's collections, #998)
 *                  22-12-2026 (0.4.5: previous_data is a pointer, #919; the port lines and the queued command stood
 *                  in for, without which it had not linked since #932)
 *                  13-12-2026 (0.4.0: the 3D pad's mode switch, #557)
 *                  13-12-2026 (0.4.1: smpc_smc_claim's stand-in, #745)
 *                  13-12-2026 (0.4.2: the 3D pad's frames as the console's dump gives them, #747)
 *                  14-12-2026 (0.4.3: the standard pad's byte 2 at rest is FFH, as the console gives it, #756)
 *                  16-12-2026 (0.4.4: the FRT and VDP2 reads of the INTBACK after the callbacks stood in for, #835)
 *    Author:       Sebastian Toyos
 */

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <sys/queue.h>

#include <cpu/frt.h>
#include <scu/ic.h>
#include <vdp2/tvmd.h>
#include <vdp-internal.h>
#include <smpc/map.h>
#include <smpc/peripheral.h>

#include "memb.h"
#include "memb-internal.h"

#if TEST_GETTERS
#include "smpc-internal.h"
#endif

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

// Janus's smpc_smc_claim (smpc_smc.c, #745) takes SF under a TAS.B lock against the other CPU; the PC has one
// caller and no TAS.B, so SF alone stands in for it: read at 0, then set.
bool smpc_smc_claim(bool spin) {
	(void)spin;
	if ((host_smpc_read8(SMPC(SF)) & 0x01) != 0) {
		return false;
	}
	host_smpc_write8(SMPC(SF), 0x01);
	return true;
}

// smpc_smc.c's queued command and smpc_port.c's port lines (#932): no command is queued and no port is in SH-2
// direct mode on the PC.
bool __smpc_smc_queued(void) {
	return false;
}

void __smpc_smc_queue_send(void) {
}

void __smpc_port_init(void) {
}

void __smpc_port_guns_iosel(uint8_t bits) {
	(void)bits;
}

void __smpc_port_guns_exle(uint8_t bits) {
	(void)bits;
}

uint8_t __smpc_port_direct(void) {
	return 0;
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

// Called once, where the parser first lowers the mask from the VBLANK-IN's level: an interrupt that waited (#998)
static void (*g_unmasked)(void) = NULL;

void cpu_intc_mask_set(uint8_t mask) {
	const uint8_t before = g_intc_mask;

	g_intc_mask = mask;
	if (before == 15 && mask < before && g_unmasked != NULL) {
		void (* const waited)(void) = g_unmasked;

		g_unmasked = NULL;
		waited();
	}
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

// The INTBACK after the VBLANK-IN callbacks (#835) reads the FRT and the VDP2; the test never runs that VBLANK-IN
// path either (sdk/tests/intback_after.py checks it on the emulator). If it ran: no counts in a millisecond, Janus's
// "FRT on an external clock", so no hold is waited, and the display on inside the V blank, so the INTBACK goes out.
uint16_t cpu_frt_count_get(void) {
	return 0;
}

uint16_t cpu_frt_count_1ms_get(void) {
	return 0;
}

bool vdp2_tvmd_display(void) {
	return true;
}

bool vdp2_tvmd_vblank_in(void) {
	return true;
}

bool __vdp2_tvmd_vcount_blank(void) {
	return true;
}

uint32_t __vdp2_tvmd_vblank_us(void) {
	return 0;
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
// A pad's byte 2 with no button pressed: FFH, as the console gave it for a standard pad alone on port 1 and for
// a 3D pad in both modes (tests/smpc_pad_dump, SAROO, 13-12-2026, #747). Janus reads bits 7 to 3 as R, X,
// Y, Z and L (PERIPHERAL_DIGITAL_*) and no button from bits 2 to 0. Before #756 the frames had FCH there.
#define PAD_NONE_BYTE1		0xFF
#define PAD_NONE_BYTE1_GOT	0x00	/* the getters' byte 2 for it, turned around (~0xFF, written out: MSVC's C4310) */
#define SR_STATUS_BATCH		0x60	/* bit 7 0: this batch is the SMPC status; bit 5 NPE 1: peripheral data follows */
#define SR_LAST_PERIPHERAL	0xC0	/* bit 7 1: peripheral data; bit 5 NPE 0: nothing left (the native emulator's
										sequence, emu/src/system_bus/system_bus.cpp, measured against games) */

// --- Frame delivery ---

// One INTBACK's collection through the driver's handler: status batch then peripheral batch.
static void collect_frame(const uint8_t *bytes, size_t count) {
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
}

// Deliver one INTBACK frame, then let the parser process it.
static void deliver_frame(const uint8_t *bytes, size_t count) {
	collect_frame(bytes, count);

	// Janus returns bool, libyaul void; a statement works for both.
	smpc_peripheral_process();
}

// --- Expectation types ---

#define MAX_EXPECTED_DATA	6
#define MAX_CONNECTORS		6
#define CASE_COUNT			10
#if TEST_GETTERS
#define GETTER_CASE_COUNT	17
#else
#define GETTER_CASE_COUNT	0
#endif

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
	PORT_DIRECT, ID_PAD_BYTE, 0x7E, PAD_NONE_BYTE1,
	PORT_NOTHING
};
static const expected_port_t case1_port1 = {
	.kind = EXPECT_DIRECT,
	.direct = { .connector = 0, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7E, PAD_NONE_BYTE1 } },
};
static const expected_port_t case1_port2 = {
	.kind = EXPECT_NOTHING,
};

// Case 2: a 3D pad straight on port 2, nothing on port 1.
static const uint8_t case2_bytes[] = {
	PORT_NOTHING,
	PORT_DIRECT, ID_3D_PAD_BYTE, 0x7D, PAD_NONE_BYTE1, 0x80, 0x81, 0x10, 0x20
};
static const expected_port_t case2_port1 = {
	.kind = EXPECT_NOTHING,
};
static const expected_port_t case2_port2 = {
	.kind = EXPECT_DIRECT,
	.direct = { .connector = 0, .id = ID_3D_PAD_BYTE, .size = ANALOG_PAD_DATA_SIZE, .data = { 0x7D, PAD_NONE_BYTE1, 0x80, 0x81, 0x10, 0x20 } },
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
		ID_PAD_BYTE, 0x7E, PAD_NONE_BYTE1,
		ID_PAD_BYTE, 0x7D, PAD_NONE_BYTE1,
		ID_PAD_BYTE, 0x7B, PAD_NONE_BYTE1,
		ID_PAD_BYTE, 0x77, PAD_NONE_BYTE1,
	PORT_DIRECT, ID_PAD_BYTE, 0x6F, PAD_NONE_BYTE1
};
static const expected_port_t case4_port1 = {
	.kind = EXPECT_MULTITAP,
	.count = 4,
	.list = {
		{ .connector = 1, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7E, PAD_NONE_BYTE1 } },
		{ .connector = 2, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7D, PAD_NONE_BYTE1 } },
		{ .connector = 3, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7B, PAD_NONE_BYTE1 } },
		{ .connector = 4, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x77, PAD_NONE_BYTE1 } },
	},
};
static const expected_port_t case4_port2 = {
	.kind = EXPECT_DIRECT,
	.direct = { .connector = 0, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x6F, PAD_NONE_BYTE1 } },
};

// Case 5: SEGA Tap on port 1 with gaps (connectors 2 and 4 empty); pad straight on port 2.
static const uint8_t case5_bytes[] = {
	PORT_SEGA_TAP,
		ID_PAD_BYTE, 0x7E, PAD_NONE_BYTE1,
		ID_EMPTY_BYTE,
		ID_PAD_BYTE, 0x7B, PAD_NONE_BYTE1,
		ID_EMPTY_BYTE,
	PORT_DIRECT, ID_PAD_BYTE, 0x6F, PAD_NONE_BYTE1
};
static const expected_port_t case5_port1 = {
	.kind = EXPECT_MULTITAP,
	.count = 2,
	.list = {
		{ .connector = 1, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7E, PAD_NONE_BYTE1 } },
		{ .connector = 3, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7B, PAD_NONE_BYTE1 } },
	},
};
static const expected_port_t case5_port2 = {
	.kind = EXPECT_DIRECT,
	.direct = { .connector = 0, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x6F, PAD_NONE_BYTE1 } },
};

// Case 6: pad straight on port 1; SEGA Tap on port 2 with a mouse on connector 2 and a pad on 3.
static const uint8_t case6_bytes[] = {
	PORT_DIRECT, ID_PAD_BYTE, 0x7E, PAD_NONE_BYTE1,
	PORT_SEGA_TAP,
		ID_EMPTY_BYTE,
		ID_MOUSE_BYTE, 0x01, 0x10, 0x20,
		ID_PAD_BYTE, 0x7B, PAD_NONE_BYTE1,
		ID_EMPTY_BYTE
};
static const expected_port_t case6_port1 = {
	.kind = EXPECT_DIRECT,
	.direct = { .connector = 0, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7E, PAD_NONE_BYTE1 } },
};
static const expected_port_t case6_port2 = {
	.kind = EXPECT_MULTITAP,
	.count = 2,
	.list = {
		{ .connector = 2, .id = ID_MOUSE_BYTE, .size = MOUSE_DATA_SIZE, .data = { 0x01, 0x10, 0x20 } },
		{ .connector = 3, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7B, PAD_NONE_BYTE1 } },
	},
};

// Case 7: pad straight on port 1; 6P on port 2 with gaps (connectors 2, 3, 5 empty).
static const uint8_t case7_bytes[] = {
	PORT_DIRECT, ID_PAD_BYTE, 0x7E, PAD_NONE_BYTE1,
	PORT_6P,
		ID_PAD_BYTE, 0x7D, PAD_NONE_BYTE1,
		ID_EMPTY_BYTE,
		ID_EMPTY_BYTE,
		ID_PAD_BYTE, 0x77, PAD_NONE_BYTE1,
		ID_EMPTY_BYTE,
		ID_PAD_BYTE, 0x6F, PAD_NONE_BYTE1
};
static const expected_port_t case7_port1 = {
	.kind = EXPECT_DIRECT,
	.direct = { .connector = 0, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7E, PAD_NONE_BYTE1 } },
};
static const expected_port_t case7_port2 = {
	.kind = EXPECT_MULTITAP,
	.count = 3,
	.list = {
		{ .connector = 1, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7D, PAD_NONE_BYTE1 } },
		{ .connector = 4, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x77, PAD_NONE_BYTE1 } },
		{ .connector = 6, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x6F, PAD_NONE_BYTE1 } },
	},
};

// Case 8: 6P on port 1 with a 3D pad on connector 1 and a standard pad on connector 6;
//         pad straight on port 2.
static const uint8_t case8_bytes[] = {
	PORT_6P,
		ID_3D_PAD_BYTE, 0x7D, PAD_NONE_BYTE1, 0x80, 0x81, 0x10, 0x20,
		ID_EMPTY_BYTE,
		ID_EMPTY_BYTE,
		ID_EMPTY_BYTE,
		ID_EMPTY_BYTE,
		ID_PAD_BYTE, 0x77, PAD_NONE_BYTE1,
	PORT_DIRECT, ID_PAD_BYTE, 0x6F, PAD_NONE_BYTE1
};
static const expected_port_t case8_port1 = {
	.kind = EXPECT_MULTITAP,
	.count = 2,
	.list = {
		{ .connector = 1, .id = ID_3D_PAD_BYTE, .size = ANALOG_PAD_DATA_SIZE, .data = { 0x7D, PAD_NONE_BYTE1, 0x80, 0x81, 0x10, 0x20 } },
		{ .connector = 6, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x77, PAD_NONE_BYTE1 } },
	},
};
static const expected_port_t case8_port2 = {
	.kind = EXPECT_DIRECT,
	.direct = { .connector = 0, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x6F, PAD_NONE_BYTE1 } },
};

// Case 9: SEGA Tap on both ports, each with one gap.
static const uint8_t case9_bytes[] = {
	PORT_SEGA_TAP,
		ID_PAD_BYTE, 0x7E, PAD_NONE_BYTE1,
		ID_EMPTY_BYTE,
		ID_EMPTY_BYTE,
		ID_PAD_BYTE, 0x7B, PAD_NONE_BYTE1,
	PORT_SEGA_TAP,
		ID_EMPTY_BYTE,
		ID_PAD_BYTE, 0x77, PAD_NONE_BYTE1,
		ID_EMPTY_BYTE,
		ID_EMPTY_BYTE
};
static const expected_port_t case9_port1 = {
	.kind = EXPECT_MULTITAP,
	.count = 2,
	.list = {
		{ .connector = 1, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7E, PAD_NONE_BYTE1 } },
		{ .connector = 4, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7B, PAD_NONE_BYTE1 } },
	},
};
static const expected_port_t case9_port2 = {
	.kind = EXPECT_MULTITAP,
	.count = 1,
	.list = {
		{ .connector = 2, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x77, PAD_NONE_BYTE1 } },
	},
};

// Case 10: same frame as case 1, delivered after the multitap frames. A pad straight on the port
//          must leave no device from an earlier frame listed.
static const uint8_t case10_bytes[] = {
	PORT_DIRECT, ID_PAD_BYTE, 0x7E, PAD_NONE_BYTE1,
	PORT_NOTHING
};
static const expected_port_t case10_port1 = {
	.kind = EXPECT_DIRECT,
	.direct = { .connector = 0, .id = ID_PAD_BYTE, .size = PAD_DATA_SIZE, .data = { 0x7E, PAD_NONE_BYTE1 } },
};
static const expected_port_t case10_port2 = {
	.kind = EXPECT_NOTHING,
};

#if TEST_GETTERS
// --- Getters (#461) ---
// What the getters give is worked out here from ST-169's data formats, not read back from Janus: a pad
// button is 0 when pressed (section 3.3), a mouse button 1 (table 3.16), an axis or the wheel a plain value.

#define PAD_A_HELD_BYTE0	0xFB	/* byte 1 of a standard pad with A pressed: bit 2 is A, 0 when pressed */
#define PAD_RIGHT_B_BYTE0	0x7E	/* byte 1 with Right (bit 7) and B (bit 0) pressed: case 4's first pad */
#define PAD_RIGHT_UP_BYTE0	0x6F	/* byte 1 with Right (bit 7) and Up (bit 4) pressed: case 8's port 2 */
#define AXIS_CENTER		127		/* the 3D pad's stick at rest (libyaul's PERIPHERAL_ANALOG_*_AXIS_CENTER) */
#define WHEEL_CENTER_BYTE	0x7F	/* the Arcade Racer's wheel at its centre (Arcade Racer bulletin) */

static bool digital_is(const char *name, const char *what, const smpc_peripheral_digital_t *d,
		       bool connected, uint16_t pressed, uint16_t held, uint16_t released) {
	if ((d->connected != 0) != connected) {
		failf(name, "%s: connected is %d, expected %d", what, (int)d->connected, (int)connected);
		return false;
	}
	if (d->pressed.raw != pressed || d->held.raw != held || d->released.raw != released) {
		failf(name, "%s: pressed 0x%04X held 0x%04X released 0x%04X, expected 0x%04X 0x%04X 0x%04X", what,
		      (unsigned)d->pressed.raw, (unsigned)d->held.raw, (unsigned)d->released.raw,
		      (unsigned)pressed, (unsigned)held, (unsigned)released);
		return false;
	}
	return true;
}

static bool bytes_are(const char *name, const char *what, const uint8_t *got, const uint8_t *expected, int count) {
	for (int i = 0; i < count; i++) {
		if (got[i] != expected[i]) {
			failf(name, "%s: byte %d is 0x%02X, expected 0x%02X", what, i, (unsigned)got[i], (unsigned)expected[i]);
			return false;
		}
	}
	return true;
}

static bool analog_is(const char *name, const char *what, const smpc_peripheral_analog_t *a, bool connected,
		      const uint8_t pressed[ANALOG_PAD_DATA_SIZE], const uint8_t previous[ANALOG_PAD_DATA_SIZE],
		      uint16_t held, uint16_t released) {
	if ((a->connected != 0) != connected) {
		failf(name, "%s: connected is %d, expected %d", what, (int)a->connected, (int)connected);
		return false;
	}
	if (!bytes_are(name, what, a->pressed.raw, pressed, ANALOG_PAD_DATA_SIZE) ||
	    !bytes_are(name, what, a->previous.pressed.raw, previous, ANALOG_PAD_DATA_SIZE)) {
		return false;
	}
	if (a->held.raw != held || a->released.raw != released) {
		failf(name, "%s: held 0x%04X released 0x%04X, expected 0x%04X 0x%04X", what,
		      (unsigned)a->held.raw, (unsigned)a->released.raw, (unsigned)held, (unsigned)released);
		return false;
	}
	return true;
}

static const uint8_t g_analog_rest[ANALOG_PAD_DATA_SIZE] = { 0x00, 0x00, AXIS_CENTER, AXIS_CENTER, 0x00, 0x00 };

// A pad on port 1 with A pressed in two frames running; nothing on port 2, which earlier cases left with a
// pad's bytes (case 8). The control: a connected pad whose answer is known.
static const uint8_t getters_pad_bytes[] = {
	PORT_DIRECT, ID_PAD_BYTE, PAD_A_HELD_BYTE0, PAD_NONE_BYTE1,
	PORT_NOTHING
};

static void getters_pad(void) {
	const char *name = "getters_pad_a_held_control";
	smpc_peripheral_digital_t d;

	deliver_frame(getters_pad_bytes, sizeof getters_pad_bytes);
	deliver_frame(getters_pad_bytes, sizeof getters_pad_bytes);
	smpc_peripheral_digital_port(1, &d);
	if (!digital_is(name, "port 1", &d, true, PERIPHERAL_DIGITAL_A, PERIPHERAL_DIGITAL_A, 0)) {
		return;
	}
	ok(name);

	name = "getters_digital_port_empty_after_a_pad";
	smpc_peripheral_digital_port(2, &d);
	if (digital_is(name, "port 2", &d, false, 0, 0, 0)) {
		ok(name);
	}
}

// The pad on port 1 unplugged while A was held: the port keeps the pad's last bytes and size.
static const uint8_t getters_nothing_bytes[] = {
	PORT_NOTHING,
	PORT_NOTHING
};

static void getters_unplugged(void) {
	const char *name = "getters_digital_unplugged_while_held";
	smpc_peripheral_digital_t d;

	deliver_frame(getters_nothing_bytes, sizeof getters_nothing_bytes);
	smpc_peripheral_digital_port(1, &d);
	if (digital_is(name, "port 1", &d, false, 0, 0, 0)) {
		ok(name);
	}

	// Plugged in again with A pressed: the port had nothing the frame before, so nothing was pressed then and
	// A is not held yet (#467). Before, the previous bytes were the unplugged pad's, A held.
	name = "getters_digital_plugged_again";
	deliver_frame(getters_pad_bytes, sizeof getters_pad_bytes);
	smpc_peripheral_digital_port(1, &d);
	if (digital_is(name, "port 1", &d, true, PERIPHERAL_DIGITAL_A, 0, 0)) {
		ok(name);
	}
}

// A port nothing was ever plugged in to: every byte 0, as the parser's pool starts (#461's native run).
static void getters_never_connected(void) {
	const char *name = "getters_never_connected";
	smpc_peripheral_t p;
	memset(&p, 0, sizeof p);
	p.port = 1;

	smpc_peripheral_digital_t d;
	smpc_peripheral_digital_get(&p, &d);
	if (!digital_is(name, "digital", &d, false, 0, 0, 0)) {
		return;
	}

	smpc_peripheral_analog_t a;
	smpc_peripheral_analog_get(&p, &a);
	if (!analog_is(name, "analog", &a, false, g_analog_rest, g_analog_rest, 0, 0)) {
		return;
	}

	static const uint8_t zero[4] = { 0 };
	smpc_peripheral_keyboard_t k;
	smpc_peripheral_keyboard_get(&p, &k);
	if (k.connected || !bytes_are(name, "keyboard", k.raw, zero, (int)sizeof k.raw)) {
		if (k.connected) failf(name, "keyboard: connected");
		return;
	}

	smpc_peripheral_mouse_t m;
	smpc_peripheral_mouse_get(&p, &m);
	if (m.connected || !bytes_are(name, "mouse", m.raw, zero, (int)sizeof m.raw)) {
		if (m.connected) failf(name, "mouse: connected");
		return;
	}

	static const uint8_t racing_rest[3] = { 0x00, 0x00, WHEEL_CENTER_BYTE };
	smpc_peripheral_racing_t r;
	smpc_peripheral_racing_get(&p, &r);
	if (r.connected || !bytes_are(name, "racing", r.raw, racing_rest, (int)sizeof r.raw)) {
		if (r.connected) failf(name, "racing: connected");
		return;
	}
	ok(name);
}

// A 3D pad on port 2 with known bytes (the control), then unplugged.
static const uint8_t getters_analog_bytes[] = {
	PORT_NOTHING,
	PORT_DIRECT, ID_3D_PAD_BYTE, PAD_RIGHT_UP_BYTE0, PAD_NONE_BYTE1, 0x80, 0x81, 0x10, 0x20
};

static void getters_analog(void) {
	const char *name = "getters_analog_control";
	smpc_peripheral_analog_t a;

	deliver_frame(getters_analog_bytes, sizeof getters_analog_bytes);
	deliver_frame(getters_analog_bytes, sizeof getters_analog_bytes);
	smpc_peripheral_analog_port(2, &a);
	// Buttons inverted, the axes and triggers as sent; held in the digital layout: Right 0x8000, Up 0x1000.
	static const uint8_t pressed[ANALOG_PAD_DATA_SIZE] = {
		(uint8_t)~PAD_RIGHT_UP_BYTE0, PAD_NONE_BYTE1_GOT, 0x80, 0x81, 0x10, 0x20
	};
	if (!analog_is(name, "port 2", &a, true, pressed, pressed, PERIPHERAL_DIGITAL_RIGHT | PERIPHERAL_DIGITAL_UP, 0)) {
		return;
	}
	ok(name);

	name = "getters_analog_unplugged";
	deliver_frame(getters_nothing_bytes, sizeof getters_nothing_bytes);
	smpc_peripheral_analog_port(2, &a);
	if (analog_is(name, "port 2", &a, false, g_analog_rest, g_analog_rest, 0, 0)) {
		ok(name);
	}
}

// A 3D pad that switches modes on port 2 (#557): analog, digital, analog, digital, analog, its axes moved between
// the two analog readings each time. A byte past the size the peripheral had the INTBACK before has no earlier
// reading, so its previous value is this INTBACK's, as for a peripheral just plugged in (#467); the button bytes, in
// both modes, carry on. Before, the axes' previous bytes were those of the last time the pad was analog.
// The frames are a 3D pad's as the console gives them (tests/smpc_pad_dump, SAROO, 13-12-2026, #747): in digital mode
// ID 02H, the standard pad's, and 2 bytes; in analog mode ID 16H and 6 bytes, at rest FF FF 80 80 00 00. With no
// button pressed its second byte reads FFH in both modes (PAD_NONE_BYTE1), as the standard pad's does.
// The axes here are moved by hand between readings; only the console's rest values were dumped.
#define PAD_RIGHT_BYTE0		0x7F	/* byte 1 with Right (bit 7) pressed */
#define PAD_NONE_BYTE0		0xFF	/* byte 1 with no button pressed */
#define PAD_NONE_BYTE0_GOT	0x00	/* the getters' byte 1 for it, turned around (~0xFF, written out: MSVC's C4310) */

static const uint8_t mode_analog_1[] = {
	PORT_NOTHING,
	PORT_DIRECT, ID_3D_PAD_BYTE, PAD_NONE_BYTE0, PAD_NONE_BYTE1, 0x10, 0x20, 0x30, 0x40
};
static const uint8_t mode_digital_right[] = {
	PORT_NOTHING,
	PORT_DIRECT, ID_PAD_BYTE, PAD_RIGHT_BYTE0, PAD_NONE_BYTE1
};
static const uint8_t mode_analog_2[] = {
	PORT_NOTHING,
	PORT_DIRECT, ID_3D_PAD_BYTE, PAD_RIGHT_BYTE0, PAD_NONE_BYTE1, 0x90, 0xA0, 0xB0, 0xC0
};
static const uint8_t mode_analog_3[] = {
	PORT_NOTHING,
	PORT_DIRECT, ID_3D_PAD_BYTE, PAD_NONE_BYTE0, PAD_NONE_BYTE1, 0xE0, 0xD0, 0x05, 0x06
};

static void getters_analog_mode_switch(void) {
	const char *name = "getters_analog_mode_switch_held";
	smpc_peripheral_analog_t a;

	deliver_frame(mode_analog_1, sizeof mode_analog_1);
	deliver_frame(mode_digital_right, sizeof mode_digital_right);
	deliver_frame(mode_analog_2, sizeof mode_analog_2);
	smpc_peripheral_analog_port(2, &a);
	// Right pressed in digital mode and still in analog mode: held. The axes' previous bytes are this INTBACK's.
	static const uint8_t pressed_2[ANALOG_PAD_DATA_SIZE] = {
		(uint8_t)~PAD_RIGHT_BYTE0, PAD_NONE_BYTE1_GOT, 0x90, 0xA0, 0xB0, 0xC0
	};
	if (!analog_is(name, "analog after digital", &a, true, pressed_2, pressed_2, PERIPHERAL_DIGITAL_RIGHT, 0)) {
		return;
	}
	ok(name);

	name = "getters_analog_mode_switch_released";
	deliver_frame(mode_digital_right, sizeof mode_digital_right);
	deliver_frame(mode_analog_3, sizeof mode_analog_3);
	smpc_peripheral_analog_port(2, &a);
	// Right let go between the digital reading and this one: released. The previous buttons are the digital
	// reading's, the previous axes this INTBACK's, not mode_analog_2's.
	static const uint8_t pressed_3[ANALOG_PAD_DATA_SIZE] = {
		PAD_NONE_BYTE0_GOT, PAD_NONE_BYTE1_GOT, 0xE0, 0xD0, 0x05, 0x06
	};
	static const uint8_t previous_3[ANALOG_PAD_DATA_SIZE] = {
		(uint8_t)~PAD_RIGHT_BYTE0, PAD_NONE_BYTE1_GOT, 0xE0, 0xD0, 0x05, 0x06
	};
	if (analog_is(name, "analog after digital again", &a, true, pressed_3, previous_3, 0,
		      PERIPHERAL_DIGITAL_RIGHT)) {
		ok(name);
	}
}

// A SEGA Tap on port 1 (case 4's frame): the port's own entry has no pad data; its first pad has.
static void getters_tap(void) {
	const char *name = "getters_tap_entry";
	smpc_peripheral_digital_t d;

	deliver_frame(case4_bytes, sizeof case4_bytes);
	const int listed = (int)smpc_peripheral_raw_port(1)->peripheral->connected;
	if (listed != 4) {
		failf(name, "port 1: the tap's entry counts %d pads, expected 4", listed);
		return;
	}
	smpc_peripheral_digital_port(1, &d);
	if (!digital_is(name, "port 1", &d, true, 0, 0, 0)) {
		return;
	}
	const smpc_peripheral_t *first = TAILQ_FIRST(&smpc_peripheral_raw_port(1)->peripherals);
	if (first == NULL) {
		failf(name, "port 1: no pad listed behind the tap");
		return;
	}
	// Port 1 had nothing the frame before (getters_analog_unplugged): Right and B pressed, not held yet.
	smpc_peripheral_digital_get(first, &d);
	bool all = digital_is(name, "connector 1, first frame", &d, true, PERIPHERAL_DIGITAL_RIGHT | PERIPHERAL_DIGITAL_B,
			      0, 0);
	// The same frame again: held from connector 1's own previous bytes (#467).
	deliver_frame(case4_bytes, sizeof case4_bytes);
	first = TAILQ_FIRST(&smpc_peripheral_raw_port(1)->peripherals);
	if (first == NULL) {
		failf(name, "port 1: no pad listed behind the tap the second time");
		return;
	}
	smpc_peripheral_digital_get(first, &d);
	all &= digital_is(name, "connector 1, second frame", &d, true, PERIPHERAL_DIGITAL_RIGHT | PERIPHERAL_DIGITAL_B,
			  PERIPHERAL_DIGITAL_RIGHT | PERIPHERAL_DIGITAL_B, 0);
	if (all) {
		ok(name);
	}
}

// --- A pad behind a multitap keeps its own previous bytes (#467) ---
// A multitap's connectors come in connector order, each with its own SATURN peripheral ID, FFH for an empty one
// (ST-169-R1 figure 3.14 and table 3.7, pp.67-68; figure 3.19, p.73; table 3.17, p.82): a pad's previous bytes are
// those its connector had the INTBACK before, none when the connector was empty. Each frame gives every connector
// different buttons, so a pad that took another connector's previous bytes has the wrong held or released.

#define PAD_RIGHT_C_BYTE0	0x7D	/* Right (bit 7) and C (bit 1) pressed */
#define PAD_RIGHT_A_BYTE0	0x7B	/* Right (bit 7) and A (bit 2) pressed */
#define PAD_RIGHT_START_BYTE0	0x77	/* Right (bit 7) and Start (bit 3) pressed */
#define PAD_RIGHT_C_B_BYTE0	0x7C	/* Right, C and B pressed */
#define PAD_C_BYTE0		0xFD	/* C alone */
#define PAD_RIGHT_BYTE0		0x7F	/* Right alone */
#define PAD_A_BYTE0		0xFB	/* A alone */
#define PAD_NONE_BYTE0		0xFF	/* no button */

#define BTN_RIGHT_B	(PERIPHERAL_DIGITAL_RIGHT | PERIPHERAL_DIGITAL_B)
#define BTN_RIGHT_C	(PERIPHERAL_DIGITAL_RIGHT | PERIPHERAL_DIGITAL_C)
#define BTN_RIGHT_A	(PERIPHERAL_DIGITAL_RIGHT | PERIPHERAL_DIGITAL_A)
#define BTN_RIGHT_START	(PERIPHERAL_DIGITAL_RIGHT | PERIPHERAL_DIGITAL_START)
#define BTN_RIGHT_C_B	(PERIPHERAL_DIGITAL_RIGHT | PERIPHERAL_DIGITAL_C | PERIPHERAL_DIGITAL_B)

typedef struct tap_pad {
	uint8_t connector;	// 1-based
	uint16_t pressed;
	uint16_t held;
	uint16_t released;
} tap_pad_t;

// The pads listed behind port 1's multitap are exactly `pads`, in connector order, with these buttons.
static bool tap_pads_are(const char *name, const char *frame, const tap_pad_t *pads, int count) {
	const smpc_peripheral_port_t *pp = smpc_peripheral_raw_port(1);
	const smpc_peripheral_t *p;
	int listed = 0;
	TAILQ_FOREACH(p, &pp->peripherals, peripherals) {
		if (listed >= count) {
			failf(name, "%s: more than %d pads listed", frame, count);
			return false;
		}
		if ((int)p->port != (int)pads[listed].connector) {
			failf(name, "%s: pad %d is on connector %d, expected %d", frame, listed + 1, (int)p->port,
			      (int)pads[listed].connector);
			return false;
		}
		char what[48];
		snprintf(what, sizeof what, "%s, connector %d", frame, (int)p->port);
		smpc_peripheral_digital_t d;
		smpc_peripheral_digital_get(p, &d);
		if (!digital_is(name, what, &d, true, pads[listed].pressed, pads[listed].held, pads[listed].released)) {
			return false;
		}
		listed++;
	}
	if (listed != count) {
		failf(name, "%s: %d pads listed, expected %d", frame, listed, count);
		return false;
	}
	return true;
}

// Frame A: a SEGA Tap on port 1 with four pads, after a frame with nothing: none held or released yet.
static const uint8_t tap_frame_a[] = {
	PORT_SEGA_TAP,
		ID_PAD_BYTE, PAD_RIGHT_B_BYTE0, PAD_NONE_BYTE1,
		ID_PAD_BYTE, PAD_RIGHT_C_BYTE0, PAD_NONE_BYTE1,
		ID_PAD_BYTE, PAD_RIGHT_A_BYTE0, PAD_NONE_BYTE1,
		ID_PAD_BYTE, PAD_RIGHT_START_BYTE0, PAD_NONE_BYTE1,
	PORT_NOTHING
};
static const tap_pad_t tap_pads_a[] = {
	{ 1, BTN_RIGHT_B, 0, 0 },
	{ 2, BTN_RIGHT_C, 0, 0 },
	{ 3, BTN_RIGHT_A, 0, 0 },
	{ 4, BTN_RIGHT_START, 0, 0 },
};

// Frame B: connector 1 adds C, 2 lets go of Right, 3 is pulled out, 4 lets go of Start.
static const uint8_t tap_frame_b[] = {
	PORT_SEGA_TAP,
		ID_PAD_BYTE, PAD_RIGHT_C_B_BYTE0, PAD_NONE_BYTE1,
		ID_PAD_BYTE, PAD_C_BYTE0, PAD_NONE_BYTE1,
		ID_EMPTY_BYTE,
		ID_PAD_BYTE, PAD_RIGHT_BYTE0, PAD_NONE_BYTE1,
	PORT_NOTHING
};
static const tap_pad_t tap_pads_b[] = {
	{ 1, BTN_RIGHT_C_B, BTN_RIGHT_B, 0 },
	{ 2, PERIPHERAL_DIGITAL_C, PERIPHERAL_DIGITAL_C, PERIPHERAL_DIGITAL_RIGHT },
	{ 4, PERIPHERAL_DIGITAL_RIGHT, PERIPHERAL_DIGITAL_RIGHT, PERIPHERAL_DIGITAL_START },
};

// Frame C: connector 3 plugged in again with A pressed (empty the frame before: A not held), 4 lets go of
// everything, 1 and 2 as in frame B.
static const uint8_t tap_frame_c[] = {
	PORT_SEGA_TAP,
		ID_PAD_BYTE, PAD_RIGHT_C_B_BYTE0, PAD_NONE_BYTE1,
		ID_PAD_BYTE, PAD_C_BYTE0, PAD_NONE_BYTE1,
		ID_PAD_BYTE, PAD_A_BYTE0, PAD_NONE_BYTE1,
		ID_PAD_BYTE, PAD_NONE_BYTE0, PAD_NONE_BYTE1,
	PORT_NOTHING
};
static const tap_pad_t tap_pads_c[] = {
	{ 1, BTN_RIGHT_C_B, BTN_RIGHT_C_B, 0 },
	{ 2, PERIPHERAL_DIGITAL_C, PERIPHERAL_DIGITAL_C, 0 },
	{ 3, PERIPHERAL_DIGITAL_A, 0, 0 },
	{ 4, 0, 0, PERIPHERAL_DIGITAL_RIGHT },
};

static void getters_tap_frames(void) {
	const char *name = "getters_tap_frames_own_previous";

	// Every frame is checked, so a failure in one doesn't hide the next: A and C's connector 3 need "none"
	// after an empty connector, B and C's other connectors each connector's own bytes.
	bool all = true;
	deliver_frame(getters_nothing_bytes, sizeof getters_nothing_bytes);
	deliver_frame(tap_frame_a, sizeof tap_frame_a);
	all &= tap_pads_are(name, "frame A", tap_pads_a, (int)(sizeof tap_pads_a / sizeof tap_pads_a[0]));
	deliver_frame(tap_frame_b, sizeof tap_frame_b);
	all &= tap_pads_are(name, "frame B", tap_pads_b, (int)(sizeof tap_pads_b / sizeof tap_pads_b[0]));
	deliver_frame(tap_frame_c, sizeof tap_frame_c);
	all &= tap_pads_are(name, "frame C", tap_pads_c, (int)(sizeof tap_pads_c / sizeof tap_pads_c[0]));
	if (all) {
		ok(name);
	}
}

// A 6P with a pad on connector 5, then a SEGA Tap (four connectors: none 5th), then the 6P again: the pad on
// connector 5 had nothing the frame before, so A is not held (#467). The 6P is read in 15-byte port mode
// (ST-169-R1 table 3.9, p.72); each frame keeps the port under 15 bytes.
static const uint8_t sixp_c5_bytes[] = {
	PORT_6P,
		ID_EMPTY_BYTE,
		ID_EMPTY_BYTE,
		ID_EMPTY_BYTE,
		ID_EMPTY_BYTE,
		ID_PAD_BYTE, PAD_A_BYTE0, PAD_NONE_BYTE1,
		ID_EMPTY_BYTE,
	PORT_NOTHING
};
static const uint8_t tap_c1_bytes[] = {
	PORT_SEGA_TAP,
		ID_PAD_BYTE, PAD_A_BYTE0, PAD_NONE_BYTE1,
		ID_EMPTY_BYTE,
		ID_EMPTY_BYTE,
		ID_EMPTY_BYTE,
	PORT_NOTHING
};

static void getters_sixp_after_tap(void) {
	const char *name = "getters_sixp_connector_past_a_tap";

	bool all = true;
	deliver_frame(sixp_c5_bytes, sizeof sixp_c5_bytes);
	deliver_frame(sixp_c5_bytes, sizeof sixp_c5_bytes);
	static const tap_pad_t held_c5[] = { { 5, PERIPHERAL_DIGITAL_A, PERIPHERAL_DIGITAL_A, 0 } };
	all &= tap_pads_are(name, "6P twice (control)", held_c5, 1);
	deliver_frame(tap_c1_bytes, sizeof tap_c1_bytes);
	static const tap_pad_t tap_c1[] = { { 1, PERIPHERAL_DIGITAL_A, 0, 0 } };
	all &= tap_pads_are(name, "SEGA Tap", tap_c1, 1);
	deliver_frame(sixp_c5_bytes, sizeof sixp_c5_bytes);
	static const tap_pad_t again_c5[] = { { 5, PERIPHERAL_DIGITAL_A, 0, 0 } };
	all &= tap_pads_are(name, "6P again", again_c5, 1);
	if (all) {
		ok(name);
	}
}

// Keyboard, mouse and racing from a peripheral built by hand: connected with known bytes (the control),
// then the same bytes with connected 0, as a port keeps them after the device is unplugged.
static void getters_devices(void) {
	const char *name = "getters_devices_control";
	smpc_peripheral_t p;
	static uint8_t previous[sizeof p.data];
	memset(&p, 0, sizeof p);
	p.previous_data = previous;
	p.connected = 1;
	p.port = 1;

	// Keyboard (ST-169 table 3.20): two button bytes, the flag byte, the key number. Make flag and KEY_A.
	static const uint8_t keyboard_data[4] = { 0xFF, 0xFF, 0x0E, 0x1C };
	static const uint8_t keyboard_got[4] = { 0x00, 0x00, 0x0E, 0x1C };
	// Mouse (table 3.16): left button and X sign, then X and Y; already 1 when set.
	static const uint8_t mouse_data[3] = { 0x11, 0xF0, 0x05 };
	// Arcade Racer: Start pressed (bit 3 of byte 1 is 0), the wheel a little right of centre.
	static const uint8_t racing_data[3] = { 0xF7, 0xFF, 0x90 };
	static const uint8_t racing_got[3] = { 0x08, 0x00, 0x90 };

	smpc_peripheral_keyboard_t k;
	smpc_peripheral_mouse_t m;
	smpc_peripheral_racing_t r;

	memcpy(p.data, keyboard_data, sizeof keyboard_data);
	p.size = sizeof keyboard_data;
	smpc_peripheral_keyboard_get(&p, &k);
	if (!bytes_are(name, "keyboard", k.raw, keyboard_got, (int)sizeof k.raw)) return;
	memcpy(p.data, mouse_data, sizeof mouse_data);
	p.size = sizeof mouse_data;
	smpc_peripheral_mouse_get(&p, &m);
	if (!bytes_are(name, "mouse", m.raw, mouse_data, (int)sizeof m.raw)) return;
	memcpy(p.data, racing_data, sizeof racing_data);
	p.size = sizeof racing_data;
	smpc_peripheral_racing_get(&p, &r);
	if (!bytes_are(name, "racing", r.raw, racing_got, (int)sizeof r.raw)) return;
	ok(name);

	name = "getters_devices_unplugged";
	p.connected = 0;
	static const uint8_t zero[4] = { 0 };
	static const uint8_t racing_rest[3] = { 0x00, 0x00, WHEEL_CENTER_BYTE };
	memcpy(p.data, keyboard_data, sizeof keyboard_data);
	p.size = sizeof keyboard_data;
	smpc_peripheral_keyboard_get(&p, &k);
	if (!bytes_are(name, "keyboard", k.raw, zero, (int)sizeof k.raw)) return;
	memcpy(p.data, mouse_data, sizeof mouse_data);
	p.size = sizeof mouse_data;
	smpc_peripheral_mouse_get(&p, &m);
	if (!bytes_are(name, "mouse", m.raw, zero, (int)sizeof m.raw)) return;
	memcpy(p.data, racing_data, sizeof racing_data);
	p.size = sizeof racing_data;
	smpc_peripheral_racing_get(&p, &r);
	if (!bytes_are(name, "racing", r.raw, racing_rest, (int)sizeof r.raw)) return;
	ok(name);
}
#endif

#if TEST_GETTERS
// --- The steady way (#998): the collection that was whole at the last VBLANK-IN ---

extern uint32_t __smpc_peripheral_vblank_in(uint16_t vblank_in_frc);

static const uint8_t steady_a[] = { PORT_DIRECT, ID_PAD_BYTE, PAD_A_BYTE0, PAD_NONE_BYTE1, PORT_NOTHING };
static const uint8_t steady_c[] = { PORT_DIRECT, ID_PAD_BYTE, PAD_C_BYTE0, PAD_NONE_BYTE1, PORT_NOTHING };
static const uint8_t steady_none[] = { PORT_DIRECT, ID_PAD_BYTE, PAD_NONE_BYTE0, PAD_NONE_BYTE1, PORT_NOTHING };

// A V-blank-in with the SMPC free: the driver's step, which issues the field's INTBACK
static void steady_vblank_in(void) {
	const uint8_t level = g_intc_mask;

	reg_set(SMPC(SF), 0x00);
	g_intc_mask = 15;
	(void)__smpc_peripheral_vblank_in(0);
	g_intc_mask = level;
}

static bool steady_reads(const char *name, const char *what, bool fresh, uint8_t byte0) {
	const bool got = smpc_peripheral_process();
	const uint8_t data = __smpc_peripheral_ports[0].peripheral->data[0];

	if (got != fresh || data != byte0) {
		failf(name, "%s: process %d and byte 1 %02XH, %d and %02XH wanted", what, got, data, fresh, byte0);
		return false;
	}
	return true;
}

static bool g_steady_held_off;

// The V-blank-in that comes in the middle of a parse, and its INTBACK's collection. The SMPC's interrupt is level 8:
// with the mask at 8 or over it waits, and goes once the parse is done.
static void steady_vblank_in_inside(void) {
	steady_vblank_in();
	g_steady_held_off = g_intc_mask >= 8;
	if (!g_steady_held_off) {
		collect_frame(steady_none, sizeof steady_none);
	}
}

static void steady_collections(void) {
	const char *name = "steady_collections";
	bool all = true;

	// The default: the newest one, as soon as it is whole
	steady_vblank_in();
	collect_frame(steady_a, sizeof steady_a);
	all &= steady_reads(name, "default, after the collection", true, PAD_A_BYTE0);

	smpc_peripheral_steady_set(true);
	steady_vblank_in();
	all &= steady_reads(name, "steady, nothing new at the V-blank-in", false, PAD_A_BYTE0);
	collect_frame(steady_c, sizeof steady_c);
	all &= steady_reads(name, "steady, a collection since the V-blank-in", false, PAD_A_BYTE0);
	steady_vblank_in();
	all &= steady_reads(name, "steady, before the field's collection", true, PAD_C_BYTE0);
	collect_frame(steady_a, sizeof steady_a);
	all &= steady_reads(name, "steady, asked twice in a field", false, PAD_C_BYTE0);
	steady_vblank_in();
	collect_frame(steady_none, sizeof steady_none);
	all &= steady_reads(name, "steady, after the field's collection", true, PAD_A_BYTE0);

	// Fields nobody read: the last one's
	steady_vblank_in();
	collect_frame(steady_a, sizeof steady_a);
	steady_vblank_in();
	collect_frame(steady_c, sizeof steady_c);
	all &= steady_reads(name, "steady, a frame of two fields", true, PAD_A_BYTE0);

	// Stopped, the last collection is still given at the next V-blank-in
	smpc_peripheral_intback_enable(false);
	steady_vblank_in();
	all &= steady_reads(name, "steady, the INTBACK stopped", true, PAD_C_BYTE0);
	smpc_peripheral_intback_enable(true);

	// Off with one held: it isn't lost
	steady_vblank_in();
	collect_frame(steady_a, sizeof steady_a);
	steady_vblank_in();
	smpc_peripheral_steady_set(false);
	all &= steady_reads(name, "back to the default", true, PAD_A_BYTE0);
	collect_frame(steady_none, sizeof steady_none);
	all &= steady_reads(name, "the default again", true, PAD_NONE_BYTE0);
	if (all) {
		ok(name);
	}
}

// A V-blank-in inside the parse issues the INTBACK that fills the buffer being parsed
static void steady_parse_held(void) {
	const char *name = "steady_parse_held";

	smpc_peripheral_steady_set(true);
	steady_vblank_in();
	collect_frame(steady_a, sizeof steady_a);
	steady_vblank_in();
	collect_frame(steady_c, sizeof steady_c);

	g_steady_held_off = false;
	g_unmasked = steady_vblank_in_inside;
	bool all = steady_reads(name, "a V-blank-in inside the parse", true, PAD_A_BYTE0);

	if (!g_steady_held_off || g_intc_mask != 0) {
		failf(name, "the SMPC's interrupt wasn't held off in the parse, or the mask is left at %u", g_intc_mask);
		all = false;
	}
	collect_frame(steady_none, sizeof steady_none);
	all &= steady_reads(name, "the field after it", true, PAD_C_BYTE0);
	smpc_peripheral_steady_set(false);
	if (all) {
		ok(name);
	}
}

// What each port has directly on it, from the newest collection before the program takes it (__smpc_peripheral_direct_ids,
// #1071), and the turn the forces get at a collection's end.
static uint8_t g_turn_ids[MAX_PORTS];
static unsigned g_turns;

static void turn(void) {
	g_turns++;
	__smpc_peripheral_direct_ids(g_turn_ids);
}

static void direct_ids(void) {
	static const struct {
		const char *what;
		uint8_t bytes[16];
		uint8_t count;
		uint8_t ids[MAX_PORTS];
	} frames[] = {
		{ "a wheel on each port", { 0xF1, 0x13, 0xFF, 0xFF, 0x7F, 0xF1, 0x13, 0xFF, 0xFF, 0x7F }, 10, { ID_RACING, ID_RACING } },
		{ "a pad and a wheel", { 0xF1, 0x02, 0xFF, 0xFF, 0xF1, 0x13, 0xFF, 0xFF, 0x7F }, 9, { ID_DIGITAL, ID_RACING } },
		{ "nothing and a wheel", { 0xF0, 0xF1, 0x13, 0xFF, 0xFF, 0x7F }, 6, { ID_UNCONNECTED, ID_RACING } },
		{ "a Stunner and a wheel", { 0xA0, 0xF1, 0x13, 0xFF, 0xFF, 0x7F }, 6, { ID_UNCONNECTED, ID_RACING } },
		// A SEGA Tap with a wheel's ID behind it: not on the port, whatever it is
		{ "a wheel behind a multitap, and one", { 0x04, 0xFF, 0x13, 0xFF, 0xFF, 0x7F, 0xFF, 0xFF, 0xF1, 0x13, 0xFF, 0xFF, 0x7F }, 13,
			{ ID_UNCONNECTED, ID_RACING } }
	};
	const char *name = "direct_ids";
	bool all = true;

	__smpc_port_turn = turn;
	for (size_t i = 0; i < (sizeof frames / sizeof frames[0]); i++) {
		const unsigned turns = g_turns;

		collect_frame(frames[i].bytes, frames[i].count);
		if (g_turns != turns + 1) {
			failf(name, "%s: %u turns in an INTBACK of two batches, not 1", frames[i].what, g_turns - turns);
			all = false;
		}
		if (memcmp(g_turn_ids, frames[i].ids, sizeof g_turn_ids) != 0) {
			failf(name, "%s: IDs %02X %02X, not %02X %02X", frames[i].what, g_turn_ids[0], g_turn_ids[1], frames[i].ids[0],
				frames[i].ids[1]);
			all = false;
		}
	}
	__smpc_port_turn = NULL;

	const uint8_t takes = __smpc_peripheral_takes;

	if (!smpc_peripheral_process() || smpc_peripheral_process() || (__smpc_peripheral_takes != (uint8_t)(takes + 1))) {
		failf(name, "the count of the collections taken went from %u to %u in one", takes, __smpc_peripheral_takes);
		all = false;
	}
	if (all) {
		ok(name);
	}
}
#endif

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

#if TEST_GETTERS
	getters_pad();
	getters_unplugged();
	getters_never_connected();
	getters_analog();
	getters_analog_mode_switch();
	getters_tap();
	getters_tap_frames();
	getters_sixp_after_tap();
	getters_devices();
	steady_collections();
	steady_parse_held();
	direct_ids();
#else
	printf("skip getters: TEST_GETTERS is off\n");
#endif

	if (g_failed) {
		printf("%d of %d checks failed\n", g_fail_count, CASE_COUNT + GETTER_CASE_COUNT);
	}
	return g_failed ? 1 : 0;
}
