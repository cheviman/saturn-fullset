/**
 *    Name:         over.c
 *    Description:  libtask's list over the caller's memory (#578) on the native: entries, blocks,
 *                  heads and free stacks the program's, links at the program's offsets, the run from the running
 *                  entry's link, functions with no argument, the stacks' capacity. task_list.py checks every
 *                  line against task_list.h's rules.
 *    Version:      0.1.1
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *                  09-12-2026 (0.1.1: the stacks' capacities, each refusal at and around them, #578)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include <task_list.h>

// Each line goes out whole: dbgio keeps what it is given until a flush.
#define PRINT(...)	do { dbgio_printf(__VA_ARGS__); dbgio_flush(); } while (0)

#define OVER_ENTRIES	8
#define OVER_BLOCKS	8
#define OVER_SLOTS	8
#define OVER_RULE_BEFORE	8	// slots before the rules' stack, so slots[-2] is the program's
#define OVER_RULE_SLOTS	8	// slots of the rules' area from slots[0], past its capacity
#define OVER_RULE_CAPACITY	4	// the rules' stack's capacity
#define OVER_FILL	0xA5
#define OVER_MARK	((void *)0x12345678)

// What an entry does in its first run (one time: the action is cleared once done).
typedef enum {
	ACTION_NONE,
	ACTION_UNLINK_SELF,
	ACTION_UNLINK_TARGET,
	ACTION_ADD_END,
	ACTION_ADD_AFTER_SELF,
	ACTION_ADD_AFTER_TARGET,
	ACTION_UNLINK_SELF_AND_TARGET
} action_t;

typedef struct block {
	uint32_t user0;
	struct block *next;	// at 4: the chain link is not at the start
	uint8_t user[8];
} block_t;

typedef struct actor {
	uint32_t user0;
	struct actor *back;
	void (*func)(void);
	struct actor *next;	// at 12: the next link is not at the start
	block_t *blocks;
	uint8_t user[12];
} actor_t;

static actor_t _actors[OVER_ENTRIES];
static block_t _blocks[OVER_BLOCKS];
static actor_t *_free[OVER_SLOTS];
static block_t *_free_blocks[OVER_SLOTS];
static uint16_t _free_count;
static uint16_t _free_block_count;
static const uint16_t _free_capacity = OVER_SLOTS;
static actor_t *_first;
static actor_t *_last;
static actor_t *_now;

static const task_list_memory_t _list = {
	.entries = _actors, .entry_size = sizeof(actor_t),
	.blocks = _blocks, .block_size = sizeof(block_t),
	.entry_stack = { (void **)_free, &_free_count, &_free_capacity },
	.block_stack = { (void **)_free_blocks, &_free_block_count, &_free_capacity },
	.first = (void **)&_first, .last = (void **)&_last, .running = (void **)&_now,
	.layout = { offsetof(actor_t, next), offsetof(actor_t, back), offsetof(actor_t, func), offsetof(actor_t, blocks),
	    offsetof(block_t, next) },
	.options = TASK_LIST_FUNC_NO_ARGUMENT
};

// The ids and the actions live outside the actors: the actors' user bytes must stay OVER_FILL.
static char _id[OVER_ENTRIES];
static uint8_t _action[OVER_ENTRIES];
static actor_t *_target[OVER_ENTRIES];
static char _new_id[OVER_ENTRIES];

// The entries _add gave out, by their id, so a run can reach them again.
static actor_t *_by_id[26];

// The ids the last run called, in order.
static char _called[64];
static uint32_t _called_count;

// A second list over its own memory, its functions given their entry.
static actor_t _kept_actors[4];
static actor_t *_kept_free[4];
static uint16_t _kept_count;
static actor_t *_kept_first;
static actor_t *_kept_last;
static actor_t *_kept_now;

static block_t *_kept_free_blocks[1];
static uint16_t _kept_block_count;
static const uint16_t _kept_capacity = 4;
static const uint16_t _kept_block_capacity = 1;

static const task_list_memory_t _kept = {
	.entries = _kept_actors, .entry_size = sizeof(actor_t),
	.blocks = NULL, .block_size = 0,
	.entry_stack = { (void **)_kept_free, &_kept_count, &_kept_capacity },
	.block_stack = { (void **)_kept_free_blocks, &_kept_block_count, &_kept_block_capacity },
	.first = (void **)&_kept_first, .last = (void **)&_kept_last, .running = (void **)&_kept_now,
	.layout = { offsetof(actor_t, next), offsetof(actor_t, back), offsetof(actor_t, func), offsetof(actor_t, blocks),
	    offsetof(block_t, next) },
	.options = 0
};

static char _kept_id[4];
static uint8_t _kept_action[4];
static actor_t *_kept_target[4];

static void _func(void);
static void _kept_func(void *entry);

// The rules' area: the slots' stack sits OVER_RULE_BEFORE slots in, so the slots before it are the program's.
static void *_rule_area[OVER_RULE_BEFORE + OVER_RULE_SLOTS];
static uint16_t _rule_count;
static const uint16_t _rule_capacity = OVER_RULE_CAPACITY;

// A list whose only use is its block stack, the rules' (THE BLOCKS' chain give against the capacity).
static const task_list_memory_t _rule_list = {
	.block_stack = { (void **)&_rule_area[OVER_RULE_BEFORE], &_rule_count, &_rule_capacity },
	.layout = { .block_next_at = offsetof(block_t, next) }
};

static int
_index(const actor_t *actor)
{
	return (int)(actor - _actors);
}

// '-' for NULL, the stored id for an address inside _actors, '?' otherwise.
static char
_id_of(const void *p)
{
	if (p == NULL) {
		return '-';
	}

	const int i = _index(p);

	if ((i >= 0) && (i < (int)OVER_ENTRIES)) {
		return _id[i];
	}

	return '?';
}

static void
_fill(void)
{
	memset(_actors, OVER_FILL, sizeof(_actors));
	memset(_blocks, OVER_FILL, sizeof(_blocks));
	_first = (actor_t *)OVER_MARK;
	_last = (actor_t *)OVER_MARK;
	_now = (actor_t *)OVER_MARK;
}

// How many bytes of the actors' user0 and user[] and of the blocks' user0 and user[] are not OVER_FILL.
static uint32_t
_changed(void)
{
	uint32_t count = 0;

	for (int i = 0; i < (int)OVER_ENTRIES; i++) {
		const uint8_t * const user0 = (const uint8_t *)&_actors[i].user0;
		const uint8_t * const user = (const uint8_t *)&_actors[i].user;

		for (uint32_t b = 0; b < sizeof(uint32_t); b++) {
			if (user0[b] != OVER_FILL) {
				count++;
			}
		}
		for (uint32_t b = 0; b < sizeof(_actors[i].user); b++) {
			if (user[b] != OVER_FILL) {
				count++;
			}
		}
	}

	for (int i = 0; i < (int)OVER_BLOCKS; i++) {
		const uint8_t * const user0 = (const uint8_t *)&_blocks[i].user0;
		const uint8_t * const user = (const uint8_t *)&_blocks[i].user;

		for (uint32_t b = 0; b < sizeof(uint32_t); b++) {
			if (user0[b] != OVER_FILL) {
				count++;
			}
		}
		for (uint32_t b = 0; b < sizeof(_blocks[i].user); b++) {
			if (user[b] != OVER_FILL) {
				count++;
			}
		}
	}

	return count;
}

// NULL as "-", OVER_MARK as "mark", an address in _actors or in _blocks as its index digit, else "?".
static void
_ptr(char *out, const void *p)
{
	if (p == NULL) {
		out[0] = '-';
		out[1] = '\0';
		return;
	}

	if (p == OVER_MARK) {
		out[0] = 'm'; out[1] = 'a'; out[2] = 'r'; out[3] = 'k'; out[4] = '\0';
		return;
	}

	const int i = _index(p);

	if ((i >= 0) && (i < (int)OVER_ENTRIES)) {
		out[0] = (char)('0' + i);
		out[1] = '\0';
		return;
	}

	const int j = (int)((const block_t *)p - _blocks);

	if ((j >= 0) && (j < (int)OVER_BLOCKS)) {
		out[0] = (char)('0' + j);
		out[1] = '\0';
		return;
	}

	out[0] = '?';
	out[1] = '\0';
}

// n index digits, each slot's index in its own array ('-' for NULL, '?' out of it).
static void
_slots(char *out, const void **slots, const void *base, uint32_t size, uint32_t n)
{
	for (uint32_t i = 0; i < n; i++) {
		const void * const p = slots[i];

		if (p == NULL) {
			out[i] = '-';
			continue;
		}

		const int index = (int)((const uint8_t *)p - (const uint8_t *)base) / (int)size;

		out[i] = ((index >= 0) && (index < 10)) ? (char)('0' + index) : '?';
	}
	out[n] = '\0';
}

static void
_list_line(const char *name)
{
	char order[16 + 1];
	char back[16 + 1];
	uint32_t n = 0;

	// At most 16 steps: a list that loops still ends its line.
	for (const actor_t *entry = _first; (entry != NULL) && (n < 16); entry = entry->next) {
		order[n] = _id_of(entry);
		back[n] = _id_of(entry->back);
		n++;
	}
	order[n] = '\0';
	back[n] = '\0';

	PRINT("task_list over list %s: first %c last %c order %s back %s\n", name, _id_of(_first), _id_of(_last),
	    (n == 0) ? "none" : order, (n == 0) ? "none" : back);
}

static void
_run(const char *name)
{
	memset(_called, 0, sizeof(_called));
	_called_count = 0;
	task_list_memory_run(&_list);

	// The running place by its id: what the run left there, or the program's mark.
	const char now[2] = { _id_of(_now), '\0' };

	PRINT("task_list over run %s: %s now %s\n", name, (_called_count == 0) ? "none" : _called,
	    (_now == OVER_MARK) ? "mark" : now);
}

static void
_free_line(const char *name)
{
	PRINT("task_list over free %s: %lu %lu\n", name, (unsigned long)_free_count,
	    (unsigned long)_free_block_count);
}

static void
_act(actor_t *actor, uint8_t action, actor_t *target, char new_id)
{
	const int i = _index(actor);

	_action[i] = action;
	_target[i] = target;
	_new_id[i] = new_id;
}

// An entry with id, added at the end (after == NULL) or after `after`; prints the entry it took.
static actor_t *
_add(char id, actor_t *after)
{
	actor_t * const actor = (after == NULL) ? (actor_t *)task_list_memory_add(&_list, _func) :
	    (actor_t *)task_list_memory_add_after(&_list, after, _func);

	if (actor == NULL) {
		PRINT("task_list over entry %c: none\n", id);
		return NULL;
	}

	const int i = _index(actor);

	_id[i] = id;
	_action[i] = ACTION_NONE;
	_target[i] = NULL;
	_new_id[i] = 0;

	if ((id >= 'A') && (id <= 'Z')) {
		_by_id[id - 'A'] = actor;
	}

	PRINT("task_list over entry %c: %lu\n", id, (unsigned long)i);

	return actor;
}

static void
_func(void)
{
	actor_t * const self = _now;
	const int i = _index(self);

	_called[_called_count++] = _id[i];

	const uint8_t action = _action[i];
	_action[i] = ACTION_NONE;

	switch (action) {
	case ACTION_UNLINK_SELF:
		task_list_memory_unlink(&_list, self);
		task_list_memory_entry_give(&_list, self);
		break;
	case ACTION_UNLINK_TARGET:
		task_list_memory_unlink(&_list, _target[i]);
		task_list_memory_entry_give(&_list, _target[i]);
		break;
	case ACTION_ADD_END:
		(void)_add(_new_id[i], NULL);
		break;
	case ACTION_ADD_AFTER_SELF:
		(void)_add(_new_id[i], self);
		break;
	case ACTION_ADD_AFTER_TARGET:
		(void)_add(_new_id[i], _target[i]);
		break;
	case ACTION_UNLINK_SELF_AND_TARGET: {
		actor_t * const target = _target[i];

		task_list_memory_unlink(&_list, self);
		task_list_memory_entry_give(&_list, self);
		task_list_memory_unlink(&_list, target);
		task_list_memory_entry_give(&_list, target);
		break;
	}
	default:
		break;
	}
}

// The list's start: the heads, the free stacks and the untouched bytes.
static void
_scenario_start(void)
{
	_fill();
	task_list_memory_start(&_list, OVER_ENTRIES, OVER_BLOCKS);

	char first[8];
	char last[8];
	char now[8];

	_ptr(first, _first);
	_ptr(last, _last);
	_ptr(now, _now);

	PRINT("task_list over start: first %s last %s now %s free %lu %lu\n", first, last, now,
	    (unsigned long)_free_count, (unsigned long)_free_block_count);

	char slots[64];
	char blocks[64];
	_slots(slots, (const void **)_free, _actors, sizeof(actor_t), OVER_SLOTS);
	_slots(blocks, (const void **)_free_blocks, _blocks, sizeof(block_t), OVER_SLOTS);
	PRINT("task_list over slots: %s %s\n", slots, blocks);
	PRINT("task_list over bytes: %lu\n", (unsigned long)_changed());
}

// Taking and giving entries through the free stacks.
static void
_scenario_stack(void)
{
	actor_t * const a = (actor_t *)task_list_memory_entry_take(&_list);
	actor_t * const b = (actor_t *)task_list_memory_entry_take(&_list);

	char ia[8], ib[8];
	_ptr(ia, a);
	_ptr(ib, b);
	PRINT("task_list over take: %s %s\n", ia, ib);
	PRINT("task_list over take bytes: %lu\n", (unsigned long)_changed());

	task_list_memory_entry_give(&_list, a);
	actor_t * const c = (actor_t *)task_list_memory_entry_take(&_list);

	char ic[8];
	_ptr(ic, c);
	PRINT("task_list over give take: %s\n", ic);

	task_list_memory_entry_give(&_list, b);
	task_list_memory_entry_give(&_list, c);

	char slots[64];
	_slots(slots, (const void **)_free, _actors, sizeof(actor_t), OVER_SLOTS);
	PRINT("task_list over slots back: %s free %lu\n", slots, (unsigned long)_free_count);
}

// Adds at the end and after an entry, the links at the program's offsets.
static void
_scenario_links(void)
{
	actor_t * const a = _add('A', NULL);
	actor_t * const b = _add('B', NULL);
	actor_t * const c = _add('C', a);
	actor_t * const d = _add('D', b);

	_list_line("abcd");

	int func = ((a->func == _func) && (b->func == _func) && (c->func == _func) && (d->func == _func)) ? 1 : 0;

	char ia[8], ib[8], ic[8], id[8];
	_ptr(ia, a->blocks);
	_ptr(ib, b->blocks);
	_ptr(ic, c->blocks);
	_ptr(id, d->blocks);

	PRINT("task_list over fields: func %d blocks %s%s%s%s bytes %lu\n", func, ia, ib, ic, id,
	    (unsigned long)_changed());
}

// The runs: the plain one, the closes from inside, the adds at the end and after an entry, and the double close.
static void
_scenario_run(void)
{
	_run("plain");

	_act(_by_id['C' - 'A'], ACTION_UNLINK_SELF, NULL, 0);
	_run("selfC");
	_list_line("selfC");

	_act(_by_id['A' - 'A'], ACTION_ADD_END, NULL, 'E');
	_act(_by_id['B' - 'A'], ACTION_ADD_AFTER_SELF, NULL, 'F');
	_run("adds");
	_list_line("adds");

	_act(_by_id['B' - 'A'], ACTION_UNLINK_TARGET, _by_id['F' - 'A'], 0);
	_run("nextF");
	_list_line("nextF");

	_act(_by_id['E' - 'A'], ACTION_ADD_AFTER_TARGET, _by_id['D' - 'A'], 'G');
	_run("afterD");
	_list_line("afterD");

	_act(_by_id['G' - 'A'], ACTION_UNLINK_SELF_AND_TARGET, _by_id['E' - 'A'], 0);
	_run("selfG");
	_list_line("selfG");

	_free_line("run");
}

// A, B and D given back from outside a run.
static void
_scenario_empty(void)
{
	task_list_memory_unlink(&_list, _by_id['A' - 'A']);
	task_list_memory_entry_give(&_list, _by_id['A' - 'A']);
	task_list_memory_unlink(&_list, _by_id['B' - 'A']);
	task_list_memory_entry_give(&_list, _by_id['B' - 'A']);
	task_list_memory_unlink(&_list, _by_id['D' - 'A']);
	task_list_memory_entry_give(&_list, _by_id['D' - 'A']);

	_list_line("empty");

	_now = (actor_t *)OVER_MARK;
	_run("empty");
}

// The blocks: taken, chained, given back as a chain and taken again.
static void
_scenario_blocks(void)
{
	block_t * const b1 = (block_t *)task_list_memory_block_take(&_list);
	block_t * const b2 = (block_t *)task_list_memory_block_take(&_list);
	block_t * const b3 = (block_t *)task_list_memory_block_take(&_list);

	char i1[8], i2[8], i3[8], n1[8], n2[8], n3[8];
	_ptr(i1, b1);
	_ptr(i2, b2);
	_ptr(i3, b3);
	_ptr(n1, (b1 != NULL) ? (const void *)b1->next : NULL);
	_ptr(n2, (b2 != NULL) ? (const void *)b2->next : NULL);
	_ptr(n3, (b3 != NULL) ? (const void *)b3->next : NULL);
	PRINT("task_list over block take: %s %s %s links %s%s%s\n", i1, i2, i3, n1, n2, n3);

	b1->next = b2;
	b2->next = b3;

	actor_t * const a2 = _add('H', NULL);
	a2->blocks = b1;

	task_list_memory_unlink(&_list, a2);
	task_list_memory_entry_give(&_list, a2);
	task_list_memory_block_chain_give(&_list, a2->blocks);

	char slots[64];
	_slots(slots, (const void **)_free_blocks, _blocks, sizeof(block_t), OVER_SLOTS);
	PRINT("task_list over chain: %s free %lu\n", slots, (unsigned long)_free_block_count);

	block_t * const b4 = (block_t *)task_list_memory_block_take(&_list);
	task_list_memory_block_give(&_list, b4);
	block_t * const b5 = (block_t *)task_list_memory_block_take(&_list);

	char i4[8], i5[8];
	_ptr(i4, b4);
	_ptr(i5, b5);
	PRINT("task_list over block again: %s %s\n", i4, i5);

	task_list_memory_block_give(&_list, b5);
	_free_line("blocks");
}

// The stack's capacity: a take refuses 0 and a count above the capacity, a give a count at or above it. Slot i holds
// actor i before a take, so its id is the slot it read; slot -2 holds actor 7.
static void
_rule(const char *name, int is_take, uint16_t count)
{
	memset(_rule_area, 0, sizeof(_rule_area));

	void ** const slots = &_rule_area[OVER_RULE_BEFORE];
	void * const q = (void *)&_actors[1];

	if (is_take) {
		for (uint32_t i = 0; i < OVER_RULE_SLOTS; i++) {
			slots[i] = (void *)&_actors[i];
		}
		_rule_area[OVER_RULE_BEFORE - 2] = (void *)&_actors[7];
	}
	_rule_count = count;

	const task_stack_t stack = { slots, &_rule_count, &_rule_capacity };

	if (is_take) {
		char id[8];

		_ptr(id, task_stack_take(&stack));
		PRINT("task_list over rule %s: %s %04x\n", name, id, (unsigned)_rule_count);
		return;
	}

	const bool given = task_stack_give(&stack, q);
	char where[8] = "-";

	for (uint32_t i = 0; i < sizeof(_rule_area) / sizeof(_rule_area[0]); i++) {
		if (_rule_area[i] == q) {
			where[0] = (char)('0' + ((int)i - OVER_RULE_BEFORE));
			where[1] = '\0';
			break;
		}
	}

	PRINT("task_list over rule %s: %d %s %04x\n", name, given ? 1 : 0, where, (unsigned)_rule_count);
}

// A chain of blocks 0, 1 and 2 given back from the count: what went in slots count to count + 2, the block it stopped
// at, and the count.
static void
_chain(const char *name, uint16_t count)
{
	memset(_rule_area, 0, sizeof(_rule_area));

	void ** const slots = &_rule_area[OVER_RULE_BEFORE];

	_blocks[0].next = &_blocks[1];
	_blocks[1].next = &_blocks[2];
	_blocks[2].next = NULL;
	_rule_count = count;

	void * const rest = task_list_memory_block_chain_give(&_rule_list, &_blocks[0]);
	char s0[8], s1[8], s2[8], r[8];

	_ptr(s0, slots[count]);
	_ptr(s1, slots[count + 1]);
	_ptr(s2, slots[count + 2]);
	_ptr(r, rest);
	PRINT("task_list over rule %s: %s%s%s rest %s %04x\n", name, s0, s1, s2, r, (unsigned)_rule_count);

	_blocks[0].next = NULL;
	_blocks[1].next = NULL;
}

static void
_scenario_rules(void)
{
	_rule("take 0000", 1, 0x0000);
	_rule("take 0003", 1, 0x0003);
	_rule("take 0004", 1, 0x0004);
	_rule("take 0005", 1, 0x0005);
	_rule("take ffff", 1, 0xFFFF);
	_rule("give 0003", 0, 0x0003);
	_rule("give 0004", 0, 0x0004);
	_rule("give ffff", 0, 0xFFFF);
	_chain("chain 0000", 0x0000);
	_chain("chain 0002", 0x0002);
}

static int
_kept_index(const actor_t *actor)
{
	return (int)(actor - _kept_actors);
}

static char
_kept_id_of(const void *p)
{
	if (p == NULL) {
		return '-';
	}

	const int i = _kept_index(p);

	if ((i >= 0) && (i < 4)) {
		return _kept_id[i];
	}

	return '?';
}

// The second list: functions given their entry (task_list.h, THE FUNCTION); K unlinks itself and then L, and its
// own next still holds L (THE RUN).
static void
_scenario_arg(void)
{
	memset(_kept_actors, OVER_FILL, sizeof(_kept_actors));
	task_list_memory_start(&_kept, 4, 0);

	actor_t * const k = (actor_t *)task_list_memory_add(&_kept, (task_entry_func_t)_kept_func);
	actor_t * const l = (actor_t *)task_list_memory_add(&_kept, (task_entry_func_t)_kept_func);
	actor_t * const m = (actor_t *)task_list_memory_add(&_kept, (task_entry_func_t)_kept_func);

	_kept_id[_kept_index(k)] = 'K';
	_kept_id[_kept_index(l)] = 'L';
	_kept_id[_kept_index(m)] = 'M';
	_kept_action[_kept_index(k)] = ACTION_UNLINK_SELF_AND_TARGET;
	_kept_target[_kept_index(k)] = l;

	memset(_called, 0, sizeof(_called));
	_called_count = 0;
	task_list_memory_run(&_kept);

	PRINT("task_list over arg run: %s now %c\n", (_called_count == 0) ? "none" : _called,
	    _kept_id_of(_kept_now));
}

static void
_kept_func(void *entry)
{
	actor_t * const self = (actor_t *)entry;
	const int i = _kept_index(self);

	_called[_called_count++] = _kept_id[i];
	if (entry != _kept_now) {
		_called[_called_count++] = '?';
	}

	const uint8_t action = _kept_action[i];
	_kept_action[i] = ACTION_NONE;

	// K unlinks itself and then L, with no gives.
	switch (action) {
	case ACTION_UNLINK_SELF_AND_TARGET:
		task_list_memory_unlink(&_kept, self);
		task_list_memory_unlink(&_kept, _kept_target[i]);
		break;
	default:
		break;
	}
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_tvmd_display_set();
}

void
main(void)
{
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_MEDNAFEN_DEBUG);

	vdp2_sync();
	vdp2_sync_wait();

	_scenario_start();
	_scenario_stack();
	_scenario_links();
	_scenario_run();
	_scenario_empty();
	_scenario_blocks();
	_scenario_rules();
	_scenario_arg();

	PRINT("task_list over done\n");

	for (;;) {
	}
}
