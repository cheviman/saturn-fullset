/**
 *    Name:         smpc_wheel_force.c
 *    Description:  The console's side of docs/wheel-force.md: the forces the program asked for, sent to the wheel adapter
 *                  over TH and TR in SH-2 direct mode, a message a field on each port at most (#1071)
 *    Version:      0.1.0
 *    Created:      26-12-2026
 *    Modified:     26-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The sections named here are that document's. A message goes from the SMPC's interrupt (level 8), once the field's
 *    INTBACK is over (__smpc_port_turn): some time after V-BLANK-OUT, so it ends long before the V-blank-in that sends
 *    the next one, and the port is always the SMPC's then. It waits for an answer at each step, so the interrupts above
 *    it only make it longer.
 */

#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include <cpu/frt.h>
#include <cpu/intc.h>

#include <smpc/map.h>
#include <smpc/peripheral.h>
#include <smpc/port.h>
#include <smpc/smc.h>
#include <smpc/wheel_force.h>

#include "smpc-internal.h"

/* The port's lines in PDR and DDR (section 1; ST-169-R1 table 3.22, p. 86) */
#define LINE_TH			0x40
#define LINE_TR			0x20
#define LINE_TL			0x10
#define LINES_NIBBLE		0x0F
#define LINES_CONSOLE		(LINE_TH | LINE_TR)
#define LINES_INPUT		0x00
#define LINES_LOW		0x00

/* The answers (sections 2, 4.2 and 4.4) */
#define ANSWER_IDLE		0x01
#define ANSWER_GREETING		0x0A
#define ANSWER_TAKEN		0x09
#define ANSWER_WRONG		0x06
#define ANSWER_UNKNOWN		0x03
#define STATE_READY		0x01
#define STATE_ACTIVE		0x02

/* The adapter's versions (section 9): 0 and 15 aren't any's. This is written in the first one's */
#define VERSION_FIRST		1
#define VERSION_LAST		14
#define VERSION_OURS		1

/* The order (sections 4.3 and 5) */
#define ORDER_NUMBERS		3
#define ORDER_CHECKED		(1 + ORDER_NUMBERS)
#define ORDER_VERSION_SHIFT	4
#define BYTE_TOP_BIT		0x80
#define BYTE_BITS		8
#define CRC_POLYNOMIAL		0x07
#define CRC_START		0xFF

/* The times (section 6) */
#define US_PER_MS		1000U
#define HOLD_US			4U	/* T1 */
#define ANSWER_US		100U	/* T5 */
#define MESSAGE_US		1000U	/* T6 */
#define RESEND_FIELDS		4	/* T9 */
#define SMPC_FREE_US		100U	/* "When" */

/* A wheel that has never answered is greeted this many times (section 3); an adapter that did and stops is asked this
 * many fields in a row before it is taken for gone */
#define GREETINGS		3
#define ADAPTER_MISSES		8
/* The fields the messages go on for after the program's last reading of its peripherals (section 7) */
#define ALIVE_FIELDS		15

/* A shake's length in fields, rounded up, for as long as which the adapter has to keep hearing from us (T8). Counted at
 * the faster of the two rates it would come short at the other: 60 fields a second, over 50 it lasts longer */
#define FIELDS_PER_SECOND	60U
#define LENGTH_PER_SECOND	100U

typedef enum {
	ORDER_STOP,
	ORDER_SPRING,
	ORDER_CONSTANT,
	ORDER_SHAKE,
	ORDER_COUNT
} order_t;

#define ORDER_BIT(order)	(1U << (order))
/* Which of a spring's and a constant's numbers is the strength */
#define NUMBER_STRENGTH		1

typedef enum {
	FOUND_ASKING,	/* a wheel there that hasn't said what it is */
	FOUND_ADAPTER,
	FOUND_NONE	/* a wheel that doesn't answer */
} found_t;

typedef enum {
	MESSAGE_LOST,		/* an answer didn't come, or wasn't the one */
	MESSAGE_NOT_READY,	/* an adapter with no motor yet: no order sent */
	MESSAGE_TAKEN,
	MESSAGE_WRONG,
	MESSAGE_UNKNOWN
} message_t;

