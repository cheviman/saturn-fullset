/**
 *    Name:         adapter.c
 *    Description:  The model of the wheel adapter (adapter.h): docs/wheel-force.md's section 8, state by state, with its
 *                  times. It takes nothing from Janus: the sections are all it knows (#1071)
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 */

#include "adapter.h"

#include <string.h>

// Section 6. T2 and T3 are adapter_t's, for the test to change.
#define ANSWER_NS 2000ULL               // T3, what to aim for
#define SAMPLE_NS 1000ULL               // T2, the soonest
#define NIBBLE_BEFORE_NS 500ULL         // T4
#define ABANDON_NS 2000000ULL           // T7
#define LET_GO_NS 250000000ULL          // T8
#define RESULT_KEPT_NS 100000ULL        // section 4.4: the inverted result, before the idle answer
#define NS_PER_HUNDREDTH 10000000ULL    // the shake's length (section 5)

// Section 2: the idle answer, the ID's type and size, and the end
#define NIBBLE_IDLE 0x1
#define NIBBLE_ID_TYPE 0x1
#define NIBBLE_ID_SIZE 0x3
#define NIBBLE_END_LOW 0x0
#define NIBBLE_END_HIGH 0x1
#define READ_EDGES 10                   // section 2's table, from the ID's type to the end's second half
#define NIBBLE_MASK 0xF
#define NIBBLE_BITS 4

// Sections 4.2 and 4.4
#define NIBBLE_GREETING 0xA
#define STATE_READY 0x1
#define STATE_ACTIVE 0x2
#define STATE_CUT 0x4
#define RESULT_TAKEN 0x9
#define RESULT_WRONG 0x6
#define RESULT_UNKNOWN 0x3
#define GREETING_EDGES 6

// Section 4.3
#define BYTE_BITS 8
#define ORDER_BITS (ADAPTER_ORDER_BYTES * BYTE_BITS)
#define CRC_POLYNOMIAL 0x07
#define CRC_START 0xFF
#define CRC_TOP_BIT 0x80

// Section 5
#define ORDER_STOP 0
#define ORDER_SPRING 1
#define ORDER_CONSTANT 2
#define ORDER_SHAKE 3
#define SPRING_WHOLE 64
#define FORCE_LIMIT 255
#define VERSION_DEFAULT 1
#define WHEEL_CENTRE 127
#define BUTTONS_RELEASED 0xFF

#define NEVER UINT64_MAX

static bool force_on(const adapter_t *a) {
	return (a->spring_strength != 0) || (a->constant_strength != 0) || (a->shake_strength != 0);
}

static void forces_end(adapter_t *a) {
	a->spring_strength = 0;
	a->constant_strength = 0;
	a->shake_strength = 0;
}

// The nibble and TL's level on their way to the lines, there after_ns from now (T3, T4)
static void answer(adapter_t *a, uint8_t nibble, bool tl, uint64_t after_ns) {
	a->next = (uint8_t)((nibble & NIBBLE_MASK) | (tl ? ADAPTER_TL : 0));
	a->next_ns = a->now_ns + after_ns;
	a->next_due = true;
}

static void to_idle(adapter_t *a, uint64_t after_ns) {
	a->state = ADAPTER_IDLE;
	a->step = 0;
	a->sample_due = false;
	answer(a, NIBBLE_IDLE, true, after_ns);
}

static void cut_short(adapter_t *a) {
	a->cut++;
	a->cut_flag = true;
}

static uint8_t checksum(const uint8_t *bytes) {
	uint8_t crc = CRC_START;

	for (int i = 0; i < ADAPTER_ORDER_BYTES - 1; i++) {
		crc ^= bytes[i];
		for (int bit = 0; bit < BYTE_BITS; bit++) {
			const bool top = (crc & CRC_TOP_BIT) != 0;

			crc = (uint8_t)(crc << 1);
			crc ^= top ? CRC_POLYNOMIAL : 0;
		}
	}
	return crc;
}

