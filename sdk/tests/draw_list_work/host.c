/**
 *    Name:         host.c
 *    Description:  liblayer2d's draw_list_work on the PC (#579): reads draw_list_work.py's operations from its
 *                  input, one a line, calls draw_list_work.h for each, and prints what each gave, every word written
 *                  to VDP1 VRAM and every transfer of the SCU's table with its words. It is also the bus
 *                  (draw_list_work_bus.h), in draw_list_work_bus.c's place, and the slave SH-2 (draw_list_work_slave.h): its
 *                  job runs in the call that posts it, or none is taken.
 *    Version:      0.2.0
 *    Created:      08-12-2026
 *    Modified:     25-12-2026 (0.2.0: records drawn before the close, in parts, and the slave's job, #1043, #1044)
 *                  08-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The work area is MEMORY_WORDS words filled with a pattern draw_list_work.py knows (MEMORY_PATTERN), its
 *    entries from MEMORY_LEAD bytes in, so entries below a half's first one are inside it.
 *
 *    The operations (numbers in decimal):
 *        init A H E S T L P N M X R W C K W H M S	entries_bytes, halves, entry_bytes, sent_words, transfers_bytes,
 *				command_limit, point_limit, slot_count, shift_min, shift_max, R records, window_later W,
 *				corners C, clear K over W by H in mode M, mode S skipped (-1: none)
 *        near D S		draw_list_work_near_set(&distance D, S)
 *        shift S		draw_list_work_near_shift_set(S)
 *        distance D		the distance changed, as a program's perspective does
 *        win L T R B X Y F	draw_list_work_window_open
 *        take Z M W0..W15	draw_list_work_take(Z), and the words of mask M written
 *        reserve N P E K M	draw_list_work_reserve(N, P), its record: at the close, its N commands drawn from end E
 *				(2: none, the run draws them) in the window open now, key K, mask M of words
 *				0D000H + 10H n + w, n counting the run's commands drawn so
 *        ready N P K M A	draw_list_work_reserve(N, P) and draw_list_work_record_ready, alone A: its N commands
 *				drawn in parts of PART_COMMANDS, the k-th's key K + k, with reserve's words
 *        slave S		S 1: the slave takes the jobs from now on; 0: it takes none
 *        finish		draw_list_work_records_finish
 *        run N			draw_list_work_parts_run with N parts
 *        refused		draw_list_work_refused_get
 *        start S		draw_list_work_corners_start of the last command taken, in window S
 *        place N		draw_list_work_place(N)
 *        drawn E S K M W0..W15	draw_list_work_drawn(E, S, K), and the words of mask M written
 *        far S N		draw_list_work_far_get(S, N)
 *        close C M0..		draw_list_work_close with C head tables, each word (k + 1) * 1000H + w, of mask Mk
 *        send			draw_list_work_send
 *        words T M		draw_list_work_words_write(T, words 0C00H + w, mask M)
 *        long W V M		draw_list_words_long_set on words 0C00H + w of mask M: the words and the mask
 *        screen W H		draw_list_work_window_screen: the window
 *        cover X Y W H M	draw_list_words_screen_cover_set on words 0C00H + w of mask M: the words and the mask
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "draw_list_work.h"
#include "draw_list_work_bus.h"
#include "draw_list_work_slave.h"

#define MEMORY_WORDS	8192
#define MEMORY_LEAD	4096
#define MEMORY_PATTERN	0x9E37U
#define MEMORY_START	0x1234U
#define SLOTS_MAX	4
#define TRANSFERS_MAX	64
#define HEAD_MAX	4
#define HEAD_STEP	0x1000U
#define WORDS_BASE	0x0C00U
#define END_BASE	0xE000U
#define END_MASK	0x7FFFU
#define LINE_MAX	512

static uint16_t _memory[MEMORY_WORDS];
static draw_list_transfer_t _transfers[TRANSFERS_MAX];
static draw_list_work_slot_t _slots[SLOTS_MAX];

#define RECORDS_MAX	8
#define RECORD_NONE	2
#define RECORD_READY	3
#define PART_COMMANDS	3
#define RECORD_BASE	0xD000U
#define RECORD_STEP	0x10U

// A record: draw_list's part, then the run's.
typedef struct {
	draw_list_work_record_t record;
	uint32_t slot;
	uint16_t end;
	uint16_t key;
	uint16_t mask;
} host_record_t;

static host_record_t _records[RECORDS_MAX];
static uint32_t _record_drawn;
static uint16_t *_last_taken;

// The command over the screen: words 0E00H + w, the first 15.
#define CLEAR_BASE	0x0E00U
#define CLEAR_MASK	0x7FFFU

static draw_list_words_t _clear_words;
static uint16_t _clear_skip;
static draw_list_words_t _head[HEAD_MAX];
static draw_list_words_t _end;
static draw_list_work_t _work;
static int32_t _distance;

// The PC's addresses are wider than a transfer's source: a table's source is its place in a ring of the tables last
// sent, as many as a test's frames send at most.
#define _HOST_SOURCES	65536U

static const uint16_t *_host_sources[_HOST_SOURCES];
static uint32_t _host_source_next;

uint32_t
_draw_list_work_bus_address(const uint16_t *table)
{
	const uint32_t source = _host_source_next;

	_host_sources[source] = table;
	_host_source_next = (source + 1) % _HOST_SOURCES;

	return source;
}

/* Where a pointer is: "m" and its word in _memory, or "s" with its slot and table. */
static void
_where(const void *pointer)
{
	const uintptr_t p = (uintptr_t)pointer;
	const uintptr_t memory = (uintptr_t)_memory;
	const uintptr_t slots = (uintptr_t)_slots;

	if ((p >= memory) && (p < (memory + sizeof(_memory)))) {
		printf("m %ld", (long)((p - memory) / sizeof(uint16_t)));
		return;
	}
	for (uint32_t s = 0; s < SLOTS_MAX; s++) {
		for (uint32_t t = 0; t < 2; t++) {
			if (p == (uintptr_t)_slots[s].tables[t]) {
				printf("s %u %u", (unsigned)s, (unsigned)t);
				return;
			}
		}
	}
	printf("? %lu", (unsigned long)(p - slots));
}