typedef struct {
	volatile uint8_t found;
	volatile bool ready;
	uint8_t misses;
	uint8_t wait;		/* the fields to let go by before the next message, with nothing new to say */
	uint8_t pending;	/* the orders to send, ORDER_BIT of each */
	bool refresh_constant;	/* which force the next repeated order says: they take turns */
	uint16_t shake_fields;	/* what is left of the shake */
	uint8_t numbers[ORDER_COUNT][ORDER_NUMBERS];
} force_port_t;

static force_port_t _ports[MAX_PORTS];
static uint8_t _takes_seen = 0;
static uint8_t _fields_unread = 0;

/* The FRT's counts of this message's limits, and where it began */
typedef struct {
	uint8_t port;
	uint16_t start;
	uint16_t hold;
	uint16_t answer;
	uint16_t whole;
} message_limits_t;

/* At least that long: rounded up, and one count for the one that was already going */
static uint16_t
_counts(uint32_t count_1ms, uint32_t us)
{
	return (uint16_t)(((count_1ms * us) + (US_PER_MS - 1)) / US_PER_MS) + 1;
}

static uint8_t
_crc(const uint8_t *bytes)
{
	uint8_t crc = CRC_START;

	for (uint32_t i = 0; i < ORDER_CHECKED; i++) {
		crc ^= bytes[i];
		for (uint32_t bit = 0; bit < BYTE_BITS; bit++) {
			crc = (uint8_t)((crc << 1) ^ (((crc & BYTE_TOP_BIT) != 0) ? CRC_POLYNOMIAL : 0));
		}
	}

	return crc;
}

/* Puts the lines, TR with a new level, and waits for TL to have it (section 4). false when it doesn't come in time.
 * The time is looked at before the read it judges: an interrupt between the two can't turn an answer into none. */
static bool
_edge(const message_limits_t *limits, uint8_t lines, uint8_t *nibble)
{
	const uint8_t want = ((lines & LINE_TR) != 0) ? LINE_TL : 0;
	bool late = false;

	smpc_port_data_set(limits->port, lines);

	const uint16_t start = cpu_frt_count_get();

	while (true) {
		const uint8_t pins = smpc_port_data_get(limits->port);

		if ((pins & LINE_TL) == want) {
			*nibble = pins & LINES_NIBBLE;
			return true;
		}
		if (late) {
			return false;
		}

		const uint16_t now = cpu_frt_count_get();

		late = ((uint16_t)(now - start) >= limits->answer) || ((uint16_t)(now - limits->start) >= limits->whole);
	}
}

/* TR down and up with TH at 1: a nibble, and the same one inverted */
static bool
_pulse(const message_limits_t *limits, uint8_t *nibble)
{
	uint8_t inverted;

	return _edge(limits, LINE_TH, nibble) &&
	    _edge(limits, LINES_CONSOLE, &inverted) &&
	    ((*nibble ^ inverted) == LINES_NIBBLE);
}

/* The pending orders, which the program's calls change too, from any of its interrupts */
static void
_pending_change(force_port_t *force, uint32_t done, uint32_t more)
{
	const uint8_t level = cpu_intc_mask_get();

	cpu_intc_mask_set(CPU_INTC_PRIORITY_VBLANK_IN);
	force->pending = (uint8_t)((force->pending & ~done) | more);
	cpu_intc_mask_set(level);
}

