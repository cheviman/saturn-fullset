/**
 *    Name:         peripheral.c
 *    Description:  Smpc_Peripheral and Smpc_Status (#932): SGL's records of the peripherals and of the SMPC's status,
 *                  filled from Janus's collection each time an INTBACK is complete
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    system.c names _sgl_peripheral_complete weakly, so a program that reads neither variable doesn't link this file
 *    and its INTBACKs cost it nothing more.
 *
 *    //? What spec/ says of the two variables is their types (interface.json): what SGL puts in them, and when, isn't
 *    measured. What is here comes from two sources, and each choice names its own: the bytes an INTBACK returns
 *    (ST-169-R1), and what SaturnRingLib (MIT, saturnringlib/srl_input.hpp and srl_datetime.hpp at 796552f), which runs
 *    on SGL, reads from them. The fields neither of them settles say so.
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

/* The two button bytes, data; the bytes after them go from the record's byte 8 on, where PerAnalog has x, y, z and
 * dummy1: SaturnRingLib reads a wheel's, a stick's and a 3D pad's axes there in the order the SMPC gives them. */
#define DATA_BYTES		2
#define EXTENSION_BYTES		sizeof(((PerDigital *)0)->dummy2)

/* A mouse's and a gun's buttons as SaturnRingLib reads them: in a pad's places, 0 when pressed (A, C, B and START of
 * ST-169-R1 table 3.10, bits 10, 9, 8 and 11). The SMPC gives a mouse's as 1 when pressed and in its own places
 * (tables 3.12 and 3.16), so what SGL gives isn't the bytes as they come. */
#define POINT_LEFT		(1U << 10)
#define POINT_RIGHT		(1U << 9)
#define POINT_MIDDLE		(1U << 8)
#define POINT_START		(1U << 11)

/* A mouse's first byte (ST-169-R1 tables 3.12 and 3.16). */
#define MOUSE_LEFT		0x01
#define MOUSE_RIGHT		0x02
#define MOUSE_MIDDLE		0x04
#define MOUSE_START		0x08
#define MOUSE_X_NEGATIVE	0x10
#define MOUSE_Y_NEGATIVE	0x20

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

/* Called from the SMPC's interrupt (system.c). */
extern void _sgl_peripheral_complete(void);

static uint16_t
_mouse_buttons(uint8_t flags)
{
	uint16_t data = DATA_RELEASED;

	data &= ((flags & MOUSE_LEFT) != 0) ? ~POINT_LEFT : DATA_RELEASED;
	data &= ((flags & MOUSE_RIGHT) != 0) ? ~POINT_RIGHT : DATA_RELEASED;
	data &= ((flags & MOUSE_MIDDLE) != 0) ? ~POINT_MIDDLE : DATA_RELEASED;
	data &= ((flags & MOUSE_START) != 0) ? ~POINT_START : DATA_RELEASED;

	return data;
}

/* push and pull from two INTBACKs' data. //? By their names, a button that was pressed or released since the last
 * INTBACK, 0 for one that was, as data's: neither the names' meaning nor the level is in spec/, and SaturnRingLib works
 * its own out of data. */
static void
_edges_set(PerDigital *entry, uint16_t before)
{
	entry->push = (uint16_t)(entry->data | ~before);
	entry->pull = (uint16_t)(~entry->data | before);
}

/* One peripheral's record. //? ext isn't known and stays 0. */
static void
_entry_set(PerDigital *entry, const smpc_peripheral_t *peripheral)
{
	PerDigital made = { .id = peripheral->type };
	uint16_t before;

	if ((peripheral->type == ID_POINTER) || (peripheral->type == ID_MOUSE)) {
		PerPoint * const point = (PerPoint *)&made;
		const uint8_t flags = peripheral->data[0];
		const int16_t x = peripheral->data[1];
		const int16_t y = peripheral->data[2];

		made.data = _mouse_buttons(flags);
		before = _mouse_buttons(peripheral->previous_data[0]);

		/* //? This INTBACK's movement: whether SGL adds the movements up into a place isn't known. */
		point->x = (uint16_t)(((flags & MOUSE_X_NEGATIVE) != 0) ? -x : x);
		point->y = (uint16_t)(((flags & MOUSE_Y_NEGATIVE) != 0) ? -y : y);
	} else {
		made.data = (uint16_t)((peripheral->data[0] << 8) | peripheral->data[1]);
		before = (uint16_t)((peripheral->previous_data[0] << 8) | peripheral->previous_data[1]);

		if (peripheral->size > DATA_BYTES) {
			const uint32_t extra = peripheral->size - DATA_BYTES;

			(void)memcpy(made.dummy2, &peripheral->data[DATA_BYTES],
			    (extra < EXTENSION_BYTES) ? extra : EXTENSION_BYTES);
		}
	}

	_edges_set(&made, before);
	*entry = made;
}

/* The Virtua Gun, which Janus reads itself in SH-2 direct mode once a port's status names it (smpc/peripheral.h).
 * SaturnRingLib expects PER_ID_StnShooting with the trigger and START in the mouse's places. //? x and y are the dot and
 * the line VDP2 latched, in a normal resolution's dots; SGL's own values aren't known. */
static void
_entry_gun_set(PerDigital *entry, const smpc_peripheral_gun_t *gun)
{
	const uint16_t before = (entry->id == PER_ID_StnShooting) ? entry->data : DATA_RELEASED;
	PerDigital made = { .id = PER_ID_StnShooting, .data = DATA_RELEASED };
	PerPoint * const point = (PerPoint *)&made;

	made.data &= gun->trigger ? ~POINT_LEFT : DATA_RELEASED;
	made.data &= gun->start ? ~POINT_START : DATA_RELEASED;
	point->x = gun->hcnt >> 1;
	point->y = gun->vcnt;

	_edges_set(&made, before);
	*entry = made;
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
	}

	for (uint32_t i = 0; i < SGL_PORT_ENTRIES; i++) {
		if (((filled & (1U << i)) == 0) && (entries[i].id != PER_ID_NotConnect)) {
			entries[i] = (PerDigital)ENTRY_EMPTY;
		}
	}
}

/* The status's bytes in the order the SMPC gives them, which is the record's. SaturnRingLib reads rtc so: the year's two
 * bytes and the others in BCD, and the month's byte with the week day in its high four bits.
 * //? cond, ctg, area and system by their names and their order. */
static void
_status_set(const smpc_peripheral_status_t *status)
{
	const uint8_t * const oregs = status->oregs;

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

/* An INTBACK's collection is whole (smpc_peripheral_intback_t's complete). //? When SGL changes the records isn't
 * measured: here as soon as they arrive, in the display that follows the INTBACK's V-blank. */
void
_sgl_peripheral_complete(void)
{
	if (!smpc_peripheral_process()) {
		return;
	}

	for (uint32_t port = 0; port < MAX_PORTS; port++) {
		_port_set(&_peripherals[port * SGL_PORT_ENTRIES], (uint8_t)(port + 1));
	}

	smpc_peripheral_status_t status;

	if (smpc_peripheral_status_get(&status)) {
		_status_set(&status);
	}
}
