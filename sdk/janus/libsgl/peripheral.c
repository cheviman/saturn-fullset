/**
 *    Name:         peripheral.c
 *    Description:  Smpc_Peripheral and Smpc_Status (#932): SGL's records of the peripherals and of the SMPC's status,
 *                  filled from Janus's collection each time an INTBACK is complete
 *    Version:      0.2.0
 *    Created:      21-12-2026
 *    Modified:     25-12-2026 (0.2.0: spec/sgl/peripheral.md's entries, once a slSynch interval, #948)
 *    Author:       Sebastian Toyos
 *
 *    system.c names both functions weakly, so a program that reads neither variable doesn't link this file and its
 *    INTBACKs cost it nothing more.
 *
 *    What each entry holds and when it changes is peripheral.md's ("The entries: Smpc_Peripheral and Smpc_Status").
 *    What differs from SGL, stated there and in docs/decisions.md (#948): with a port in direct mode the entries still
 *    change once a slSynch interval, not once every two, and a gun works with an interval of 1 too.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include <smpc.h>

#include "include/sl_def.h"

/* SaturnRingLib reads port 1's peripherals from entry 0 on and port 2's from entry 15 on, 6 of each. */
#define SGL_PORT_ENTRIES	15
#define SGL_ENTRIES		(MAX_PORTS * SGL_PORT_ENTRIES)

/* Every button of data released: 0 is pressed, as the SMPC gives a pad's (ST-169-R1 3.3) and SaturnRingLib reads. */
#define DATA_RELEASED		0xFFFF

/* The two button bytes, data. The bytes after them go from the record's byte 8 on, and what a peripheral doesn't write
 * there stays from the one before it. */
#define DATA_BYTES		2
#define EXTENSION_BYTES		sizeof(((PerDigital *)0)->dummy2)

/* A mouse's and a gun's buttons in data, 0 when pressed: at the bits of A, B, C and START of a pad (ST-169-R1 table
 * 3.10), and the mouse's movement at its directions. */
#define POINT_LEFT		(1U << 10)
#define POINT_RIGHT		(1U << 9)
#define POINT_MIDDLE		(1U << 8)
#define POINT_START		(1U << 11)
#define POINT_X_PLUS		(1U << 15)
#define POINT_X_MINUS		(1U << 14)
#define POINT_Y_MINUS		(1U << 13)
#define POINT_Y_PLUS		(1U << 12)

/* A mouse's first byte (ST-169-R1 tables 3.12 and 3.16). */
#define MOUSE_LEFT		0x01
#define MOUSE_RIGHT		0x02
#define MOUSE_MIDDLE		0x04
#define MOUSE_START		0x08
#define MOUSE_X_NEGATIVE	0x10
#define MOUSE_Y_NEGATIVE	0x20
#define MOUSE_X_OVER		0x40
#define MOUSE_Y_OVER		0x80
/* What the sign bit is worth, the movement's ninth, and what the over bit adds in its direction. */
#define MOUSE_SIGN		256
#define MOUSE_OVER		256

/* What an entry starts with after its button bytes, in the reading that finds the peripheral: a wheel's position and the
 * two bytes after it at the center, and a keyboard's flags with no key (records/smpc_entries.txt; ST-169-R1's keyboard
 * has bits 2 and 1 always at 1). The others' are the first reading's own. */
#define WHEEL_BYTES		3
#define WHEEL_START		0x7F
#define KEYBOARD_FLAGS		0x06
#define KEYBOARD_NO_KEY		0x00

/* A device the SMPC doesn't know leaves its Mega Drive id in the port's status, with no connectors (ST-169-R1 figure
 * 3.14): the entry's id is that one in the low 4 bits and these. The Stunner's, MEGA_ID_StnShooting, gives FAH. */
#define UNKNOWN_ID		0xF0
#define STATUS_ID(status)	((uint8_t)(UNKNOWN_ID | ((status) >> 4)))

/* The place of each byte of the status (ST-169-R1 pp. 38 to 41, INTBACK's OREGs). */
#define STATUS_FLAGS		0
#define STATUS_YEAR		1
#define STATUS_MONTH		3
#define STATUS_DATE		4
#define STATUS_HOUR		5
#define STATUS_MINUTE		6
#define STATUS_SECOND		7
#define STATUS_CARTRIDGE	8
#define STATUS_AREA		9
#define STATUS_SYSTEM		10
#define STATUS_SMEM		12

#define ENTRY_EMPTY	{ .id = PER_ID_NotConnect, .data = DATA_RELEASED, .push = DATA_RELEASED, .pull = DATA_RELEASED }