/* What goes in this message, taken from the pending ones: an order that comes in while it is sent is kept for the next */
static order_t
_order_take(force_port_t *force, uint8_t *bytes)
{
	static const uint8_t first_to_last[] = { ORDER_STOP, ORDER_SHAKE, ORDER_SPRING, ORDER_CONSTANT };

	const uint8_t level = cpu_intc_mask_get();

	cpu_intc_mask_set(CPU_INTC_PRIORITY_VBLANK_IN);

	order_t order = ORDER_COUNT;

	for (uint32_t i = 0; (i < ORDER_COUNT) && (order == ORDER_COUNT); i++) {
		if ((force->pending & ORDER_BIT(first_to_last[i])) != 0) {
			order = (order_t)first_to_last[i];
		}
	}

	if (order == ORDER_COUNT) {
		/* Nothing new: a force said again, so that the adapter doesn't let go (T8), or no force at all */
		const bool on = (force->numbers[ORDER_SPRING][NUMBER_STRENGTH] != 0) ||
		    (force->numbers[ORDER_CONSTANT][NUMBER_STRENGTH] != 0) || (force->shake_fields != 0);

		order = !on ? ORDER_STOP : (force->refresh_constant ? ORDER_CONSTANT : ORDER_SPRING);
		force->refresh_constant = !force->refresh_constant;
	}

	force->pending &= (uint8_t)~ORDER_BIT(order);

	bytes[0] = (uint8_t)((VERSION_OURS << ORDER_VERSION_SHIFT) | order);
	for (uint32_t i = 0; i < ORDER_NUMBERS; i++) {
		bytes[1 + i] = force->numbers[order][i];
	}

	cpu_intc_mask_set(level);

	return order;
}

static message_t
_order_send(const message_limits_t *limits, const uint8_t *bytes)
{
	uint8_t nibble;
	uint8_t tr = LINE_TR;

	for (uint32_t i = 0; i <= ORDER_CHECKED; i++) {
		for (uint8_t bit = BYTE_TOP_BIT; bit != 0; bit >>= 1) {
			const uint8_t th = ((bytes[i] & bit) != 0) ? LINE_TH : 0;

			/* The bit first, in a write of its own, and then the clock (section 4.3) */
			smpc_port_data_set(limits->port, th | tr);
			tr ^= LINE_TR;
			if (!_edge(limits, th | tr, &nibble)) {
				return MESSAGE_LOST;
			}
		}
	}

	smpc_port_data_set(limits->port, LINES_CONSOLE);
	if (!_pulse(limits, &nibble)) {
		return MESSAGE_LOST;
	}

	switch (nibble) {
	case ANSWER_TAKEN:
		return MESSAGE_TAKEN;
	case ANSWER_WRONG:
		return MESSAGE_WRONG;
	case ANSWER_UNKNOWN:
		return MESSAGE_UNKNOWN;
	default:
		return MESSAGE_LOST;
	}
}

/* The greeting, and the order if there is a motor to take it (sections 4.1 to 4.4), the port already ours */
static message_t
_message(force_port_t *force, const message_limits_t *limits)
{
	uint8_t nibble;

	while ((uint16_t)(cpu_frt_count_get() - limits->start) < limits->hold) {
	}

	if ((smpc_port_data_get(limits->port) & (LINE_TL | LINES_NIBBLE)) != (LINE_TL | ANSWER_IDLE)) {
		return MESSAGE_LOST;
	}
	if (!_pulse(limits, &nibble) || (nibble != ANSWER_GREETING)) {
		return MESSAGE_LOST;
	}
	if (!_pulse(limits, &nibble) || (nibble < VERSION_FIRST) || (nibble > VERSION_LAST)) {
		return MESSAGE_LOST;
	}
	if (!_pulse(limits, &nibble)) {
		return MESSAGE_LOST;
	}
	if ((nibble & STATE_READY) == 0) {
		return MESSAGE_NOT_READY;
	}
	if ((nibble & STATE_ACTIVE) == 0) {
		/* The adapter let go, or has just started: what the program has on goes again (section 7) */
		_pending_change(force, 0,
		    ((force->numbers[ORDER_SPRING][NUMBER_STRENGTH] != 0) ? ORDER_BIT(ORDER_SPRING) : 0) |
		    ((force->numbers[ORDER_CONSTANT][NUMBER_STRENGTH] != 0) ? ORDER_BIT(ORDER_CONSTANT) : 0));
	}

	uint8_t bytes[ORDER_CHECKED + 1];
	const order_t order = _order_take(force, bytes);

	bytes[ORDER_CHECKED] = _crc(bytes);

	const message_t sent = _order_send(limits, bytes);

	if ((sent == MESSAGE_LOST) || (sent == MESSAGE_WRONG)) {
		_pending_change(force, 0, ORDER_BIT(order));
	}

	return sent;
}