static uint8_t order_do(adapter_t *a) {
	const uint8_t version = a->order[0] >> NIBBLE_BITS;

	if (checksum(a->order) != a->order[ADAPTER_ORDER_BYTES - 1]) {
		a->wrong++;
		a->cut_flag = true;
		return RESULT_WRONG;
	}
	if ((version == 0) || (version > a->version) || ((a->order[0] & NIBBLE_MASK) > ORDER_SHAKE)) {
		a->unknown++;
		return RESULT_UNKNOWN;
	}
	a->taken++;
	a->taken_ns = a->now_ns;
	a->cut_flag = false;
	if (!a->ready) {
		return RESULT_TAKEN;
	}
	switch (a->order[0] & NIBBLE_MASK) {
	case ORDER_STOP:
		forces_end(a);
		break;
	case ORDER_SPRING:
		a->spring_centre = a->order[1];
		a->spring_strength = a->order[2];
		break;
	case ORDER_CONSTANT:
		a->constant_dir = (a->order[1] == 0) ? 0 : 1;
		a->constant_strength = a->order[2];
		break;
	default:
		a->shake_strength = ((a->order[2] == 0) || (a->order[3] == 0)) ? 0 : a->order[1];
		a->shake_hz = a->order[2];
		a->shake_until_ns = a->now_ns + (a->order[3] * NS_PER_HUNDREDTH);
		break;
	}
	return RESULT_TAKEN;
}

static void bit_take(adapter_t *a) {
	const uint32_t bit = a->step - 1;

	a->sample_due = false;
	if (a->th) {
		a->order[bit / BYTE_BITS] |= (uint8_t)(CRC_TOP_BIT >> (bit % BYTE_BITS));
	}
}

// Section 2's table, one row for each TR edge; past the last, the last two in turn
static uint8_t reading_nibble(const adapter_t *a) {
	const uint8_t rows[READ_EDGES] = {
		NIBBLE_ID_TYPE, NIBBLE_ID_SIZE, a->order[0] >> NIBBLE_BITS, a->order[0], a->order[1] >> NIBBLE_BITS, a->order[1],
		a->order[2] >> NIBBLE_BITS, a->order[2], NIBBLE_END_LOW, NIBBLE_END_HIGH
	};
	const uint32_t row = a->step - 1;

	return rows[(row < READ_EDGES) ? row : (READ_EDGES - 2 + (row & 1))];
}

static void th_changed(adapter_t *a) {
	if (a->th) {
		if (a->state == ADAPTER_READING) {
			to_idle(a, a->answer_ns);
		}
		return;
	}
	if ((a->state == ADAPTER_ORDER) || (a->state == ADAPTER_RESULT) || (a->state == ADAPTER_READING)) {
		return;
	}
	if (a->state == ADAPTER_GREETING) {
		cut_short(a);
	}
	// The three bytes taken together when TH falls; the order's room holds them
	a->state = ADAPTER_READING;
	a->step = 0;
	a->order[0] = a->buttons[0];
	a->order[1] = a->buttons[1];
	a->order[2] = a->wheel;
	answer(a, NIBBLE_IDLE, true, a->answer_ns);
}

static void tr_changed(adapter_t *a) {
	uint8_t nibble = 0;

	switch (a->state) {
	case ADAPTER_IDLE:
		if (a->tr || !a->th) {
			return;
		}
		a->state = ADAPTER_GREETING;
		a->step = 1;
		nibble = NIBBLE_GREETING;
		break;
	case ADAPTER_READING:
		a->step++;
		nibble = reading_nibble(a);
		break;
	case ADAPTER_GREETING: {
		const uint8_t state = (uint8_t)((a->ready ? STATE_READY : 0) | (force_on(a) ? STATE_ACTIVE : 0) |
		    (a->cut_flag ? STATE_CUT : 0));
		const uint8_t nibbles[GREETING_EDGES / 2] = { NIBBLE_GREETING, a->version, state };

		nibble = nibbles[a->step / 2] ^ (((a->step & 1) != 0) ? NIBBLE_MASK : 0);
		a->step++;
		if (a->step == GREETING_EDGES) {
			a->state = ADAPTER_ORDER;
			a->step = 0;
			memset(a->order, 0, sizeof(a->order));
		}
		break;
	}
	case ADAPTER_ORDER:
		if (a->sample_due) {
			bit_take(a);
		}
		if (a->step == ORDER_BITS) {
			// Edge 47: the 40 bits are in
			a->state = ADAPTER_RESULT;
			a->step = order_do(a);
			nibble = (uint8_t)a->step;
			break;
		}
		a->step++;
		a->sample_due = true;
		break;
	case ADAPTER_RESULT:
		nibble = (uint8_t)a->step ^ NIBBLE_MASK;
		a->state = ADAPTER_IDLE;
		a->step = 1; // holds the inverted result: see advance()
		break;
	}
	a->edge_ns = a->now_ns;
	answer(a, nibble, a->tr, a->answer_ns);
}