static void _where(const void *pointer);

volatile _draw_list_work_shared_t _draw_list_work_shared;
static bool _slave = true;
static bool _locked;
static uint32_t _purges;

bool
_draw_list_work_slave_run(void (*run)(void *))
{
	if (!_slave) {
		return false;
	}
	run(NULL);

	return true;
}

void
_draw_list_work_slave_lock(void)
{
	if (_locked) {
		printf("FAIL the lock taken twice\n");
		exit(1);
	}
	_locked = true;
}

void
_draw_list_work_slave_unlock(void)
{
	_locked = false;
}

// Nothing is waited for with one CPU.
void
_draw_list_work_slave_wait(void)
{
	printf("FAIL a wait\n");
	exit(1);
}

void
_draw_list_work_slave_cache_purge(void)
{
	_purges++;
}

static void
_part_run(void *arg, uint32_t part)
{
	(void)arg;
	printf("part %lu\n", (unsigned long)part);
}

// A record's commands drawn at the close, each one's words written by its mask.
static void
_record_draw_ready(host_record_t *r)
{
	const uint32_t parts = (r->record.commands + PART_COMMANDS - 1) / PART_COMMANDS;
	draw_list_work_part_t part = { .number = DRAW_LIST_WORK_PART_NONE };

	while (draw_list_work_part_next(r, parts, &part)) {
		const uint32_t from = part.number * PART_COMMANDS;
		const uint32_t left = r->record.commands - from;
		const uint32_t commands = (left < PART_COMMANDS) ? left : PART_COMMANDS;
		int32_t number = draw_list_work_part_row(r, &part, commands);

		for (uint32_t k = 0; k < commands; k++, number++) {
			uint16_t * const entry = draw_list_work_entry(number);

			printf("record %ld ", (long)(r - _records));
			_where(entry);
			printf("\n");
			for (uint32_t w = 0; w < DRAW_LIST_WORK_TABLE_WORDS; w++) {
				if ((r->mask & (1U << w)) != 0) {
					entry[w] = (uint16_t)(RECORD_BASE + RECORD_STEP * _record_drawn + w);
				}
			}
			entry[DRAW_LIST_WORK_KEY_WORD] = (uint16_t)(r->key + from + k);
			entry[DRAW_LIST_WORK_LINK_WORD] = (uint16_t)(number + 1);
			_record_drawn++;
		}
	}
}