#define ENTRIES_5_EMPTY	ENTRY_EMPTY, ENTRY_EMPTY, ENTRY_EMPTY, ENTRY_EMPTY, ENTRY_EMPTY
#define PORT_EMPTY	ENTRIES_5_EMPTY, ENTRIES_5_EMPTY, ENTRIES_5_EMPTY

/* Nothing connected until the first INTBACK is complete: an id of 0 would be a peripheral to SaturnRingLib. */
static PerDigital _peripherals[] = { PORT_EMPTY, PORT_EMPTY };
_Static_assert((sizeof(_peripherals) / sizeof(_peripherals[0])) == SGL_ENTRIES, "every entry starts empty");
static SmpcStatus _status;

PerDigital *Smpc_Peripheral = _peripherals;
SmpcStatus *Smpc_Status = &_status;

/* Called from the V-blank-in and from the SMPC's interrupt (system.c). */
extern void _sgl_peripheral_frame(void);
extern void _sgl_peripheral_status(const uint8_t *oregs);

/* An entry's id, data, push and pull. push has 0 only in the first reading that finds a button down and pull in the
 * first that finds it up again. A new id starts with the three released, whatever is down, which is a push in the next
 * one. Whether the id was new. */
static bool
_entry_data_set(PerDigital *entry, uint8_t id, uint16_t data)
{
	if (entry->id != id) {
		entry->id = id;
		entry->data = DATA_RELEASED;
		entry->push = DATA_RELEASED;
		entry->pull = DATA_RELEASED;

		return true;
	}

	const uint16_t old = entry->data;

	entry->data = data;
	entry->push = (uint16_t)(data | ~old);
	entry->pull = (uint16_t)(old | ~data);

	return false;
}

/* One axis of a mouse's movement: 9 bits in two's complement, the byte and its sign, and 256 more with the over bit.
 * ST-169-R1's table 3.16 calls the byte an absolute value, which input_update() (janus/input.h) follows: with a mouse
 * that sends it so, SGL moves -5 by -251. //? What a real mouse sends isn't measured. */
static int32_t
_mouse_movement(uint8_t byte, bool negative, bool over)
{
	return negative ? (byte - MOUSE_SIGN - (over ? MOUSE_OVER : 0)) : (byte + (over ? MOUSE_OVER : 0));
}

static void
_entry_mouse_set(PerDigital *entry, const smpc_peripheral_t *peripheral)
{
	PerPoint * const point = (PerPoint *)entry;
	const uint8_t flags = peripheral->data[0];
	const bool x_over = ((flags & MOUSE_X_OVER) != 0);
	const bool y_over = ((flags & MOUSE_Y_OVER) != 0);
	const int32_t x = _mouse_movement(peripheral->data[1], ((flags & MOUSE_X_NEGATIVE) != 0), x_over);
	const int32_t y = _mouse_movement(peripheral->data[2], ((flags & MOUSE_Y_NEGATIVE) != 0), y_over);
	uint16_t down = 0;

	down |= ((flags & MOUSE_LEFT) != 0) ? POINT_LEFT : 0;
	down |= ((flags & MOUSE_RIGHT) != 0) ? POINT_RIGHT : 0;
	down |= ((flags & MOUSE_MIDDLE) != 0) ? POINT_MIDDLE : 0;
	down |= ((flags & MOUSE_START) != 0) ? POINT_START : 0;
	/* //? A negative movement with its over bit gave no direction in the only one measured, y's -300: none here, for
	 * x too. */
	down |= (x > 0) ? POINT_X_PLUS : (((x < 0) && !x_over) ? POINT_X_MINUS : 0);
	down |= (y > 0) ? POINT_Y_PLUS : (((y < 0) && !y_over) ? POINT_Y_MINUS : 0);

	/* x and y are sums, which wrap at 16 bits and only the program puts back to 0; the first reading adds nothing. */
	if (!_entry_data_set(entry, peripheral->type, (uint16_t)~down)) {
		point->x = (uint16_t)(point->x + x);
		point->y = (uint16_t)(point->y - y);
	}
}

/* One peripheral's record. */
static void
_entry_set(PerDigital *entry, const smpc_peripheral_t *peripheral)
{
	if ((peripheral->type == ID_POINTER) || (peripheral->type == ID_MOUSE)) {
		_entry_mouse_set(entry, peripheral);

		return;
	}

	uint8_t buttons[DATA_BYTES];

	/* A Mega Drive pad of 3 buttons has one byte */
	for (uint32_t i = 0; i < DATA_BYTES; i++) {
		buttons[i] = (i < peripheral->size) ? peripheral->data[i] : (uint8_t)DATA_RELEASED;
	}

	uint8_t * const after = (uint8_t *)entry->dummy2;

	const bool found = _entry_data_set(entry, peripheral->type, (uint16_t)((buttons[0] << 8) | buttons[1]));

	if (found && (peripheral->type == ID_RACING)) {
		(void)memset(after, WHEEL_START, WHEEL_BYTES);

		return;
	}

	if (found && (peripheral->type == ID_KEYBOARD)) {
		after[0] = KEYBOARD_FLAGS;
		after[1] = KEYBOARD_NO_KEY;

		return;
	}

	/* The axes, or a keyboard's flags and key, in the order the SMPC gives them */
	for (uint32_t i = DATA_BYTES; (i < peripheral->size) && ((i - DATA_BYTES) < EXTENSION_BYTES); i++) {
		after[i - DATA_BYTES] = peripheral->data[i];
	}
}