// Everything due up to now_ns, in its order
static void advance(adapter_t *a, uint64_t now_ns) {
	while (true) {
		const bool message = (a->state == ADAPTER_GREETING) || (a->state == ADAPTER_ORDER) || (a->state == ADAPTER_RESULT);
		const uint64_t sample = a->sample_due ? (a->edge_ns + a->sample_ns) : NEVER;
		const uint64_t lines = a->next_due ? a->next_ns : NEVER;
		const uint64_t abandon = message ? (a->edge_ns + ABANDON_NS) : NEVER;
		const uint64_t kept = ((a->state == ADAPTER_IDLE) && (a->step != 0) && !a->next_due) ? (a->next_ns + RESULT_KEPT_NS) : NEVER;
		const uint64_t let_go = force_on(a) ? (a->taken_ns + LET_GO_NS) : NEVER;
		const uint64_t shake = (a->shake_strength != 0) ? a->shake_until_ns : NEVER;
		uint64_t first = sample;

		first = (lines < first) ? lines : first;
		first = (abandon < first) ? abandon : first;
		first = (kept < first) ? kept : first;
		first = (let_go < first) ? let_go : first;
		first = (shake < first) ? shake : first;
		if (first > now_ns) {
			break;
		}
		a->now_ns = (first > a->now_ns) ? first : a->now_ns;
		if (first == sample) {
			bit_take(a);
		} else if (first == lines) {
			a->shown = a->next;
			a->next_due = false;
		} else if (first == abandon) {
			cut_short(a);
			to_idle(a, 0);
		} else if (first == kept) {
			to_idle(a, 0);
		} else if (first == let_go) {
			forces_end(a);
			a->let_go++;
		} else {
			a->shake_strength = 0;
		}
	}
	a->now_ns = now_ns;
}

void adapter_init(adapter_t *adapter) {
	memset(adapter, 0, sizeof(*adapter));
	adapter->ready = true;
	adapter->version = VERSION_DEFAULT;
	adapter->answer_ns = ANSWER_NS;
	adapter->sample_ns = SAMPLE_NS;
	adapter->buttons[0] = BUTTONS_RELEASED;
	adapter->buttons[1] = BUTTONS_RELEASED;
	adapter->wheel = WHEEL_CENTRE;
	adapter->th = true;
	adapter->tr = true;
	adapter->shown = ADAPTER_TL | NIBBLE_IDLE;
}

void adapter_lines(adapter_t *adapter, uint64_t now_ns, bool th, bool tr) {
	advance(adapter, now_ns);
	if (adapter->th != th) {
		adapter->th = th;
		th_changed(adapter);
	}
	if (adapter->tr != tr) {
		adapter->tr = tr;
		tr_changed(adapter);
	}
}

uint8_t adapter_read(adapter_t *adapter, uint64_t now_ns) {
	advance(adapter, now_ns);
	if (adapter->next_due && ((adapter->next_ns - now_ns) <= NIBBLE_BEFORE_NS)) {
		return (uint8_t)((adapter->shown & ADAPTER_TL) | (adapter->next & ADAPTER_NIBBLE));
	}
	return adapter->shown;
}

int32_t adapter_force(adapter_t *adapter, uint64_t now_ns, uint8_t x) {
	advance(adapter, now_ns);

	const int32_t away = (int32_t)x - adapter->spring_centre;
	const int32_t distance = (away < 0) ? -away : away;
	const int32_t spring = (adapter->spring_strength * ((distance < SPRING_WHOLE) ? distance : SPRING_WHOLE)) / SPRING_WHOLE;
	const int32_t constant = (adapter->constant_dir == 0) ? -adapter->constant_strength : adapter->constant_strength;
	const int32_t force = ((away > 0) ? -spring : spring) + constant;

	if (force > FORCE_LIMIT) {
		return FORCE_LIMIT;
	}
	return (force < -FORCE_LIMIT) ? -FORCE_LIMIT : force;
}