static void
_record_draw(void *record)
{
	const host_record_t * const r = record;

	if (r->end == RECORD_READY) {
		_record_draw_ready(record);
		return;
	}

	if (r->end == RECORD_NONE) {
		return;
	}
	for (uint32_t k = 0; k < r->record.commands; k++) {
		uint16_t * const command = draw_list_work_drawn((draw_list_work_end_t)r->end, r->slot, r->key);

		printf("record %ld ", (long)(r - _records));
		_where(command);
		printf("\n");
		for (uint32_t w = 0; w < DRAW_LIST_WORK_TABLE_WORDS; w++) {
			if ((r->mask & (1U << w)) != 0) {
				command[w] = (uint16_t)(RECORD_BASE + RECORD_STEP * _record_drawn + w);
			}
		}
		_record_drawn++;
	}
}

void
_draw_list_work_bus_write16(uint32_t address, uint16_t value)
{
	printf("w %08lX %04X\n", (unsigned long)address, (unsigned)value);
}

void
_draw_list_work_bus_send(draw_list_transfer_t *transfers, uint32_t count, uint8_t level)
{
	printf("dma %u %lu\n", (unsigned)level, (unsigned long)count);
	for (uint32_t k = 0; k < count; k++) {
		const uint16_t * const words = _host_sources[transfers[k].source];

		printf("t %lu %08lX ", (unsigned long)transfers[k].bytes, (unsigned long)transfers[k].destination);
		_where(words);
		for (uint32_t w = 0; w < (transfers[k].bytes / sizeof(uint16_t)); w++) {
			printf(" %04X", (unsigned)words[w]);
		}
		printf("\n");
	}
}

void
_draw_list_work_bus_wait(uint8_t level)
{
	printf("wait %u\n", (unsigned)level);
}

static void
_words(uint16_t *command, char *rest)
{
	unsigned long mask = strtoul(strtok(rest, " "), NULL, 10);

	for (uint32_t w = 0; w < DRAW_LIST_WORK_TABLE_WORDS; w++) {
		const unsigned long value = strtoul(strtok(NULL, " "), NULL, 10);

		if ((mask & (1UL << w)) != 0) {
			command[w] = (uint16_t)value;
		}
	}
}

static void
_command(const char *name, uint16_t *command, char *rest)
{
	if (command == NULL) {
		printf("%s none\n", name);
		return;
	}
	printf("%s ", name);
	_where(command);
	printf("\n");
	_words(command, rest);
}