/* Takes the port, sends, and gives it back, in the orders of sections 4.1 and 4.4 */
static message_t
_port_send(force_port_t *force, uint8_t port, uint32_t count_1ms)
{
	smpc_port_data_set(port, LINES_CONSOLE);
	smpc_port_direction_set(port, LINES_CONSOLE);
	smpc_port_direct_set(port, true);

	const message_limits_t limits = {
		.port = port,
		.start = cpu_frt_count_get(),
		.hold = _counts(count_1ms, HOLD_US),
		.answer = _counts(count_1ms, ANSWER_US),
		.whole = _counts(count_1ms, MESSAGE_US)
	};
	const message_t sent = _message(force, &limits);

	smpc_port_data_set(port, LINES_CONSOLE);
	smpc_port_direct_set(port, false);
	smpc_port_direction_set(port, LINES_INPUT);
	smpc_port_data_set(port, LINES_LOW);

	return sent;
}

/* A shake is of its moment: one nothing can make now isn't kept for a wheel plugged in later, as the other two are */
static void
_shake_drop(force_port_t *force)
{
	_pending_change(force, ORDER_BIT(ORDER_SHAKE), 0);
	force->shake_fields = 0;
}

/* Whether the port gets a message this field */
static bool
_port_due(force_port_t *force)
{
	if (force->found == FOUND_NONE) {
		_shake_drop(force);
		return false;
	}
	if (force->found == FOUND_ASKING) {
		return true;
	}
	if (force->ready) {
		if (force->pending != 0) {
			return true;
		}
		if ((force->numbers[ORDER_SPRING][NUMBER_STRENGTH] == 0) &&
		    (force->numbers[ORDER_CONSTANT][NUMBER_STRENGTH] == 0) && (force->shake_fields == 0)) {
			return false;
		}
	}
	if (force->wait != 0) {
		force->wait--;
		return false;
	}

	return true;
}

static void
_port_answered(force_port_t *force, message_t sent)
{
	if (sent == MESSAGE_LOST) {
		force->misses++;
		if (force->misses >= ((force->found == FOUND_ADAPTER) ? ADAPTER_MISSES : GREETINGS)) {
			force->found = FOUND_NONE;
			force->ready = false;
			_shake_drop(force);
		}
		return;
	}

	force->misses = 0;
	force->found = FOUND_ADAPTER;
	force->ready = (sent != MESSAGE_NOT_READY);
	if (!force->ready) {
		_shake_drop(force);
	}
	force->wait = RESEND_FIELDS - 1;
}

/* The SMPC done with the INTBACK: SF at 0, waited for a little.
 * //? With its last interrupt the manual has the INTBACK ended (ST-169-R1 figure 3.3, p. 51); when SF falls is not said. */
static bool
_smpc_free(uint32_t count_1ms)
{
	const uint16_t limit = _counts(count_1ms, SMPC_FREE_US);
	const uint16_t start = cpu_frt_count_get();

	while ((MEMORY_READ(8, SMPC(SF)) & SMPC_SMC_SF_BUSY) != 0) {
		if ((uint16_t)(cpu_frt_count_get() - start) >= limit) {
			return false;
		}
	}

	return true;
}

