/**
 *    Name:         wheel_force_test.c
 *    Description:  Janus's smpc_wheel_force.c built for the PC against a model of the adapter written from
 *                  docs/wheel-force.md (adapter.c): each field the test reads the adapter over the 3-line handshake as
 *                  the SMPC does, hands the library the ID it read, and lets it send. It checks the document's own example
 *                  orders, the times, what a wrong bit, a lost edge and a late answer leave, and that no other
 *                  peripheral ever has a line driven (#1071)
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    wheel_force_test <docs/wheel-force.md> [--break bit|time|timeout]
 *
 *    --break spoils the line in every message, as a control: a data bit turned over, TH read after the console has
 *    changed it, answers past T5. The test must fail then. The controls on the library's own source are CMakeLists.txt's.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <cpu/frt.h>
#include <cpu/intc.h>
#include <scu/map.h>

#include <smpc/map.h>
#include <smpc/peripheral.h>
#include <smpc/port.h>
#include <smpc/smc.h>
#include <smpc/wheel_force.h>

#include "adapter.h"
#include "smpc-internal.h"

#define NS_PER_US 1000ULL
#define NS_PER_MS 1000000ULL
// Janus's FRT at 28.6 MHz over 8 (cpu_frt_init), and what the console takes for one register access: made up, about
// what the SH-2 could at its fastest. The library may depend on neither.
#define FRT_COUNTS_1MS 3355U
#define ACCESS_NS 350ULL

#define FIELD_60_NS 16683333ULL
#define FIELD_50_NS 20000000ULL
// From the INTBACK's end to the V-blank-in after it, at the least: the display's 224 lines, less a millisecond for a
// collection that ends late.
#define DISPLAY_60_NS (13 * NS_PER_MS)

#define LINE_TH 0x40
#define LINE_TR 0x20
#define LINE_TL 0x10
#define LINES_CONSOLE (LINE_TH | LINE_TR)
#define IDLE_LINES 0x11     // the document's section 2: TL 1 and 0001
#define EMPTY_LINES 0x1F    // an empty port, and the emulator's wheel: every line at 1

// The document's section 4 and 6.
#define EDGES_WHOLE 48
#define FIRST_ORDER_EDGE 7
#define ORDER_BITS 40
#define GREETING_EDGES 6
#define HOLD_LEAST_NS (4 * NS_PER_US)
#define MESSAGE_MOST_NS (1200 * NS_PER_US)  // T6 and the last answer's wait
#define LET_GO_MOST_NS (600 * NS_PER_MS)

// A case says this many of its errors, and all of them count.
#define MAX_ERRORS_SAID 6
// How long the SMPC waits for the handshake's TL, which nobody has measured (the document's section 2): here longer than the
// slowest adapter of case_late, so that its ID is read and what is late is only the greeting.
#define HANDSHAKE_NS (200 * NS_PER_US)

typedef enum {
	DEVICE_ADAPTER,
	DEVICE_LINES,       // something that never answers: its lines stay as they are
	DEVICE_NOTHING
} device_t;

typedef enum {
	FAULT_NONE,
	FAULT_BIT,          // TH turned over at one edge
	FAULT_LOST_EDGE,    // the adapter doesn't see one edge
	FAULT_EXTRA_EDGE,   // a spike on TR right after one edge
	FAULT_COUNT
} fault_t;

typedef struct {
	device_t device;
	uint8_t id;         // DEVICE_LINES's
	uint8_t lines;
	adapter_t adapter;
	uint8_t pdr;
	uint8_t ddr;
	bool direct;
	bool program;       // the program has the port in direct mode

	fault_t fault;
	uint32_t fault_edge;

	uint32_t edges;     // of TR, in this message
	uint32_t writes;    // to any of the port's registers, in all
	uint32_t pulses;    // TR's falls in direct mode, in all
	uint32_t messages;
	bool th_low;        // TH was driven low in this message
	uint64_t taken_ns;  // when the port was taken
	uint64_t first_edge_ns;
	uint64_t longest_ns;
} port_t;

static port_t g_ports[MAX_PORTS];
static uint64_t g_now;
static uint64_t g_field_ns = FIELD_60_NS;
static uint16_t g_frt_1ms = FRT_COUNTS_1MS;
static bool g_sf_busy;
static bool g_reading = true;   // the program reads its peripherals every field
static uint8_t g_level;
static const char *g_case = "";
static const char *g_break = "";
static uint32_t g_errors;
static uint32_t g_errors_case;

#define CHECK(condition, ...) do {							\
	if (!(condition) && (g_errors++, g_errors_case++ < MAX_ERRORS_SAID)) {		\
		printf("FAIL %s: ", g_case);						\
		printf(__VA_ARGS__);							\
		printf(" (line %d)\n", __LINE__);					\
	}										\
} while (false)

// ---- What the library links with ----

void (*volatile __smpc_port_turn)(void);
volatile uint8_t __smpc_peripheral_takes;

uint8_t cpu_intc_mask_get(void) {
	return g_level;
}

void cpu_intc_mask_set(uint8_t level) {
	g_level = level;
}

uint16_t cpu_frt_count_1ms_get(void) {
	return g_frt_1ms;
}

uint16_t cpu_frt_count_get(void) {
	g_now += ACCESS_NS;
	return (uint16_t)((g_now * FRT_COUNTS_1MS) / NS_PER_MS);
}

uint8_t host_smpc_read8(unsigned long address) {
	g_now += ACCESS_NS;
	CHECK(address == SMPC(SF), "a read of %08lX", address);
	return g_sf_busy ? SMPC_SMC_SF_BUSY : 0;
}

void host_smpc_write8(unsigned long address, uint8_t value) {
	CHECK(false, "a write of %02X to %08lX: only smpc/port.h's calls touch the port", value, address);
}

uint8_t __smpc_port_direct(void) {
	uint8_t bits = 0;

	for (uint32_t i = 0; i < MAX_PORTS; i++) {
		bits |= (uint8_t)(g_ports[i].program ? (1U << i) : 0);
	}
	return bits;
}

static uint8_t g_ids[MAX_PORTS];

void __smpc_peripheral_direct_ids(uint8_t ids[MAX_PORTS]) {
	memcpy(ids, g_ids, MAX_PORTS);
}

// The levels of TH and TR: the console's where it drives them, 1 where it doesn't.
static uint8_t lines_out(const port_t *port) {
	const uint8_t driven = port->direct ? (port->ddr & LINES_CONSOLE) : 0;

	return (uint8_t)((port->pdr & driven) | (LINES_CONSOLE & ~driven));
}

static void lines_moved(port_t *port, uint8_t before) {
	const uint8_t after = lines_out(port);
	const bool edge = ((before ^ after) & LINE_TR) != 0;
	bool th = (after & LINE_TH) != 0;
	bool tr = (after & LINE_TR) != 0;

	if (edge) {
		port->edges++;
		port->pulses += tr ? 0 : 1;
		if (port->edges == 1) {
			port->first_edge_ns = g_now;
		}
	}
	port->th_low = port->th_low || !th;

	if (port->device != DEVICE_ADAPTER) {
		return;
	}

	// A fault is at the port->fault_edge-th edge: what the adapter sees isn't what the console put. It doesn't outlive the
	// message: an edge that was missed is a level the adapter sees later.
	const bool here = port->direct && (port->fault != FAULT_NONE) && (port->edges == port->fault_edge);

	if (here && (port->fault == FAULT_LOST_EDGE)) {
		if (edge) {
			return;
		}
		tr = !tr;
	}
	if (here && (port->fault == FAULT_BIT)) {
		th = !th;
	}
	adapter_lines(&port->adapter, g_now, th, tr);
	if (here && edge && (port->fault == FAULT_EXTRA_EDGE)) {
		adapter_lines(&port->adapter, g_now + 50, th, !tr);
		adapter_lines(&port->adapter, g_now + 100, th, tr);
	}
}

uint8_t smpc_port_data_get(uint8_t number) {
	port_t * const port = &g_ports[number - 1];

	g_now += ACCESS_NS;

	uint8_t device = EMPTY_LINES;

	if (port->device == DEVICE_ADAPTER) {
		device = adapter_read(&port->adapter, g_now);
	} else if (port->device == DEVICE_LINES) {
		device = port->lines;
	}
	return (uint8_t)(lines_out(port) | device);
}

void smpc_port_data_set(uint8_t number, uint8_t data) {
	port_t * const port = &g_ports[number - 1];
	const uint8_t before = lines_out(port);

	g_now += ACCESS_NS;
	port->writes++;
	CHECK((data & ~LINES_CONSOLE) == 0, "PDR %02X: only TH and TR are the console's", data);
	port->pdr = data;
	lines_moved(port, before);
}

void smpc_port_direction_set(uint8_t number, uint8_t outputs) {
	port_t * const port = &g_ports[number - 1];
	const uint8_t before = lines_out(port);

	g_now += ACCESS_NS;
	port->writes++;
	CHECK((outputs == 0) || (outputs == LINES_CONSOLE), "DDR %02X: only TH and TR are outputs", outputs);
	port->ddr = outputs;
	lines_moved(port, before);
}

void smpc_port_direct_set(uint8_t number, bool direct) {
	port_t * const port = &g_ports[number - 1];
	const uint8_t before = lines_out(port);

	g_now += ACCESS_NS;
	port->writes++;
	if (direct) {
		port->messages++;
		port->edges = 0;
		port->th_low = false;
		port->taken_ns = g_now;
	} else if ((g_now - port->taken_ns) > port->longest_ns) {
		port->longest_ns = g_now - port->taken_ns;
	}
	port->direct = direct;
	lines_moved(port, before);
}

// ---- The SMPC and the program ----

// One nibble of the 3-line handshake: TR's new level, and the lines once TL has it, or HANDSHAKE_NS later 0xFF.
static uint8_t handshake(adapter_t *adapter, bool tr) {
	adapter_lines(adapter, g_now, false, tr);
	const uint64_t start = g_now;

	while ((g_now - start) < HANDSHAKE_NS) {
		g_now += 100;
		const uint8_t lines = adapter_read(adapter, g_now);

		if (((lines & ADAPTER_TL) != 0) == tr) {
			return lines & ADAPTER_NIBBLE;
		}
	}
	return 0xFF;
}

// The adapter read as section 2 says the SMPC does. Its ID, and its bytes compared with what the wheel holds.
static uint8_t adapter_smpc_read(adapter_t *adapter) {
	uint8_t bytes[4] = { 0 };

	g_now += 5 * NS_PER_US;
	const uint8_t idle = adapter_read(adapter, g_now);

	adapter_lines(adapter, g_now, false, true);
	g_now += 2 * NS_PER_US;
	const uint8_t selected = adapter_read(adapter, g_now);

	for (uint32_t i = 0; i < sizeof(bytes); i++) {
		const uint8_t high = handshake(adapter, false);
		const uint8_t low = handshake(adapter, true);

		bytes[i] = (uint8_t)((high << 4) | low);
	}
	const uint8_t end_low = handshake(adapter, false);
	const uint8_t end_high = handshake(adapter, true);

	adapter_lines(adapter, g_now, true, true);
	g_now += HANDSHAKE_NS;
	const uint8_t after = adapter_read(adapter, g_now);

	CHECK((idle == IDLE_LINES) && (selected == IDLE_LINES) && (end_low == 0) && (end_high == 1) &&
	    (after == IDLE_LINES), "the SMPC read idle %02X, selected %02X, the end %X %X, after it %02X",
	    idle, selected, end_low, end_high, after);
	CHECK((bytes[1] == adapter->buttons[0]) && (bytes[2] == adapter->buttons[1]) && (bytes[3] == adapter->wheel),
	    "the SMPC read %02X %02X %02X", bytes[1], bytes[2], bytes[3]);
	return bytes[0];
}

// A field: the INTBACK, the library's turn, what is left of the display, and the V blank.
static void field(void) {
	const uint64_t start = g_now;

	for (uint32_t i = 0; i < MAX_PORTS; i++) {
		port_t * const port = &g_ports[i];

		CHECK(!port->direct && (port->ddr == 0) && (port->pdr == 0), "port %u isn't the SMPC's at the INTBACK: PDR %02X DDR %02X",
		    i + 1, port->pdr, port->ddr);
		g_ids[i] = port->id;
		if (port->device == DEVICE_ADAPTER) {
			g_ids[i] = adapter_smpc_read(&port->adapter);
		} else if (port->device == DEVICE_NOTHING) {
			g_ids[i] = ID_UNCONNECTED;
		}
	}

	if (g_reading) {
		__smpc_peripheral_takes++;
	}
	if (__smpc_port_turn != NULL) {
		__smpc_port_turn();
	}
	CHECK(g_level == 0, "the turn left the interrupts masked at %u", g_level);
	CHECK((g_now - start) < DISPLAY_60_NS, "the turn went past the display: %u us", (unsigned)((g_now - start) / NS_PER_US));

	g_now = start + g_field_ns;
}

static void fields(uint32_t count) {
	while (count-- != 0) {
		field();
	}
}

static void adapter_spoil(port_t *port) {
	if (strcmp(g_break, "bit") == 0) {
		port->fault = FAULT_BIT;
		port->fault_edge = FIRST_ORDER_EDGE + 12;
	} else if (strcmp(g_break, "time") == 0) {
		port->adapter.sample_ns = 6 * NS_PER_US;
	} else if (strcmp(g_break, "timeout") == 0) {
		port->adapter.answer_ns = 120 * NS_PER_US;
	}
}

// The library's state is its own: everything off, nothing on either port, for the fields it takes to forget. Then the
// case's devices.
static void begin(const char *name, device_t first, device_t second) {
	const device_t devices[MAX_PORTS] = { first, second };

	if (strcmp(g_case, name) != 0) {
		g_errors_case = 0;
	}
	g_case = name;
	g_reading = true;
	g_field_ns = FIELD_60_NS;
	g_frt_1ms = FRT_COUNTS_1MS;
	g_sf_busy = false;
	for (uint32_t i = 0; i < MAX_PORTS; i++) {
		g_ports[i].device = DEVICE_NOTHING;
		g_ports[i].program = false;
		smpc_wheel_force_stop((uint8_t)(i + 1));
	}
	fields(2);
	for (uint32_t i = 0; i < MAX_PORTS; i++) {
		memset(&g_ports[i], 0, sizeof(g_ports[i]));
		g_ports[i].device = devices[i];
		g_ports[i].id = ID_RACING;
		g_ports[i].lines = IDLE_LINES;
		adapter_init(&g_ports[i].adapter);
		adapter_lines(&g_ports[i].adapter, g_now, true, true);
		adapter_spoil(&g_ports[i]);
	}
}

// ---- The cases ----

static void order_send(const char *name) {
	unsigned centre, strength, hz;

	if (strcmp(name, "stop") == 0) {
		smpc_wheel_force_stop(1);
	} else if (sscanf(name, "spring, centre %u, strength %u", &centre, &strength) == 2) {
		smpc_wheel_force_spring(1, (uint8_t)centre, (uint8_t)strength);
	} else if (sscanf(name, "constant, to the left, strength %u", &strength) == 1) {
		smpc_wheel_force_constant(1, SMPC_WHEEL_FORCE_LEFT, (uint8_t)strength);
	} else if (sscanf(name, "constant, to the right, strength %u", &strength) == 1) {
		smpc_wheel_force_constant(1, SMPC_WHEEL_FORCE_RIGHT, (uint8_t)strength);
	} else if (sscanf(name, "shake, strength %u, %u Hz, half a second", &strength, &hz) == 2) {
		smpc_wheel_force_shake(1, (uint8_t)strength, (uint8_t)hz, 50);
	} else {
		CHECK(false, "the document's order \"%s\" isn't one this test knows", name);
	}
}

// Section 4.5's table: the bytes the library sends for each order are the document's.
static void case_document(const char *path) {
	begin("document", DEVICE_ADAPTER, DEVICE_NOTHING);

	adapter_t * const adapter = &g_ports[0].adapter;
	FILE * const file = fopen(path, "r");
	char line[512];
	uint32_t found = 0;

	CHECK(file != NULL, "can't open %s", path);
	if (file == NULL) {
		return;
	}
	field();
	while (fgets(line, sizeof(line), file) != NULL) {
		char name[128];
		unsigned want[ADAPTER_ORDER_BYTES];

		if (sscanf(line, "| %127[^|] | `%x %x %x %x %x` |", name, &want[0], &want[1], &want[2], &want[3], &want[4]) != 6) {
			// sscanf takes the space before the bar with the name
			char *bar = strstr(line, " | `");

			if ((bar == NULL) || (strncmp(line, "| ", 2) != 0) ||
			    (sscanf(bar, " | `%x %x %x %x %x` |", &want[0], &want[1], &want[2], &want[3], &want[4]) != 5)) {
				continue;
			}
			*bar = '\0';
			snprintf(name, sizeof(name), "%.127s", line + 2);
		}
		name[strcspn(name, "\r\n")] = '\0';
		while ((name[0] != '\0') && (name[strlen(name) - 1] == ' ')) {
			name[strlen(name) - 1] = '\0';
		}
		found++;
		memset(adapter->order, 0xEE, sizeof(adapter->order));
		const uint32_t taken = adapter->taken;

		order_send(name);
		field();
		CHECK(adapter->taken == taken + 1, "%s: %u orders taken, not 1", name, adapter->taken - taken);
		for (uint32_t i = 0; i < ADAPTER_ORDER_BYTES; i++) {
			CHECK(adapter->order[i] == want[i], "%s: byte %u is %02X, the document's %02X", name, i, adapter->order[i], want[i]);
		}
	}
	fclose(file);
	CHECK(found == 5, "%u orders found in section 4.5, not 5", found);
}

static void case_message(void) {
	begin("message", DEVICE_ADAPTER, DEVICE_NOTHING);

	port_t * const port = &g_ports[0];

	CHECK(!smpc_wheel_force_available(1), "force before any INTBACK");
	field();
	CHECK(smpc_wheel_force_available(1), "no force after the first field");
	CHECK(!smpc_wheel_force_available(2), "force on an empty port");
	CHECK(port->messages == 1, "%u messages in a field", port->messages);
	CHECK(port->edges == EDGES_WHOLE, "%u edges in a message, not %u", port->edges, EDGES_WHOLE);
	CHECK((port->first_edge_ns - port->taken_ns) >= HOLD_LEAST_NS, "T1: the first edge %u ns after the port was taken",
	    (unsigned)(port->first_edge_ns - port->taken_ns));
	CHECK(port->adapter.cut == 0, "%u messages cut", port->adapter.cut);
	CHECK(g_ports[1].writes == 0, "%u writes to the empty port", g_ports[1].writes);

	// With no force on there is nothing to say
	fields(100);
	CHECK(port->messages == 1, "%u messages with no force on", port->messages);

	// T3 at its limit
	port->adapter.answer_ns = 10 * NS_PER_US;
	port->adapter.sample_ns = 5 * NS_PER_US;
	adapter_spoil(port);
	smpc_wheel_force_spring(1, 10, 20);
	field();
	CHECK((port->adapter.spring_centre == 10) && (port->adapter.spring_strength == 20), "a spring not taken with T3 at 10 us");
	CHECK(port->longest_ns < NS_PER_MS, "a message of %u us", (unsigned)(port->longest_ns / NS_PER_US));
	printf("     a message: %u us with T3 at 10 us and an access of %u ns\n", (unsigned)(port->longest_ns / NS_PER_US),
	    (unsigned)ACCESS_NS);
}

static void case_forces(void) {
	begin("forces", DEVICE_ADAPTER, DEVICE_ADAPTER);

	adapter_t * const adapter = &g_ports[0].adapter;
	adapter_t * const other = &g_ports[1].adapter;

	fields(1);
	smpc_wheel_force_spring(1, WHEEL_CENTER, 200);
	smpc_wheel_force_constant(1, SMPC_WHEEL_FORCE_RIGHT, 50);
	smpc_wheel_force_shake(1, 255, 25, 100);
	smpc_wheel_force_constant(2, SMPC_WHEEL_FORCE_LEFT, 77);
	fields(3);
	CHECK((adapter->spring_centre == WHEEL_CENTER) && (adapter->spring_strength == 200), "the spring is %u, %u",
	    adapter->spring_centre, adapter->spring_strength);
	CHECK((adapter->constant_dir == 1) && (adapter->constant_strength == 50), "the constant is %u, %u",
	    adapter->constant_dir, adapter->constant_strength);
	CHECK((adapter->shake_strength == 255) && (adapter->shake_hz == 25), "the shake is %u at %u Hz",
	    adapter->shake_strength, adapter->shake_hz);
	CHECK((other->constant_dir == 0) && (other->constant_strength == 77) && (other->spring_strength == 0),
	    "port 2 has %u %u", other->constant_dir, other->constant_strength);

	// Section 5's arithmetic, in the model: the spring whole from 64 steps on, and the sum cut
	const struct { uint8_t x; int32_t want; } at[] = {
		{ WHEEL_CENTER, 50 }, { WHEEL_CENTER + 32, 50 - 100 }, { WHEEL_CENTER + 64, 50 - 200 }, { WHEEL_RIGHT, 50 - 200 },
		{ WHEEL_CENTER - 16, 50 + 50 }, { WHEEL_LEFT, 250 }
	};
	for (uint32_t i = 0; i < (sizeof(at) / sizeof(at[0])); i++) {
		const int32_t force = adapter_force(adapter, g_now, at[i].x);

		CHECK(force == at[i].want, "at %u the force is %d, not %d", at[i].x, (int)force, (int)at[i].want);
	}

	// The shake ends by itself and the other two go on, with none let go and one message in 4 fields
	const uint32_t messages = g_ports[0].messages;

	fields(400);
	CHECK(adapter->shake_strength == 0, "the shake goes on");
	CHECK((adapter->spring_strength == 200) && (adapter->constant_strength == 50) && (adapter->let_go == 0),
	    "after 400 fields the spring is %u, the constant %u, let go %u times", adapter->spring_strength,
	    adapter->constant_strength, adapter->let_go);
	CHECK((g_ports[0].messages - messages) == 100, "%u messages in 400 fields", g_ports[0].messages - messages);

	// The same spring said every field is not new
	const uint32_t again = g_ports[0].messages;

	for (uint32_t i = 0; i < 40; i++) {
		smpc_wheel_force_spring(1, WHEEL_CENTER, 200);
		field();
	}
	CHECK((g_ports[0].messages - again) == 10, "%u messages in 40 fields of the same spring", g_ports[0].messages - again);

	smpc_wheel_force_stop(1);
	field();
	CHECK((adapter->spring_strength == 0) && (adapter->constant_strength == 0) && (adapter->let_go == 0), "forces after the stop");
	CHECK(other->constant_strength == 77, "port 1's stop reached port 2");
	CHECK((adapter->cut == 0) && (adapter->wrong == 0) && (other->cut == 0) && (other->wrong == 0), "messages cut or wrong");
}

// A shake longer than T8 with nothing else on, at both rates
static void case_shake_alone(void) {
	const uint64_t rates[] = { FIELD_60_NS, FIELD_50_NS };

	for (uint32_t i = 0; i < 2; i++) {
		begin("shake alone", DEVICE_ADAPTER, DEVICE_NOTHING);
		g_field_ns = rates[i];

		adapter_t * const adapter = &g_ports[0].adapter;

		field();
		smpc_wheel_force_shake(1, 90, 30, 250);
		field();
		const uint64_t start = g_now;

		while ((g_now - start) < (2400 * NS_PER_MS)) {
			field();
			(void)adapter_read(adapter, g_now);
			CHECK(adapter->shake_strength == 90, "the shake of 2.5 s ended after %u ms",
			    (unsigned)((g_now - start) / NS_PER_MS));
			if (adapter->shake_strength != 90) {
				break;
			}
		}
		fields(100);
		CHECK((adapter->shake_strength == 0) && (adapter->let_go == 0), "the shake after its end: %u, let go %u",
		    adapter->shake_strength, adapter->let_go);

		const uint32_t messages = g_ports[0].messages;

		fields(50);
		CHECK(g_ports[0].messages == messages, "messages after the shake's end");
	}
}

static void case_hang(void) {
	const uint64_t rates[] = { FIELD_60_NS, FIELD_50_NS };

	for (uint32_t i = 0; i < 2; i++) {
		begin("hang", DEVICE_ADAPTER, DEVICE_NOTHING);
		g_field_ns = rates[i];

		adapter_t * const adapter = &g_ports[0].adapter;

		smpc_wheel_force_spring(1, 100, 255);
		fields(10);
		CHECK(adapter->spring_strength == 255, "no spring");

		// The program hangs, its interrupts go on
		const uint64_t start = g_now;

		g_reading = false;
		while ((adapter->spring_strength != 0) && ((g_now - start) < NS_PER_MS * 5000)) {
			field();
		}
		CHECK(((g_now - start) < (LET_GO_MOST_NS + g_field_ns)) && (adapter->let_go == 1), "let go %u ms after a hang",
		    (unsigned)((g_now - start) / NS_PER_MS));
		CHECK((g_now - start) > (200 * NS_PER_MS), "let go %u ms after the last reading", (unsigned)((g_now - start) / NS_PER_MS));
		fields(100);
		CHECK(adapter->spring_strength == 0, "a spring while the program doesn't read");

		// A long load ends: the program finds its force again
		g_reading = true;
		fields(3);
		CHECK((adapter->spring_centre == 100) && (adapter->spring_strength == 255), "the spring didn't come back");
	}
}

// One fault in one message, at each of its edges: the port is the SMPC's in time, nothing wrong is ever in force, and the
// order gets there afterwards.
static void case_faults(void) {
	static const char * const names[FAULT_COUNT] = { "", "a bit turned over", "a lost edge", "a spike" };

	for (fault_t fault = FAULT_BIT; fault < FAULT_COUNT; fault++) {
		uint32_t wrong = 0;
		uint32_t cut = 0;

		for (uint32_t edge = 1; edge <= EDGES_WHOLE; edge++) {
			begin("faults", DEVICE_ADAPTER, DEVICE_NOTHING);

			port_t * const port = &g_ports[0];
			adapter_t * const adapter = &port->adapter;

			field();
			adapter->ready = true;
			smpc_wheel_force_spring(1, 0xA5, 0x5A);
			port->fault = fault;
			port->fault_edge = edge;
			field();
			port->fault = FAULT_NONE;

			const bool right = (adapter->spring_centre == 0xA5) && (adapter->spring_strength == 0x5A);

			CHECK(right || (adapter->spring_strength == 0),
			    "%s at edge %u: the spring is %02X %02X", names[fault], edge, adapter->spring_centre, adapter->spring_strength);
			if ((fault == FAULT_BIT) && (edge >= FIRST_ORDER_EDGE) && (edge < FIRST_ORDER_EDGE + ORDER_BITS)) {
				CHECK(adapter->wrong == 1, "a bit turned over at edge %u: %u orders WRONG", edge, adapter->wrong);
				CHECK(!right, "a bit turned over at edge %u: the order was taken", edge);
			}
			CHECK(port->longest_ns < MESSAGE_MOST_NS, "%s at edge %u: a message of %u us", names[fault], edge,
			    (unsigned)(port->longest_ns / NS_PER_US));

			fields(2);
			wrong += adapter->wrong;
			cut += adapter->cut;
			CHECK((adapter->spring_centre == 0xA5) && (adapter->spring_strength == 0x5A) && smpc_wheel_force_available(1),
			    "%s at edge %u: the spring didn't get there", names[fault], edge);
		}
		printf("     %s, at each of %u edges: %u orders WRONG, %u messages cut, the spring there 2 fields later\n",
		    names[fault], EDGES_WHOLE, wrong, cut);
	}
}

// Answers past T5: no adapter, as section 3 says, and the port given back each time
static void case_late(void) {
	begin("late", DEVICE_ADAPTER, DEVICE_NOTHING);

	port_t * const port = &g_ports[0];

	port->adapter.answer_ns = 105 * NS_PER_US;
	smpc_wheel_force_spring(1, 1, 2);
	fields(20);
	CHECK(!smpc_wheel_force_available(1), "force from an adapter that answers in 105 us");
	CHECK(port->messages == 3, "%u greetings to it, not 3", port->messages);
	CHECK(port->longest_ns < (200 * NS_PER_US), "waited %u us for it", (unsigned)(port->longest_ns / NS_PER_US));

	// And one under T5 but over T6 in the whole
	begin("late", DEVICE_ADAPTER, DEVICE_NOTHING);
	port->adapter.answer_ns = 90 * NS_PER_US;
	smpc_wheel_force_spring(1, 1, 2);
	fields(20);
	CHECK(!smpc_wheel_force_available(1) && (port->longest_ns < MESSAGE_MOST_NS), "a message of %u us",
	    (unsigned)(port->longest_ns / NS_PER_US));
}

// What isn't an adapter: no line driven on a port whose ID isn't the wheel's, and one pulse with TH at 1 for a wheel, 3 times
static void case_others(void) {
	static const uint8_t ids[] = {
		ID_DIGITAL, ID_MISSION_STICK, ID_ANALOG, ID_MISSION_STICK_6AXIS, ID_POINTER, ID_KEYBOARD, ID_MD3B, ID_MD6B, ID_MOUSE,
		ID_UNCONNECTED
	};

	for (uint32_t i = 0; i < sizeof(ids); i++) {
		begin("others", DEVICE_LINES, DEVICE_LINES);
		g_ports[0].id = ids[i];
		g_ports[1].id = ids[i];
		for (uint8_t port = 1; port <= MAX_PORTS; port++) {
			smpc_wheel_force_spring(port, WHEEL_CENTER, 200);
			smpc_wheel_force_shake(port, 200, 20, 20);
		}
		fields(50);
		CHECK((g_ports[0].writes == 0) && (g_ports[1].writes == 0), "ID %02X: %u writes to its port", ids[i],
		    g_ports[0].writes + g_ports[1].writes);
		CHECK(!smpc_wheel_force_available(1), "ID %02X has force", ids[i]);
	}

	begin("a wheel", DEVICE_LINES, DEVICE_NOTHING);
	smpc_wheel_force_spring(1, WHEEL_CENTER, 200);
	for (uint32_t i = 0; i < 50; i++) {
		field();
		CHECK(!g_ports[0].th_low, "TH low on a wheel");
	}
	CHECK((g_ports[0].pulses == 3) && (g_ports[0].messages == 3), "%u pulses in %u greetings", g_ports[0].pulses, g_ports[0].messages);

	// The emulator's: every line 1, so not even the pulse
	begin("a wheel with its lines at 1", DEVICE_LINES, DEVICE_NOTHING);
	g_ports[0].lines = EMPTY_LINES;
	smpc_wheel_force_spring(1, WHEEL_CENTER, 200);
	fields(50);
	CHECK(g_ports[0].pulses == 0, "%u pulses", g_ports[0].pulses);

	// It goes and an adapter comes: asked again, and it gets the spring
	g_ports[0].device = DEVICE_NOTHING;
	field();
	g_ports[0].device = DEVICE_ADAPTER;
	adapter_lines(&g_ports[0].adapter, g_now, true, true);
	fields(2);
	CHECK(smpc_wheel_force_available(1) && (g_ports[0].adapter.spring_strength == 200), "no spring on the adapter that came");
	CHECK(g_ports[0].adapter.shake_strength == 0, "an old shake");

	// The program's own direct mode
	begin("the program's port", DEVICE_LINES, DEVICE_NOTHING);
	g_ports[0].program = true;
	smpc_wheel_force_spring(1, WHEEL_CENTER, 200);
	fields(10);
	CHECK(g_ports[0].writes == 0, "%u writes to a port the program has", g_ports[0].writes);
}

static void case_versions(void) {
	const struct { uint8_t version; bool works; } versions[] = { { 0, false }, { 1, true }, { 2, true }, { 14, true }, { 15, false } };

	for (uint32_t i = 0; i < (sizeof(versions) / sizeof(versions[0])); i++) {
		begin("versions", DEVICE_ADAPTER, DEVICE_NOTHING);
		g_ports[0].adapter.version = versions[i].version;
		smpc_wheel_force_spring(1, 7, 8);
		fields(10);
		CHECK(smpc_wheel_force_available(1) == versions[i].works, "version %u", versions[i].version);
		CHECK(g_ports[0].adapter.spring_strength == (versions[i].works ? 8 : 0), "version %u: the spring is %u",
		    versions[i].version, g_ports[0].adapter.spring_strength);
	}
}

// The adapter with no motor yet, then with one, and with the SMPC busy or the FRT on an external clock
static void case_waits(void) {
	begin("not ready", DEVICE_ADAPTER, DEVICE_NOTHING);

	adapter_t * const adapter = &g_ports[0].adapter;

	adapter->ready = false;
	smpc_wheel_force_spring(1, 9, 99);
	smpc_wheel_force_shake(1, 100, 10, 10);
	fields(40);
	CHECK(!smpc_wheel_force_available(1) && (adapter->taken == 0), "force with no motor");
	CHECK(g_ports[0].messages <= 11, "%u greetings in 40 fields", g_ports[0].messages);
	adapter->ready = true;
	fields(6);
	CHECK(smpc_wheel_force_available(1) && (adapter->spring_strength == 99), "no spring once there is a motor");
	CHECK(adapter->shake_strength == 0, "an old shake");

	begin("the SMPC busy", DEVICE_ADAPTER, DEVICE_NOTHING);
	g_sf_busy = true;
	smpc_wheel_force_spring(1, 9, 99);
	fields(10);
	CHECK(g_ports[0].writes == 0, "%u writes with SF at 1", g_ports[0].writes);
	g_sf_busy = false;
	fields(2);
	CHECK(adapter->spring_strength == 99, "no spring once SF is 0");

	begin("an external FRT", DEVICE_ADAPTER, DEVICE_NOTHING);
	g_frt_1ms = 0;
	smpc_wheel_force_spring(1, 9, 99);
	fields(10);
	CHECK(g_ports[0].writes == 0, "%u writes with nothing to time them", g_ports[0].writes);
}

int main(int argc, char **argv) {
	if ((argc != 2) && !((argc == 4) && (strcmp(argv[2], "--break") == 0))) {
		fprintf(stderr, "use: wheel_force_test <docs/wheel-force.md> [--break bit|time|timeout]\n");
		return 2;
	}
	if (argc == 4) {
		g_break = argv[3];
	}

	case_document(argv[1]);
	case_message();
	case_forces();
	case_shake_alone();
	case_hang();
	case_faults();
	case_late();
	case_others();
	case_versions();
	case_waits();

	if (g_errors != 0) {
		printf("FAIL: %u checks\n", g_errors);
		return 1;
	}
	printf("PASS: wheel_force\n");
	return 0;
}