int
main(void)
{
	char line[LINE_MAX];

	for (uint32_t k = 0; k < MEMORY_WORDS; k++) {
		_memory[k] = (uint16_t)(MEMORY_START + k * MEMORY_PATTERN);
	}
	for (uint32_t w = 0; w < DRAW_LIST_WORK_TABLE_WORDS; w++) {
		_end.words[w] = (uint16_t)(END_BASE + w);
	}
	_end.mask = END_MASK;

	while (fgets(line, sizeof(line), stdin) != NULL) {
		char op[16];
		int used = 0;

		line[strcspn(line, "\r\n")] = '\0';
		if (sscanf(line, "%15s %n", op, &used) != 1) {
			continue;
		}

		char * const rest = &line[used];
		long long a[18] = { 0 };

		sscanf(rest, "%lld %lld %lld %lld %lld %lld %lld %lld %lld %lld %lld %lld %lld %lld %lld %lld %lld %lld", &a[0],
		    &a[1], &a[2], &a[3], &a[4], &a[5], &a[6], &a[7], &a[8], &a[9], &a[10], &a[11], &a[12], &a[13], &a[14], &a[15],
		    &a[16], &a[17]);
		if (strcmp(op, "init") == 0) {
			for (uint32_t w = 0; w < DRAW_LIST_WORK_TABLE_WORDS; w++) {
				_clear_words.words[w] = (uint16_t)(CLEAR_BASE + w);
			}
			_clear_words.mask = CLEAR_MASK;
			_clear_skip = (uint16_t)a[17];
			_work = (draw_list_work_t){
				.entries = (uint8_t *)_memory + MEMORY_LEAD,
				.entries_bytes = (uint32_t)a[0],
				.halves = (uint16_t)a[1],
				.entry_bytes = (uint16_t)a[2],
				.sent_words = (uint16_t)a[3],
				.transfers = _transfers,
				.transfers_bytes = (uint32_t)a[4],
				.command_limit = (uint32_t)a[5],
				.point_limit = (uint32_t)a[6],
				.slots = _slots,
				.slot_count = (uint16_t)a[7],
				.shift_min = (uint8_t)a[8],
				.shift_max = (uint8_t)a[9],
				.end = &_end,
				.records = _records,
				.records_bytes = (uint32_t)a[10] * (uint32_t)sizeof(host_record_t),
				.record_bytes = (uint16_t)sizeof(host_record_t),
				.record_draw = _record_draw,
				.window_later = (draw_list_work_window_later_t)a[11],
				.corners = (draw_list_work_corners_t)a[12],
				.clear = (draw_list_work_clear_t)a[13],
				.clear_words = &_clear_words,
				.clear_width = (uint16_t)a[14],
				.clear_height = (uint16_t)a[15],
				.mode = (uint16_t)a[16],
				.clear_skip_modes = &_clear_skip,
				.clear_skip_count = (a[17] < 0) ? 0 : 1,
				.dma_level = 1
			};
			draw_list_work_init(&_work);
		} else if (strcmp(op, "near") == 0) {
			// The set before the get: a call's arguments have no order (C11 6.5.2.2).
			const int32_t kept = _distance;

			_distance = (int32_t)a[0];

			const bool set = draw_list_work_near_set(&_distance, (uint32_t)a[1]);

			if (!set) {
				_distance = kept;
			}
			printf("near %d %ld\n", (int)set, (long)draw_list_work_near_get());
		} else if (strcmp(op, "shift") == 0) {
			const bool set = draw_list_work_near_shift_set((uint32_t)a[0]);

			printf("shift %d %ld\n", (int)set, (long)draw_list_work_near_get());
		} else if (strcmp(op, "distance") == 0) {
			_distance = (int32_t)a[0];
		} else if (strcmp(op, "win") == 0) {
			const draw_list_work_window_t window = {
				.clip_left = (int16_t)a[0], .clip_top = (int16_t)a[1], .clip_right = (int16_t)a[2],
				.clip_bottom = (int16_t)a[3], .local_x = (int16_t)a[4], .local_y = (int16_t)a[5],
				.far = (int32_t)a[6]
			};
			const bool opened = draw_list_work_window_open(&window);

			printf("win %d %lu\n", (int)opened, (unsigned long)draw_list_work_window_get());
		} else if (strcmp(op, "take") == 0) {
			char *words = strchr(rest, ' ');

			_last_taken = draw_list_work_take((int32_t)a[0]);
			_command("take", _last_taken, words + 1);
		} else if (strcmp(op, "reserve") == 0) {
			const uint32_t slot = draw_list_work_window_get();
			host_record_t * const r = draw_list_work_reserve((uint32_t)a[0], (uint32_t)a[1]);

			if (r == NULL) {
				printf("reserve none\n");
			} else {
				r->slot = slot;
				r->end = (uint16_t)((a[2] == RECORD_NONE) ? RECORD_NONE : a[2]);
				r->key = (uint16_t)a[3];
				r->mask = (uint16_t)a[4];
				printf("reserve %ld %lu\n", (long)(r - _records), (unsigned long)r->record.taken);
			}
		} else if (strcmp(op, "ready") == 0) {
			host_record_t * const r = draw_list_work_reserve((uint32_t)a[0], (uint32_t)a[1]);

			if (r == NULL) {
				printf("reserve none\n");
			} else {
				r->end = RECORD_READY;
				r->key = (uint16_t)a[2];
				r->mask = (uint16_t)a[3];
				r->record.alone = (uint8_t)a[4];
				printf("reserve %ld %lu\n", (long)(r - _records), (unsigned long)r->record.taken);
				draw_list_work_record_ready(r);
			}
		} else if (strcmp(op, "slave") == 0) {
			_slave = (a[0] != 0);
		} else if (strcmp(op, "finish") == 0) {
			draw_list_work_records_finish();
		} else if (strcmp(op, "run") == 0) {
			draw_list_work_parts_run(_part_run, NULL, (uint32_t)a[0]);
		} else if (strcmp(op, "start") == 0) {
			printf("start %d\n", (int)draw_list_work_corners_start(_last_taken, (uint32_t)a[0]));
		} else if (strcmp(op, "refused") == 0) {
			printf("refused %lu\n", (unsigned long)draw_list_work_refused_get());
		} else if (strcmp(op, "place") == 0) {
			draw_list_work_place((uint32_t)a[0]);
		} else if (strcmp(op, "drawn") == 0) {
			char *words = rest;

			for (uint32_t k = 0; k < 3; k++) {
				words = strchr(words, ' ') + 1;
			}
			_command("drawn", draw_list_work_drawn((draw_list_work_end_t)a[0], (uint32_t)a[1], (uint16_t)a[2]), words);
		} else if (strcmp(op, "far") == 0) {
			printf("far %lld\n", (long long)draw_list_work_far_get((uint32_t)a[0], (int32_t)a[1]));
		} else if (strcmp(op, "close") == 0) {
			for (uint32_t k = 0; k < (uint32_t)a[0]; k++) {
				for (uint32_t w = 0; w < DRAW_LIST_WORK_TABLE_WORDS; w++) {
					_head[k].words[w] = (uint16_t)((k + 1) * HEAD_STEP + w);
				}
				_head[k].mask = (uint16_t)a[k + 1];
			}
			draw_list_work_close(_head, (uint16_t)a[0]);
			printf("closed %lu\n", (unsigned long)draw_list_work_taken_get());
		} else if (strcmp(op, "send") == 0) {
			draw_list_work_send();
		} else if (strcmp(op, "words") == 0) {
			draw_list_words_t words;

			for (uint32_t w = 0; w < DRAW_LIST_WORK_TABLE_WORDS; w++) {
				words.words[w] = (uint16_t)(WORDS_BASE + w);
			}
			words.mask = (uint16_t)a[1];
			draw_list_work_words_write((uint32_t)a[0], &words);
		} else if ((strcmp(op, "long") == 0) || (strcmp(op, "cover") == 0)) {
			draw_list_words_t words;

			for (uint32_t w = 0; w < DRAW_LIST_WORK_TABLE_WORDS; w++) {
				words.words[w] = (uint16_t)(WORDS_BASE + w);
			}
			if (op[0] == 'l') {
				words.mask = (uint16_t)a[2];
				draw_list_words_long_set(&words, (uint32_t)a[0], (uint32_t)a[1]);
			} else {
				words.mask = (uint16_t)a[4];
				draw_list_words_screen_cover_set(&words, (int16_t)a[0], (int16_t)a[1], (uint16_t)a[2], (uint16_t)a[3]);
			}
			printf("%s", op);
			for (uint32_t w = 0; w < DRAW_LIST_WORK_TABLE_WORDS; w++) {
				printf(" %04X", (unsigned)words.words[w]);
			}
			printf(" %04X\n", (unsigned)words.mask);
		} else if (strcmp(op, "screen") == 0) {
			draw_list_work_window_t window;

			draw_list_work_window_screen(&window, (uint16_t)a[0], (uint16_t)a[1]);
			printf("screen %d %d %d %d %d %d %ld\n", window.clip_left, window.clip_top, window.clip_right,
			    window.clip_bottom, window.local_x, window.local_y, (long)window.far);
		} else {
			printf("unknown %s\n", op);
			return 1;
		}
	}

	return 0;
}