/* __smpc_port_turn: at the end of each INTBACK's collection */
static void
_turn(void)
{
	uint8_t ids[MAX_PORTS];

	__smpc_peripheral_direct_ids(ids);

	const uint8_t takes = __smpc_peripheral_takes;

	if (takes != _takes_seen) {
		_takes_seen = takes;
		_fields_unread = 0;
	} else if (_fields_unread <= ALIVE_FIELDS) {
		_fields_unread++;
	}

	/* 0 with the FRT on an external clock: nothing to time the answers with */
	const uint32_t count_1ms = cpu_frt_count_1ms_get();

	for (uint32_t port_idx = 0; port_idx < MAX_PORTS; port_idx++) {
		force_port_t * const force = &_ports[port_idx];

		if ((force->shake_fields != 0) && ((force->pending & ORDER_BIT(ORDER_SHAKE)) == 0)) {
			force->shake_fields--;
		}

		if ((ids[port_idx] != ID_RACING) || ((__smpc_port_direct() & (1U << port_idx)) != 0)) {
			/* Something else, or nothing, or the program's: whatever comes next is asked again */
			force->found = FOUND_ASKING;
			force->ready = false;
			force->misses = 0;
			_shake_drop(force);
			continue;
		}

		if ((_fields_unread > ALIVE_FIELDS) || (count_1ms == 0) || !_port_due(force) || !_smpc_free(count_1ms)) {
			continue;
		}

		_port_answered(force, _port_send(force, (uint8_t)(port_idx + 1), count_1ms));
	}
}

static force_port_t *
_force_get(uint8_t port)
{
	assert((port >= 1) && (port <= MAX_PORTS));

	__smpc_port_turn = _turn;

	return &_ports[port - 1];
}

/* The new numbers and what they leave to send, together: _turn's interrupt reads them */
static void
_order_set(uint8_t port, order_t order, uint8_t first, uint8_t second, uint8_t third)
{
	force_port_t * const force = _force_get(port);
	uint8_t * const numbers = force->numbers[order];
	const uint8_t level = cpu_intc_mask_get();

	cpu_intc_mask_set(CPU_INTC_PRIORITY_VBLANK_IN);

	/* The same spring every frame is not a new one; a shake always is */
	if ((order == ORDER_SHAKE) || (numbers[0] != first) || (numbers[1] != second)) {
		numbers[0] = first;
		numbers[1] = second;
		numbers[2] = third;
		force->pending |= ORDER_BIT(order);
	}

	if (order == ORDER_SHAKE) {
		force->shake_fields = ((first == 0) || (second == 0)) ? 0 :
		    (uint16_t)(((third * FIELDS_PER_SECOND) + (LENGTH_PER_SECOND - 1)) / LENGTH_PER_SECOND);
	}

	cpu_intc_mask_set(level);
}

bool
smpc_wheel_force_available(uint8_t port)
{
	const force_port_t * const force = _force_get(port);

	return (force->found == FOUND_ADAPTER) && force->ready;
}

void
smpc_wheel_force_spring(uint8_t port, uint8_t centre, uint8_t strength)
{
	_order_set(port, ORDER_SPRING, centre, strength, 0);
}

void
smpc_wheel_force_constant(uint8_t port, smpc_wheel_force_dir_t dir, uint8_t strength)
{
	_order_set(port, ORDER_CONSTANT, (dir == SMPC_WHEEL_FORCE_LEFT) ? SMPC_WHEEL_FORCE_LEFT : SMPC_WHEEL_FORCE_RIGHT,
	    strength, 0);
}

void
smpc_wheel_force_shake(uint8_t port, uint8_t strength, uint8_t hz, uint8_t length)
{
	_order_set(port, ORDER_SHAKE, strength, hz, length);
}

void
smpc_wheel_force_stop(uint8_t port)
{
	force_port_t * const force = _force_get(port);
	const uint8_t level = cpu_intc_mask_get();

	cpu_intc_mask_set(CPU_INTC_PRIORITY_VBLANK_IN);

	force->numbers[ORDER_SPRING][NUMBER_STRENGTH] = 0;
	force->numbers[ORDER_CONSTANT][NUMBER_STRENGTH] = 0;
	/* A shake sent now and lost would go again after the stop: with no strength it ends nothing more */
	force->numbers[ORDER_SHAKE][0] = 0;
	force->shake_fields = 0;
	force->pending = ORDER_BIT(ORDER_STOP);

	cpu_intc_mask_set(level);
}
