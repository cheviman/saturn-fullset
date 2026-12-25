/**
 *    Name:         draw_list_work.c
 *    Description:  draw_list in the program's memory (#579): the implementation of draw_list_work.h
 *    Version:      0.4.0
 *    Created:      08-12-2026
 *    Modified:     25-12-2026 (0.4.0: records drawn before the close, on the slave, and a record's commands in a row,
 *                  #1043, #1044);
 *                  21-12-2026 (0.3.1: the sort without a shift by a count, and only the passes the keys need; the near
 *                  limit worked out when the distance changes, #929);
 *                  14-12-2026 (0.3.0: draw_list_work_window_tables_get, #509);
 *                  10-12-2026 (0.2.1: a table's words without a shift by a count, in one copy of the loop, #624;
 *                  0.2.0: draw_list_work.h's 0.2.0, #579)
 *    Author:       Sebastian Toyos
 *
 *    The frame's state is here; the memory is the program's (draw_list_work_t). A window's order links its entries
 *    by their numbers in the half, through each entry's link word, and the close sorts it by the key word a byte at
 *    a time: a stable pass of the list for each byte, the low one first, the buckets read from the greatest down,
 *    which leaves the greatest key first and equal keys in the order they were linked (call order). Nothing moves
 *    in memory: the SCU's table gives the order, each transfer one entry's table.
 *
 *    The SCU and VDP1 VRAM are reached only through draw_list_work_bus.h, so this file builds on the PC, where a
 *    test gives its own bus (sdk/tests/draw_list_work, sdk/tests/sgl_list).
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <vdp1/corners.h>

#include "draw_list_work.h"
#include "draw_list_work_bus.h"
#include "draw_list_work_slave.h"

// GCC may move an ordinary write past a volatile one (#391): not past this.
#if defined(__GNUC__)
#define _WRITTEN()	__asm__ volatile ("" : : : "memory")
#else
#define _WRITTEN()
#endif

// A 16.16 z's whole units.
#define _FIXED_SHIFT	16

// No entry: an order's end. An entry's number can be below 0 or past the half's last one (draw_list_work_t).
#define _ENTRY_NONE	INT16_MIN

// The key sorted a byte at a time.
#define _SORT_BUCKETS	256
#define _SORT_BITS	8

// draw_list_work_words_write kept as one function: the send calls it for the head, the clear and END, and inlined at
// each call its loop was three copies of code to bring into the cache; one copy took 16 cycles off the send on the
// native (#624, sgl_list_cost.py: 1158 to 1142). Only a hint to GCC and Clang; another compiler builds it as it is.
#if defined(__GNUC__)
#define _ONE_COPY	__attribute__((noinline))
#else
#define _ONE_COPY
#endif

// The two tables of a window after the first (ST-013-R3 §7.2, p. 112; §7.3, p. 116): CMDCTRL's command select
// bits 1000B and 1010B, its end bit and jump mode 0 (next), CMDLINK 0, the coordinates where the fields are, and
// every word the VDP1 doesn't read of them 0.
#define _CTRL_USER_CLIP	0x0008
#define _CTRL_LOCAL	0x000A
#define _WORD_CTRL	0
#define _WORD_XA	6
#define _WORD_YA	7
#define _WORD_XB	8
#define _WORD_YB	9
#define _WORD_XC	10
#define _WORD_YC	11
#define _TABLE_CLIP	DRAW_LIST_WORK_WINDOW_TABLE_CLIP
#define _TABLE_LOCAL	DRAW_LIST_WORK_WINDOW_TABLE_LOCAL
// The slots _work.window_tables has a bit for: a later slot past them gives its tables to no program write.
#define _WINDOW_TABLES_BITS	32U

// A longword's upper word.
#define _LONG_UPPER_SHIFT	16

static struct {
	const draw_list_work_t *work;
	const int32_t *distance;
	uint32_t shift;
	int32_t near_distance;		// the distance near comes from
	int32_t near;
	uint32_t half;			// the one this frame builds in
	uintptr_t half_base;		// its first byte
	// From draw_list_work_t's sizes at each frame's first call: the SH-2 has no divide instruction (its DIVU unit or
	// libgcc's loop take tens of cycles), and these were divided at every entry reached (#579, sgl_list_cost.py's
	// close of 256 sprites and a cube: 257206 cycles, 87430 read once a frame).
	uint32_t half_bytes;		// a half's bytes
	int32_t entry_last;		// the number of a half's last entry
	uint32_t transfer_limit;	// the SCU's table's transfers
	bool open;			// a call of this frame was made
	uint32_t commands;		// the frame's: taken, reserved and drawn
	uint32_t points;		// the frame's, reserved
	uint32_t records;		// the frame's, reserved
	uint32_t refused;		// the frame's refusals
	uint32_t taken;			// draw_list_work_take's
	uint32_t placed;		// of those, the ones in their orders
	uint32_t place_slot;		// the window the next one placed is in
	uint32_t from_last;		// entries given from the half's last one down (from its first up: the shared part)
	uint32_t slot;			// the window open now
	uint32_t slots_open;		// the frame's windows
	// What the last close made, for draw_list_work_send.
	uint32_t transfers;
	uint32_t first_table;
	const draw_list_words_t *head;
	uint16_t head_count;
	draw_list_words_t clear;	// the command over the screen the last close made
	bool clears;			// the last close made it
	uint32_t window_tables;		// the slots whose two tables the last close built, a bit each
} _work;

// The buckets' first entries, cleared two at a time through pairs.
static union {
	int16_t numbers[_SORT_BUCKETS];
	uint32_t pairs[_SORT_BUCKETS / 2];
} _sort_heads;
static int16_t *_sort_tails[_SORT_BUCKETS];

static const int32_t _distance_none = 0;

// The sizes this frame's entries and transfers are reached with: a half's bytes, the work area's over its halves
// (draw_list_work_t), the number of its last entry, the one that starts in it last, and the transfers the SCU's
// table holds.
static void
_sizes_read(void)
{
	const draw_list_work_t * const work = _work.work;

	_work.half_bytes = work->entries_bytes / work->halves;
	_work.half_base = (uintptr_t)work->entries + (uintptr_t)_work.half * _work.half_bytes;
	_work.entry_last = (int32_t)(_work.half_bytes / work->entry_bytes) - 1;
	_work.transfer_limit = work->transfers_bytes / (uint32_t)sizeof(draw_list_transfer_t);
}

// An entry of this frame's half by its number: the address, which can be outside the half (draw_list_work_t).
static uint16_t *
_entry(int32_t number)
{
	return (uint16_t *)(_work.half_base + (uintptr_t)((intptr_t)number * _work.work->entry_bytes));
}

static int16_t *
_entry_link(int32_t number)
{
	return (int16_t *)&_entry(number)[DRAW_LIST_WORK_LINK_WORD];
}

// The number of the half's last entry: the one that starts in it last.
static int32_t
_entry_last(void)
{
	return _work.entry_last;
}

// A command in its entry with its key: the table's words are what the entry held, never cleared.
static uint16_t *
_entry_take(int32_t number, uint16_t key)
{
	uint16_t * const command = _entry(number);

	command[DRAW_LIST_WORK_KEY_WORD] = key;

	return command;
}

// An entry at the end of a window's order.
static void
_order_add(uint32_t slot, int32_t number)
{
	draw_list_work_slot_t * const s = &_work.work->slots[slot];

	*_entry_link(number) = _ENTRY_NONE;
	if (s->first == _ENTRY_NONE) {
		s->first = (int16_t)number;
	} else {
		*_entry_link(s->last) = (int16_t)number;
	}
	s->last = (int16_t)number;
}

// A record's commands in a row at the end of its window's order: linked one to the next, the last one to none.
static void
_order_append(const draw_list_work_record_t *record)
{
	draw_list_work_slot_t * const s = &_work.work->slots[record->slot];

	if (s->first == _ENTRY_NONE) {
		s->first = record->first;
	} else {
		*_entry_link(s->last) = record->first;
	}
	// Its CPU numbered it as one with another after it.
	*_entry_link(record->last) = _ENTRY_NONE;
	s->last = record->last;
}

static void
_slot_clear(draw_list_work_slot_t *slot, uint32_t taken)
{
	slot->taken = taken;
	slot->commands = 0;
	slot->first = _ENTRY_NONE;
	slot->last = _ENTRY_NONE;
}

// The first call of a frame. The list before is in the other half, sent or not by now: nothing waits for it.
static void
_open(void)
{
	if (_work.open) {
		return;
	}
	_work.open = true;
	_sizes_read();
	_work.commands = 0;
	_work.points = 0;
	_work.records = 0;
	_work.refused = 0;
	_work.taken = 0;
	_work.placed = 0;
	_work.place_slot = 0;
	_work.from_last = 0;
	_draw_list_work_shared.from_first = 0;
	_work.slot = 0;
	_work.slots_open = 1;
	_slot_clear(&_work.work->slots[0], 0);
}

// No record of the frame ready yet.
static void
_records_restart(void)
{
	_draw_list_work_shared.ready = 0;
	_draw_list_work_shared.next = 0;
	_draw_list_work_shared.part = 0;
	_draw_list_work_shared.given = 0;
	_draw_list_work_shared.drawn = 0;
	_draw_list_work_shared.turn = 0;
}

void
draw_list_work_init(const draw_list_work_t *work)
{
	_work.work = work;
	_work.distance = &_distance_none;
	_work.shift = 0;
	_work.near = 0;
	_work.near_distance = 0;
	_work.half = 0;
	_work.open = false;
	_work.transfers = 0;
	_work.first_table = DRAW_LIST_WORK_HEAD_TABLE;
	_work.head = NULL;
	_work.head_count = 0;
	_work.clears = false;
	_records_restart();
	_draw_list_work_shared.stamp = 0;
	_draw_list_work_shared.from_first = 0;
	_draw_list_work_shared.asked = false;
	_draw_list_work_shared.slave_in = false;
	_draw_list_work_shared.slave_drew = false;
	_draw_list_work_shared.run_part = 0;
	_draw_list_work_shared.run_parts = 0;
	_draw_list_work_shared.run_asked = false;
	work->slots[0].window.far = DRAW_LIST_WORK_FAR_NONE;
	_slot_clear(&work->slots[0], 0);
}

bool
draw_list_work_near_set(const int32_t *distance, uint32_t shift)
{
	if ((shift < _work.work->shift_min) || (shift > _work.work->shift_max) || (shift > DRAW_LIST_WORK_SHIFT_MAX)) {
		return false;
	}
	_work.distance = distance;
	_work.shift = shift;
	// 0 by any shift is 0: the near limit is worked out again unless the distance is that.
	_work.near_distance = 0;
	_work.near = 0;

	return true;
}

bool
draw_list_work_near_shift_set(uint32_t shift)
{
	return draw_list_work_near_set(_work.distance, shift);
}

int32_t
draw_list_work_near_get(void)
{
	const int32_t distance = *_work.distance;

	// Every command taken asks for it, and a shift by a count read at run time is libgcc's loop (#929).
	if (distance != _work.near_distance) {
		_work.near_distance = distance;
		_work.near = distance >> _work.shift;
	}

	return _work.near;
}

int64_t
draw_list_work_far_get(uint32_t slot, int32_t near)
{
	const int32_t far = _work.work->slots[slot].window.far;

	return (far == DRAW_LIST_WORK_FAR_NONE) ? INT32_MAX : (near + ((int64_t)far << _FIXED_SHIFT));
}

uint32_t
draw_list_work_window_get(void)
{
	_open();

	return _work.slot;
}

bool
draw_list_work_window_open(const draw_list_work_window_t *window)
{
	_open();

	if ((_work.slot > 0) && (_work.work->window_later == DRAW_LIST_WORK_WINDOW_LATER_REFUSES)) {
		return false;
	}

	draw_list_work_slot_t *slot = &_work.work->slots[_work.slot];

	if (slot->commands > 0) {
		if (_work.slots_open == _work.work->slot_count) {
			return false;
		}
		_work.slot = _work.slots_open++;
		slot = &_work.work->slots[_work.slot];
		_slot_clear(slot, _work.taken);
	}
	slot->window = *window;

	return true;
}

// Whether count more commands fit the frame's limit.
static bool
_room(uint32_t count)
{
	return count <= (_work.work->command_limit - _work.commands);
}

uint16_t *
draw_list_work_take(int32_t z)
{
	_open();

	const int32_t near = draw_list_work_near_get();

	// After a command drawn from the last end, the next entry there isn't the taken ones' next (draw_list_work_place).
	if ((z <= near) || (z > draw_list_work_far_get(_work.slot, near)) || (_work.from_last != _work.taken)) {
		return NULL;
	}
	if (!_room(1)) {
		_work.refused++;
		return NULL;
	}
	_work.commands++;
	_work.work->slots[_work.slot].commands++;

	_work.taken++;

	return _entry_take(_entry_last() - (int32_t)_work.from_last++, (uint16_t)((uint32_t)(z - near) >> _FIXED_SHIFT));
}

// A record of the frame by its number.
static draw_list_work_record_t *
_record(uint32_t number)
{
	return (draw_list_work_record_t *)((uintptr_t)_work.work->records + (uintptr_t)number * _work.work->record_bytes);
}

void *
draw_list_work_reserve(uint32_t commands, uint32_t points)
{
	_open();

	const draw_list_work_t * const work = _work.work;
	const uint32_t records = (work->record_bytes == 0) ? 0 : (work->records_bytes / work->record_bytes);

	if (!_room(commands) || !(points <= (work->point_limit - _work.points)) || !(_work.records < records)) {
		_work.refused++;
		return NULL;
	}

	draw_list_work_record_t * const record = _record(_work.records++);

	record->taken = (uint16_t)_work.taken;
	record->commands = (uint16_t)commands;
	record->points = (uint16_t)_work.points;
	record->first = _ENTRY_NONE;
	record->last = _ENTRY_NONE;
	record->slot = (uint8_t)_work.slot;
	record->ready = false;
	record->alone = false;
	_work.commands += commands;
	_work.points += points;
	work->slots[_work.slot].commands += commands;

	return record;
}

// The records that may be drawn and aren't, by this CPU and, when it is here too, the other one: the records' parts are
// given to the two in order (draw_list_work_part_next), so a CPU goes on to the next record while the other one is still
// in the one before.
static void
_records_draw(bool slave)
{
	uint32_t seen = _draw_list_work_shared.stamp - 1;

	while (true) {
		const uint32_t stamp = _draw_list_work_shared.stamp;

		// Every record before ready, and what the program draws it from, was in memory before stamp was written.
		if (slave && (stamp != seen)) {
			_draw_list_work_slave_cache_purge();
			seen = stamp;
		}

		const uint32_t number = _draw_list_work_shared.next;

		if (number >= _draw_list_work_shared.ready) {
			break;
		}

		draw_list_work_record_t * const record = _record(number);

		if (!record->ready || (record->commands == 0)) {
			_draw_list_work_slave_lock();
			if (_draw_list_work_shared.next == number) {
				_draw_list_work_shared.next = number + 1;
			}
			_draw_list_work_slave_unlock();
			continue;
		}
		if (slave) {
			_draw_list_work_shared.slave_drew = true;
		}
		// Until the parts before are drawn, or the other CPU has begun it, having seen that they are.
		while (record->alone && (_draw_list_work_shared.drawn != _draw_list_work_shared.given) &&
		    (_draw_list_work_shared.next == number) && (_draw_list_work_shared.part == 0)) {
			_draw_list_work_slave_wait();
		}
		_work.work->record_draw(record);
	}
}

// The slave's job. A job can start after the close of the frame that asked for it, with nothing to draw.
static void
_records_slave(void *arg)
{
	(void)arg;
	_draw_list_work_shared.slave_in = true;
	_draw_list_work_shared.asked = false;
	_records_draw(true);
	_draw_list_work_shared.slave_in = false;
}

void
draw_list_work_records_finish(void)
{
	_records_draw(false);
	// Out of _records_draw, so that the next frame's records don't start under a slave that still counts this one's.
	while (_draw_list_work_shared.slave_in) {
		_draw_list_work_slave_wait();
	}
}

void
draw_list_work_record_ready(void *record)
{
	((draw_list_work_record_t *)record)->ready = true;
	_WRITTEN();
	_draw_list_work_shared.stamp++;
	_draw_list_work_shared.ready = _work.records;
	// One job waiting is enough: it sees every record that is ready when it starts.
	if (!_draw_list_work_shared.asked) {
		_draw_list_work_shared.asked = true;
		if (!_draw_list_work_slave_run(_records_slave)) {
			_draw_list_work_shared.asked = false;
		}
	}
}

bool
draw_list_work_part_next(const void *record, uint32_t parts, draw_list_work_part_t *part)
{
	const bool drew = (part->number != DRAW_LIST_WORK_PART_NONE);
	bool some;

	// What the part before wrote is in memory before it is drawn.
	_WRITTEN();
	_draw_list_work_slave_lock();
	if (drew) {
		_draw_list_work_shared.drawn++;
	}

	const uint32_t next = _draw_list_work_shared.next;

	some = (_record(next) == record);
	if (some) {
		const uint32_t number = _draw_list_work_shared.part;
		const uint32_t place = _draw_list_work_shared.given;
		const bool last = ((number + 1) == parts);

		*part = (draw_list_work_part_t){ .number = number, .place = place, .last = last };
		_draw_list_work_shared.given = place + 1;
		_draw_list_work_shared.part = last ? 0 : (number + 1);
		if (last) {
			_draw_list_work_shared.next = next + 1;
		}
	}
	_draw_list_work_slave_unlock();

	return some;
}

int32_t
draw_list_work_part_row(void *record, const draw_list_work_part_t *part, uint32_t commands)
{
	while (_draw_list_work_shared.turn != part->place) {
		_draw_list_work_slave_wait();
	}

	const uint32_t first = _draw_list_work_shared.from_first;
	const uint32_t end = first + commands;

	if (part->number == 0) {
		_draw_list_work_shared.record_first = first;
	}
	if (part->last) {
		const uint32_t record_first = _draw_list_work_shared.record_first;

		if (record_first != end) {
			((draw_list_work_record_t *)record)->first = (int16_t)record_first;
			((draw_list_work_record_t *)record)->last = (int16_t)(end - 1);
		}
	}
	_draw_list_work_shared.from_first = end;
	_WRITTEN();
	_draw_list_work_shared.turn = part->place + 1;

	return (int32_t)first;
}

uint16_t *
draw_list_work_entry(int32_t number)
{
	return _entry(number);
}

// This CPU's share of the parts draw_list_work_parts_run is running: how many it ran.
static uint32_t
_parts_share(void)
{
	uint32_t ran = 0;

	while (true) {
		_draw_list_work_slave_lock();

		const uint32_t part = _draw_list_work_shared.run_part;
		const bool some = (part < _draw_list_work_shared.run_parts);

		if (some) {
			_draw_list_work_shared.run_part = part + 1;
		}
		_draw_list_work_slave_unlock();
		if (!some) {
			return ran;
		}

		_draw_list_work_shared.run(_draw_list_work_shared.run_arg, part);
		ran++;
		_WRITTEN();
		_draw_list_work_slave_lock();
		_draw_list_work_shared.run_done++;
		_draw_list_work_slave_unlock();
	}
}

// The slave's job for them. It can start after they are all run, with nothing to do.
static void
_parts_slave(void *arg)
{
	(void)arg;
	_draw_list_work_shared.run_asked = false;
	_draw_list_work_slave_cache_purge();
	(void)_parts_share();
}

void
draw_list_work_parts_run(void (*run)(void *arg, uint32_t part), void *arg, uint32_t parts)
{
	// With one part, or with the slave drawing records already, this CPU alone is as fast.
	if ((parts < 2) || _draw_list_work_shared.slave_in || _draw_list_work_shared.asked) {
		for (uint32_t part = 0; part < parts; part++) {
			run(arg, part);
		}
		return;
	}

	_draw_list_work_shared.run = run;
	_draw_list_work_shared.run_arg = arg;
	_draw_list_work_shared.run_done = 0;
	_draw_list_work_shared.run_part = 0;
	_WRITTEN();
	_draw_list_work_shared.run_parts = parts;
	if (!_draw_list_work_shared.run_asked) {
		_draw_list_work_shared.run_asked = true;
		if (!_draw_list_work_slave_run(_parts_slave)) {
			_draw_list_work_shared.run_asked = false;
		}
	}

	const uint32_t ran = _parts_share();

	while (_draw_list_work_shared.run_done != parts) {
		_draw_list_work_slave_wait();
	}
	_draw_list_work_shared.run_parts = 0;
	if (ran != parts) {
		_draw_list_work_slave_cache_purge();
	}
}

uint32_t
draw_list_work_refused_get(void)
{
	return _work.refused;
}

uint32_t
draw_list_work_taken_get(void)
{
	return _work.taken;
}

void
draw_list_work_place(uint32_t taken)
{
	const draw_list_work_slot_t * const slots = _work.work->slots;

	// The k-th taken is the k-th entry from the half's last: draw_list_work_take gives them before the close's.
	for (; _work.placed < taken; _work.placed++) {
		while (((_work.place_slot + 1) < _work.slots_open) && (_work.placed >= slots[_work.place_slot + 1].taken)) {
			_work.place_slot++;
		}
		_order_add(_work.place_slot, _entry_last() - (int32_t)_work.placed);
	}
}

uint16_t *
draw_list_work_drawn(draw_list_work_end_t end, uint32_t slot, uint16_t key)
{
	int32_t number;

	if (end == DRAW_LIST_WORK_FROM_LAST) {
		number = _entry_last() - (int32_t)_work.from_last++;
	} else {
		number = (int32_t)_draw_list_work_shared.from_first;
		_draw_list_work_shared.from_first = (uint32_t)number + 1;
	}

	uint16_t * const command = _entry_take(number, key);

	_order_add(slot, number);

	return command;
}

// _ENTRY_NONE twice in a longword.
#define _PAIR_NONE	(((uint32_t)(uint16_t)_ENTRY_NONE << _LONG_UPPER_SHIFT) | (uint16_t)_ENTRY_NONE)

// One of _sort's passes, over the order from entry number first on: by the keys' lower bits (pass 0) or their upper ones.
// Expanded in each, so that the shift is a constant: by a count read at run time it was libgcc's __lshrsi3 for every
// entry of every pass, as #624's (#929). differ gets, in the first pass, the bits that aren't the same in every key.
static inline int16_t __attribute__((always_inline))
_sort_pass(int16_t first, uint32_t pass, uint32_t *differ)
{
	const uintptr_t base = _work.half_base;
	const int32_t entry_bytes = (int32_t)_work.work->entry_bytes;
	uint32_t some = 0;
	uint32_t all = UINT32_MAX;

	for (uint32_t k = 0; k < (_SORT_BUCKETS / 2); k++) {
		_sort_heads.pairs[k] = _PAIR_NONE;
	}
	for (int32_t number = first; number != _ENTRY_NONE;) {
		int16_t * const words = (int16_t *)(base + (uintptr_t)(number * entry_bytes) + (DRAW_LIST_WORK_KEY_WORD * sizeof(*words)));
		int16_t * const link = &words[DRAW_LIST_WORK_LINK_WORD - DRAW_LIST_WORK_KEY_WORD];
		const uint32_t key = (uint16_t)*words;
		const int32_t next = *link;
		const uint32_t bucket = (pass == 0) ? (key & (_SORT_BUCKETS - 1)) : (key >> _SORT_BITS);

		if (pass == 0) {
			some |= key;
			all &= key;
		}
		// Its own link is written when another one follows it: each write is one on the bus.
		if (_sort_heads.numbers[bucket] == _ENTRY_NONE) {
			_sort_heads.numbers[bucket] = (int16_t)number;
		} else {
			*_sort_tails[bucket] = (int16_t)number;
		}
		_sort_tails[bucket] = link;
		number = next;
	}

	int16_t *last = &first;

	for (uint32_t k = _SORT_BUCKETS; k > 0; k--) {
		const int16_t head = _sort_heads.numbers[k - 1];

		if (head != _ENTRY_NONE) {
			*last = head;
			last = _sort_tails[k - 1];
		}
	}
	*last = _ENTRY_NONE;
	*differ = some ^ all;

	return first;
}

// A window's order from the greatest key to the least, equal keys in the order they were linked.
static int16_t
_sort(uint32_t slot)
{
	int16_t first = _work.work->slots[slot].first;
	uint32_t differ;

	// None or one is in order (#929).
	if ((first == _ENTRY_NONE) || (first == _work.work->slots[slot].last)) {
		return first;
	}

	first = _sort_pass(first, 0, &differ);
	// The same upper bits in every key, as a flat game's near depths have: the second pass would link them all again in
	// the order they are in (#929).
	if ((differ >> _SORT_BITS) != 0) {
		first = _sort_pass(first, 1, &differ);
	}

	return first;
}

// The bytes of a command a transfer carries.
static uint32_t
_transfer_bytes(void)
{
	return _work.work->sent_words * (uint32_t)sizeof(uint16_t);
}

// Whether the SCU's table holds one more transfer after count.
static bool
_transfer_room(uint32_t count)
{
	return count < _work.transfer_limit;
}

static void
_transfer_add(const uint16_t *table)
{
	const uint32_t count = _work.transfers;

	if (!_transfer_room(count)) {
		return;
	}

	_work.work->transfers[count] = (draw_list_transfer_t){
		.bytes = _transfer_bytes(),
		.destination = DRAW_LIST_WORK_VDP1_VRAM + (_work.first_table + count) * DRAW_LIST_WORK_TABLE_BYTES,
		.source = _draw_list_work_bus_address(table)
	};
	_work.transfers = count + 1;
}

// _transfer_add for a window's order from entry number on: what every transfer shares is read once, since a write into
// the transfers made the compiler read it again for each command (#929).
static void
_transfers_add(int16_t number)
{
	const draw_list_work_t * const work = _work.work;
	const uint32_t bytes = _transfer_bytes();
	const uintptr_t base = _work.half_base;
	const int32_t entry_bytes = (int32_t)work->entry_bytes;
	const uint32_t limit = _work.transfer_limit;
	uint32_t count = _work.transfers;
	uint32_t destination = DRAW_LIST_WORK_VDP1_VRAM + (_work.first_table + count) * DRAW_LIST_WORK_TABLE_BYTES;
	draw_list_transfer_t *transfer = &work->transfers[count];

	for (; (number != _ENTRY_NONE) && (count < limit); count++, transfer++) {
		const uint16_t * const table = (const uint16_t *)(base + (uintptr_t)((intptr_t)number * entry_bytes));

		transfer->bytes = bytes;
		transfer->destination = destination;
		transfer->source = _draw_list_work_bus_address(table);
		destination += DRAW_LIST_WORK_TABLE_BYTES;
		number = (int16_t)table[DRAW_LIST_WORK_LINK_WORD];
	}
	_work.transfers = count;
}

// A window after the first: its two tables, built now, while no transfer reads them (draw_list_work_slot_t).
static void
_window_tables_add(draw_list_work_slot_t *slot)
{
	uint16_t * const clip = slot->tables[_TABLE_CLIP];
	uint16_t * const local = slot->tables[_TABLE_LOCAL];

	for (uint32_t k = 0; k < DRAW_LIST_WORK_TABLE_WORDS; k++) {
		clip[k] = 0;
		local[k] = 0;
	}
	clip[_WORD_CTRL] = _CTRL_USER_CLIP;
	clip[_WORD_XA] = (uint16_t)slot->window.clip_left;
	clip[_WORD_YA] = (uint16_t)slot->window.clip_top;
	clip[_WORD_XC] = (uint16_t)slot->window.clip_right;
	clip[_WORD_YC] = (uint16_t)slot->window.clip_bottom;
	local[_WORD_CTRL] = _CTRL_LOCAL;
	local[_WORD_XA] = (uint16_t)slot->window.local_x;
	local[_WORD_YA] = (uint16_t)slot->window.local_y;

	_transfer_add(clip);
	_transfer_add(local);
}

// Whether this frame's list has the command over the screen: DRAW_LIST_WORK_CLEAR_EACH_FRAME, in a mode not skipped.
static bool
_clears(void)
{
	const draw_list_work_t * const work = _work.work;

	if (work->clear != DRAW_LIST_WORK_CLEAR_EACH_FRAME) {
		return false;
	}
	for (uint32_t k = 0; k < work->clear_skip_count; k++) {
		if (work->clear_skip_modes[k] == work->mode) {
			return false;
		}
	}

	return true;
}

void
draw_list_work_close(const draw_list_words_t *head, uint16_t head_count)
{
	const draw_list_work_t * const work = _work.work;

	// The records, in the order they were reserved, after the commands taken before each; while the list before may
	// still be going out (they write this frame's half).
	if (_work.open) {
		// The ones the slave draws first: the rest take their entries after them. What it wrote isn't in this CPU's
		// cache, which may hold those lines from before: its entries, in the half of two frames ago, and its records.
		draw_list_work_records_finish();
		_records_restart();
		if (_draw_list_work_shared.slave_drew) {
			_draw_list_work_shared.slave_drew = false;
			_draw_list_work_slave_cache_purge();
		}
		for (uint32_t k = 0; k < _work.records; k++) {
			draw_list_work_record_t * const record = _record(k);

			draw_list_work_place(record->taken);
			if (!record->ready && (record->commands > 0)) {
				work->record_draw(record);
			}
			if (record->first != _ENTRY_NONE) {
				_order_append(record);
			}
		}
	}

	// The SCU's table is the list before's until its transfer ends.
	_draw_list_work_bus_wait(work->dma_level);

	_work.transfers = 0;
	_work.head = head;
	_work.head_count = head_count;
	_work.clears = _clears();
	_work.first_table = DRAW_LIST_WORK_HEAD_TABLE + head_count + (_work.clears ? 1 : 0);
	if (_work.clears) {
		const draw_list_work_window_t * const first = &work->slots[0].window;

		_work.clear = *work->clear_words;
		draw_list_words_screen_cover_set(&_work.clear, first->local_x, first->local_y, work->clear_width,
		    work->clear_height);
	}
	if (_work.open) {
		draw_list_work_place(_work.taken);
		_work.window_tables = 0;
		for (uint32_t slot = 0; slot < _work.slots_open; slot++) {
			int16_t number = _sort(slot);

			// The first window's tables are the head's; a later one without commands has none.
			if ((slot > 0) && (number != _ENTRY_NONE)) {
				_window_tables_add(&work->slots[slot]);
				if (slot < _WINDOW_TABLES_BITS) {
					_work.window_tables |= UINT32_C(1) << slot;
				}
			}
			_transfers_add(number);
		}
	}

	_work.open = false;
	// The next frame builds in the next half.
	if (++_work.half >= work->halves) {
		_work.half = 0;
	}
}

_ONE_COPY void
draw_list_work_words_write(uint32_t table, const draw_list_words_t *words)
{
	uint32_t address = DRAW_LIST_WORK_VDP1_VRAM + table * DRAW_LIST_WORK_TABLE_BYTES;
	const uint16_t *word = words->words;

	// The mask moves a bit a word, and the loop ends after its last word. The SH-2 shifts by a count only of 1, 2, 8
	// or 16 (SH7604 Hardware Manual, Table 2.15, p. 38): mask & (1 << w) was libgcc's __lshrsi3 called for each
	// of the 16 words, and the frame's send went from 910 cycles to 2198 on the native (#624, sgl_list_cost.py).
	for (uint32_t mask = words->mask; mask != 0; mask >>= 1, word++, address += (uint32_t)sizeof(uint16_t)) {
		if ((mask & 1U) != 0) {
			_draw_list_work_bus_write16(address, *word);
		}
	}
}

void
draw_list_work_send(void)
{
	// 1445 cycles on the native for libsgl's list of 32 sprites and a cube (sgl_list_cost.py, 24-12-2026), 193 of them
	// the transfer started with interrupts masked (#838). Already cut, not to be looked at again: libgcc's shift for
	// each word's mask bit and the DMA level chosen at each send (draw_list_work_words_write,
	// _draw_list_work_bus_send, #624). Measured and not taken (#680, against this file linked the same way, 1462): the
	// words' loop in assembly 1429, the head and END as constants of the program 1246, and both through the SCU's
	// table 886 with 648 more in the close and six transfers fewer for the frame's commands.
	for (uint32_t k = 0; k < _work.head_count; k++) {
		draw_list_work_words_write(DRAW_LIST_WORK_HEAD_TABLE + k, &_work.head[k]);
	}
	if (_work.clears) {
		draw_list_work_words_write(DRAW_LIST_WORK_HEAD_TABLE + _work.head_count, &_work.clear);
	}
	draw_list_work_words_write(_work.first_table + _work.transfers, _work.work->end);
	if (_work.transfers > 0) {
		_draw_list_work_bus_send(_work.work->transfers, _work.transfers, _work.work->dma_level);
	}
}

uint16_t *
draw_list_work_window_tables_get(uint32_t slot, uint32_t table)
{
	if ((slot == 0) || (slot >= _work.work->slot_count) || (slot >= _WINDOW_TABLES_BITS) || (table > _TABLE_LOCAL) ||
	    ((_work.window_tables & (UINT32_C(1) << slot)) == 0)) {
		return NULL;
	}

	return _work.work->slots[slot].tables[table];
}

void
draw_list_words_long_set(draw_list_words_t *words, uint32_t word, uint32_t value)
{
	words->words[word] = (uint16_t)(value >> _LONG_UPPER_SHIFT);
	words->words[word + 1] = (uint16_t)value;
	words->mask |= (uint16_t)(DRAW_LIST_WORD_BIT(word) | DRAW_LIST_WORD_BIT(word + 1));
}

void
draw_list_work_window_screen(draw_list_work_window_t *window, uint16_t width, uint16_t height)
{
	*window = (draw_list_work_window_t){
		.clip_left = 0,
		.clip_top = 0,
		.clip_right = (int16_t)(width - 1),
		.clip_bottom = (int16_t)(height - 1),
		.local_x = (int16_t)(width / 2),
		.local_y = (int16_t)(height / 2),
		.far = DRAW_LIST_WORK_FAR_NONE
	};
}

void
draw_list_words_screen_cover_set(draw_list_words_t *words, int16_t local_x, int16_t local_y, uint16_t width,
    uint16_t height)
{
	words->words[_WORD_XA] = (uint16_t)-local_x;
	words->words[_WORD_YA] = (uint16_t)-local_y;
	words->words[_WORD_XB] = (uint16_t)(width - 1);
	words->words[_WORD_YB] = (uint16_t)(height - 1);
	words->mask |= (uint16_t)(DRAW_LIST_WORD_BIT(_WORD_XA) | DRAW_LIST_WORD_BIT(_WORD_YA) | DRAW_LIST_WORD_BIT(_WORD_XB) |
	    DRAW_LIST_WORD_BIT(_WORD_YB));
}

bool
draw_list_work_corners_start(uint16_t *command, uint32_t slot)
{
	if (_work.work->corners == DRAW_LIST_WORK_CORNERS_AS_GIVEN) {
		return true;
	}

	const draw_list_work_window_t * const window = &_work.work->slots[slot].window;
	const int32_t left = window->clip_left - window->local_x;
	const int32_t right = window->clip_right - window->local_x;
	const int32_t top = window->clip_top - window->local_y;
	const int32_t bottom = window->clip_bottom - window->local_y;

	for (uint32_t k = VDP1_CORNERS_A; k < VDP1_CORNERS_COUNT; k++) {
		if (vdp1_corners_inside(vdp1_corners_x(command, k), vdp1_corners_y(command, k), left, top, right, bottom)) {
			vdp1_corners_start_at(command, k);
			return true;
		}
	}

	return false;
}