/* The Virtua Gun of a port the program reads (slSetPortSelect1), which Janus reads at each V-blank-in then
 * (smpc_peripheral_guns_auto_set): x is HCNT as VDP2 latched it, two for each dot of a normal resolution, and y VCNT; 0
 * when it latched nothing, and in the reading that finds the gun, as SGL's, which has no latch yet. */
static void
_entry_gun_set(PerDigital *entry, const smpc_peripheral_gun_t *gun)
{
	PerPoint * const point = (PerPoint *)entry;
	uint16_t down = 0;

	down |= gun->trigger ? POINT_LEFT : 0;
	down |= gun->start ? POINT_START : 0;

	const bool seen = !_entry_data_set(entry, PER_ID_StnShooting, (uint16_t)~down) && gun->seen;

	point->x = seen ? gun->hcnt : 0;
	point->y = seen ? gun->vcnt : 0;
}

/* A port's entries: a peripheral connected directly is the first, a multitap's connector n the nth. */
static void
_port_set(PerDigital *entries, uint8_t port)
{
	const smpc_peripheral_port_t * const raw = smpc_peripheral_raw_port(port);
	const smpc_peripheral_gun_t * const gun = smpc_peripheral_gun_get(port);
	uint32_t filled = 0;

	if (gun != NULL) {
		_entry_gun_set(&entries[0], gun);
		filled |= 1U;
	} else if (raw->peripheral->capacity > 1) {
		const smpc_peripheral_t *peripheral;

		TAILQ_FOREACH (peripheral, &raw->peripherals, peripherals) {
			const uint32_t connector = peripheral->port - 1U;

			_entry_set(&entries[connector], peripheral);
			filled |= 1U << connector;
		}
	} else if (raw->peripheral->connected != 0) {
		_entry_set(&entries[0], raw->peripheral);
		filled |= 1U;
	} else if ((PORT_STATUS_CONNECTORS(raw->status) == 0) && (STATUS_ID(raw->status) != PER_ID_NotConnect)) {
		/* //? Only the Stunner's is measured. */
		(void)_entry_data_set(&entries[0], STATUS_ID(raw->status), DATA_RELEASED);
		filled |= 1U;
	}

	for (uint32_t i = 0; i < SGL_PORT_ENTRIES; i++) {
		if (((filled & (1U << i)) == 0) && (entries[i].id != PER_ID_NotConnect)) {
			(void)_entry_data_set(&entries[i], PER_ID_NotConnect, DATA_RELEASED);
		}
	}
}

/* The status's bytes in the order the SMPC gives them, which is the record's: as soon as an INTBACK that asked for the
 * status has them, in its V blank (smpc_peripheral_intback_t's status_ready). */
void
_sgl_peripheral_status(const uint8_t *oregs)
{
	_status.cond = oregs[STATUS_FLAGS];
	_status.rtc.year = (uint16_t)((oregs[STATUS_YEAR] << 8) | oregs[STATUS_YEAR + 1]);
	_status.rtc.month = oregs[STATUS_MONTH];
	_status.rtc.date = oregs[STATUS_DATE];
	_status.rtc.hour = oregs[STATUS_HOUR];
	_status.rtc.minute = oregs[STATUS_MINUTE];
	_status.rtc.second = oregs[STATUS_SECOND];
	_status.ctg = oregs[STATUS_CARTRIDGE];
	_status.area = oregs[STATUS_AREA];
	_status.system = (uint16_t)((oregs[STATUS_SYSTEM] << 8) | oregs[STATUS_SYSTEM + 1]);
	(void)memcpy(&_status.smem, &oregs[STATUS_SMEM], sizeof(_status.smem));
}

/* From the V-blank-in that sends a slSynch interval's INTBACK, before it: the entries get what the INTBACK before read,
 * so a program that looks at them once for each slSynch sees every push once, and only once. */
void
_sgl_peripheral_frame(void)
{
	if (!smpc_peripheral_process()) {
		return;
	}

	for (uint32_t port = 0; port < MAX_PORTS; port++) {
		_port_set(&_peripherals[port * SGL_PORT_ENTRIES], (uint8_t)(port + 1));
	}
}
