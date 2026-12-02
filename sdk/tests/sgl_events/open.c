/**
 *    Name:         open.c
 *    Description:  libsgl's events against spec/sgl/records/event_open.txt (#331, #402): each part of the record
 *                  made again with libsgl, printing over the SCI what the record's probe printed, and the place
 *                  each push line's entry is written at, for sgl_events.py to compare with the record
 *    Version:      0.1.0
 *    Created:      02-12-2026
 *    Modified:     02-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The record's probe printed "[part] -> result" lines and "push" lines; this program prints "OPEN <n> <result>"
 *    for the record's n-th part, from 1, and "PUSH <the push line>", each worked out here, never copied. The parts
 *    write far past the four arrays (RemainWork[-4096] to RemainEvent[65535]), and two of them at the place where
 *    one array ends and the next begins, so the program places the four arrays itself, laid out as the record's
 *    header says the probe's were, inside one block with room before and after.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>

#include <sgl.h>

/* libsgl's default work area, but for the four arrays this program places (workarea.c, #402) */
#define SGL_WORK_EVENT_LISTS_OWN
#include "workarea.c"

/* The record's header: MaxEvents 64, MaxWorks 256; RemainWork 4 x MaxWorks bytes before WorkBuf, RemainEvent
 * 4352 longwords after RemainWork (so right after WorkBuf), and 4 x MaxEvents bytes before EventBuf. */
#define OPEN_MAX_EVENTS		64
#define OPEN_MAX_WORKS		256
#define OPEN_REMAIN_APART	4352
/* The room before RemainWork and after EventBuf: the farthest places the push lines write, RemainWork[-4096]
 * (16384 bytes before it) and RemainEvent[65535] (262140 bytes past it), and RemainWork[65535] */
#define OPEN_BEFORE		20480
#define OPEN_AFTER		262144

typedef struct {
	uint8_t before[OPEN_BEFORE];
	WORK *remain_work[OPEN_MAX_WORKS];
	WORK work_buf[OPEN_MAX_WORKS];
	EVENT *remain_event[OPEN_MAX_EVENTS];
	EVENT event_buf[OPEN_MAX_EVENTS];
	uint8_t after[OPEN_AFTER];
} open_area_t;

#define OPEN_REMAIN_WORK	OPEN_BEFORE
#define OPEN_WORK_BUF		(OPEN_REMAIN_WORK + (4 * OPEN_MAX_WORKS))
#define OPEN_REMAIN_EVENT	(OPEN_WORK_BUF + (64 * OPEN_MAX_WORKS))
#define OPEN_EVENT_BUF		(OPEN_REMAIN_EVENT + (4 * OPEN_MAX_EVENTS))

_Static_assert(sizeof(WORK) == 64, "WORK is 64 bytes");
_Static_assert(sizeof(EVENT) == 128, "EVENT is 128 bytes");
_Static_assert(offsetof(open_area_t, remain_work) == OPEN_REMAIN_WORK, "RemainWork's place");
_Static_assert(offsetof(open_area_t, work_buf) == OPEN_WORK_BUF, "WorkBuf's place");
_Static_assert(offsetof(open_area_t, remain_event) == OPEN_REMAIN_EVENT, "RemainEvent's place");
_Static_assert(offsetof(open_area_t, event_buf) == OPEN_EVENT_BUF, "EventBuf's place");
_Static_assert((OPEN_REMAIN_EVENT - OPEN_REMAIN_WORK) == (4 * OPEN_REMAIN_APART), "the record's 4352 longwords");

__attribute__((used, externally_visible, aligned(16))) open_area_t open_area;

/* The names event.c reads, at their places in the block (an sh-elf symbol takes a leading underscore). This file
 * is built without LTO (CMakeLists.txt), so the assembler sees open_area by its name. */
#define OPEN_STR(x)		OPEN_STR_(x)
#define OPEN_STR_(x)		#x
__asm__(".global _RemainWork\n\t.set _RemainWork, _open_area + " OPEN_STR(OPEN_REMAIN_WORK) "\n"
	".global _WorkBuf\n\t.set _WorkBuf, _open_area + " OPEN_STR(OPEN_WORK_BUF) "\n"
	".global _RemainEvent\n\t.set _RemainEvent, _open_area + " OPEN_STR(OPEN_REMAIN_EVENT) "\n"
	".global _EventBuf\n\t.set _EventBuf, _open_area + " OPEN_STR(OPEN_EVENT_BUF) "\n");

/* event.c's list variables: no header declares them (sgl_events/main.c declares them the same way). */
extern EVENT *EventTop;
extern EVENT *EventLast;
extern EVENT *EventNow;
extern uint16_t EventCount;
extern uint16_t WorkCount;

/* The record's control program (event.md, "How these were measured"), as main.c's. */
#define OPEN_TV_320X224		0x0000
#define OPEN_FRAMES		1
#define OPEN_WARM_UP		8

/* The pattern each part starts from (the record's header). */
#define OPEN_FILL_BYTE		0xA5
#define OPEN_FILL_HALF		0xA5A5
#define OPEN_FILL_LONG		0xA5A5A5A5UL

/* The marked EventNow of [empty run] */
#define OPEN_NOW_MARK		0x12345678UL

/* The entries the FFFF parts put at the two places, EventBuf's or WorkBuf's */
#define OPEN_FFFF_LOW		20
#define OPEN_FFFF_HIGH		30
#define OPEN_COUNT_FFFF		0xFFFF

/* The list printer's bound: more than MaxEvents, so a loop in the links shows */
#define OPEN_LIST_MAX		70

/* The push lines' counts, in the record's order, and the most places a search keeps */
static const uint16_t _push_counts[] = {
	0x0005, 0x007F, 0x0080, 0x00FF, 0x0100, 0x013F, 0x07FF, 0x1FFF, 0xFFFF, 0xFFFE, 0xFFF0, 0xF000
};
#define OPEN_PUSH_COUNTS	(sizeof(_push_counts) / sizeof(_push_counts[0]))
#define OPEN_PLACES_MAX		16

static EVENT ** const _remain_event = open_area.remain_event;
static WORK ** const _remain_work = open_area.remain_work;
static EVENT * const _event_buf = open_area.event_buf;
static WORK * const _work_buf = open_area.work_buf;

static volatile uint32_t _ran;

static void
_f(void)
{
	_ran++;
}

static void
_g(void)
{
	_ran++;
}

/* ---------------------------------------------------------------- printing */

/* A pointer as the record prints it: null, En, Wn, or raw= and its eight hex digits. */
static void
_ptr(const char *label, const void *p)
{
	const uintptr_t a = (uintptr_t)p;
	const uintptr_t e = (uintptr_t)_event_buf;
	const uintptr_t w = (uintptr_t)_work_buf;

	if (p == NULL) {
		printf(" %s=null", label);
	} else if ((a >= e) && (a < (e + sizeof(open_area.event_buf))) && (((a - e) % sizeof(EVENT)) == 0)) {
		printf(" %s=E%lu", label, (unsigned long)((a - e) / sizeof(EVENT)));
	} else if ((a >= w) && (a < (w + sizeof(open_area.work_buf))) && (((a - w) % sizeof(WORK)) == 0)) {
		printf(" %s=W%lu", label, (unsigned long)((a - w) / sizeof(WORK)));
	} else {
		printf(" %s=raw=%08lX", label, (unsigned long)a);
	}
}

/* A longword printed as it is, with no raw= (the record's labels that print one so). */
static void
_hex(const char *label, uint32_t v)
{
	printf(" %s=%08lX", label, (unsigned long)v);
}

static void
_dec(const char *label, uint32_t v)
{
	printf(" %s=%lu", label, (unsigned long)v);
}

static void
_counts(void)
{
	_dec("ec", EventCount);
	_dec("wc", WorkCount);
}

/* "list": top and last, then each event from EventTop along next with its links. */
static void
_list(void)
{
	_ptr("top", EventTop);
	_ptr("last", EventLast);

	const EVENT *e = EventTop;

	for (uint32_t i = 0; (e != NULL) && (i < OPEN_LIST_MAX); i++) {
		_ptr("e", e);
		_ptr("before", e->before);
		_ptr("next", e->next);
		e = e->next;
	}
}

/* The bytes no longer the fill byte. */
static uint32_t
_changed(const void *p, size_t size)
{
	const uint8_t * const b = p;
	uint32_t n = 0;

	for (size_t i = 0; i < size; i++) {
		n += (b[i] != OPEN_FILL_BYTE);
	}

	return n;
}

/* The first bytes, in memory order, as label:HEX. */
static void
_head(const char *label, const void *p, size_t size)
{
	const uint8_t * const b = p;

	printf(" %s:", label);
	for (size_t i = 0; i < size; i++) {
		printf("%02X", b[i]);
	}
}

static uint32_t
_long_get(const void *p)
{
	return *(const uint32_t *)p;
}

static void
_long_set(void *p, uint32_t v)
{
	*(uint32_t *)p = v;
}

/* ---------------------------------------------------------------- the parts */

/* The record's start of every part: the pattern everywhere it says, then slInitEvent unless told not to. */
static void
_fill(bool init)
{
	/* The room before and after too: a push line's place out there would otherwise still hold the entry an earlier
	 * line wrote at the same place, and its search would find no new place. */
	memset(open_area.before, OPEN_FILL_BYTE, sizeof(open_area.before));
	memset(open_area.after, OPEN_FILL_BYTE, sizeof(open_area.after));
	memset(open_area.event_buf, OPEN_FILL_BYTE, sizeof(open_area.event_buf));
	memset(open_area.work_buf, OPEN_FILL_BYTE, sizeof(open_area.work_buf));
	for (uint32_t i = 0; i < OPEN_MAX_EVENTS; i++) {
		_long_set(&_remain_event[i], OPEN_FILL_LONG);
	}
	for (uint32_t i = 0; i < OPEN_MAX_WORKS; i++) {
		_long_set(&_remain_work[i], OPEN_FILL_LONG);
	}
	_long_set(&EventTop, OPEN_FILL_LONG);
	_long_set(&EventLast, OPEN_FILL_LONG);
	_long_set(&EventNow, OPEN_FILL_LONG);
	EventCount = OPEN_FILL_HALF;
	WorkCount = OPEN_FILL_HALF;
	_ran = 0;

	if (init) {
		slInitEvent();
	}
}

static void
_part_start(uint32_t n, bool init)
{
	_fill(init);
	printf("OPEN %lu", (unsigned long)n);
}

static void
_part_end(void)
{
	printf("\n");
}

/* [empty run] */
static void
_part_empty_run(uint32_t n)
{
	_part_start(n, true);
	slExecuteEvent();
	_ptr("now", EventNow);
	_list();
	_counts();

	_ran = 0;
	EVENT * const e1 = slSetEvent(_f);
	EVENT * const e2 = slSetEvent(_f);
	slExecuteEvent();
	_dec("ran", _ran);
	_ptr("now_after_two", EventNow);

	slCloseEvent(e1);
	slCloseEvent(e2);
	slExecuteEvent();
	_dec("ran", _ran);
	_ptr("now,_closed,_empty_run", EventNow);

	_long_set(&EventNow, OPEN_NOW_MARK);
	slExecuteEvent();
	_hex("now_marked,_empty_run", _long_get(&EventNow));
	_part_end();
}

/* [init writes] */
static void
_part_init_writes(uint32_t n)
{
	_part_start(n, false);
	_dec("events_before", _changed(open_area.event_buf, sizeof(open_area.event_buf)));
	_dec("works_before", _changed(open_area.work_buf, sizeof(open_area.work_buf)));
	slInitEvent();
	_dec("events", _changed(open_area.event_buf, sizeof(open_area.event_buf)));
	_dec("works", _changed(open_area.work_buf, sizeof(open_area.work_buf)));
	_hex("now", _long_get(&EventNow));
	_part_end();
}

/* [get work] */
static void
_part_get_work(uint32_t n)
{
	_part_start(n, true);
	WORK * const w1 = slGetWork();
	WORK * const w2 = slGetWork();
	_ptr("w1", w1);
	_ptr("w2", w2);
	_dec("works", _changed(open_area.work_buf, sizeof(open_area.work_buf)));
	_head("w1_head", w1, 8);
	_ptr("rw255", _remain_work[255]);
	_ptr("rw254", _remain_work[254]);
	_part_end();
}

/* [get event, return event] */
static void
_part_get_return_event(uint32_t n)
{
	_part_start(n, true);
	EVENT * const g = slGetEvent();
	_ptr("g", g);
	_dec("events", _changed(open_area.event_buf, sizeof(open_area.event_buf)));
	_long_set(&_remain_event[63], OPEN_FILL_LONG);
	slReturnEvent(g);
	_ptr("re63", _remain_event[63]);
	_counts();
	_dec("events_after", _changed(open_area.event_buf, sizeof(open_area.event_buf)));
	_list();
	_part_end();
}

/* [return event with works] */
static void
_part_return_event_works(uint32_t n)
{
	_part_start(n, true);
	EVENT * const g = slGetEvent();
	WORK * const w1 = slGetWork();
	WORK * const w2 = slGetWork();
	g->work = w1;
	w1->next = w2;
	w2->next = NULL;
	_long_set(&_remain_event[63], OPEN_FILL_LONG);
	_long_set(&_remain_work[254], OPEN_FILL_LONG);
	_long_set(&_remain_work[255], OPEN_FILL_LONG);
	_counts();
	slReturnEvent(g);
	_counts();
	_ptr("re63", _remain_event[63]);
	_ptr("rw254", _remain_work[254]);
	_ptr("rw255", _remain_work[255]);
	_ptr("g->work", g->work);
	_part_end();
}

/* [return event twice]: RemainEvent[64] is EventBuf[0].work here, as in the record. */
static void
_part_return_event_twice(uint32_t n)
{
	_part_start(n, true);
	EVENT * const g = slGetEvent();
	slReturnEvent(g);
	_hex("re64_before", _long_get(&_remain_event[64]));
	slReturnEvent(g);
	_counts();
	_ptr("re63", _remain_event[63]);
	_ptr("re64", _remain_event[64]);
	_dec("events", _changed(open_area.event_buf, sizeof(open_area.event_buf)));
	_head("EventBuf[0]", &_event_buf[0], 8);
	_part_end();
}

/* [return event in the list] */
static void
_part_return_event_listed(uint32_t n)
{
	_part_start(n, true);
	(void)slSetEvent(_f);
	EVENT * const e2 = slSetEvent(_g);
	(void)slSetEvent(_f);
	_long_set(&_remain_event[61], OPEN_FILL_LONG);
	slReturnEvent(e2);
	_counts();
	_ptr("re61", _remain_event[61]);
	_list();
	slExecuteEvent();
	_dec("ran", _ran);
	EVENT * const e4 = slSetEvent(_g);
	_ptr("the_next_one_set", e4);
	_list();
	_part_end();
}

/* [return work twice]: RemainWork[256] is WorkBuf[0].next here, as in the record. */
static void
_part_return_work_twice(uint32_t n)
{
	_part_start(n, true);
	WORK * const w = slGetWork();
	slReturnWork(w);
	_hex("rw256_before", _long_get(&_remain_work[256]));
	slReturnWork(w);
	_counts();
	_ptr("rw255", _remain_work[255]);
	_ptr("rw256", _remain_work[256]);
	_head("WorkBuf[0]", &_work_buf[0], 8);
	_part_end();
}

/* [set next, the entry] */
static void
_part_set_next_entry(uint32_t n)
{
	_part_start(n, true);
	EVENT * const e1 = slSetEvent(_f);
	EVENT * const next = slSetEventNext(e1, _g);
	_ptr("n", next);
	_ptr("n->work", next->work);
	_ptr("n->next", next->next);
	_ptr("n->before", next->before);
	_dec("n->exad_is_f_b", next->exad == _g);
	_dec("n_changed", _changed(next, sizeof(*next)));
	_dec("n_user_changed", _changed(next->user, sizeof(next->user)));
	_head("n_head", next, 12);
	_part_end();
}

/* [set next, none free] */
static void
_part_set_next_none(uint32_t n)
{
	static EVENT before[OPEN_MAX_EVENTS];

	_part_start(n, true);
	EVENT * const e1 = slSetEvent(_f);
	for (uint32_t i = 1; i < OPEN_MAX_EVENTS; i++) {
		(void)slSetEvent(_f);
	}
	memcpy(before, open_area.event_buf, sizeof(before));
	EVENT * const next = slSetEventNext(e1, _g);
	_ptr("n", next);
	_dec("EventBuf_same", memcmp(before, open_area.event_buf, sizeof(before)) == 0);
	_counts();
	_ptr("top", EventTop);
	_ptr("last", EventLast);
	_part_end();
}

/* [set next, not in the list, links null]: the record prints q as "g". */
static void
_part_set_next_unlisted(uint32_t n)
{
	_part_start(n, true);
	(void)slSetEvent(_f);
	(void)slSetEvent(_g);
	EVENT * const q = slGetEvent();
	q->next = NULL;
	q->before = NULL;
	EVENT * const next = slSetEventNext(q, _g);
	_ptr("g", q);
	_ptr("n", next);
	_ptr("g->next", q->next);
	_ptr("g->before", q->before);
	_ptr("n->next", next->next);
	_ptr("n->before", next->before);
	_counts();
	_list();
	_part_end();
}

/* [set next, not in the list, links to entries not in the list]: q printed as "g", as above. */
static void
_part_set_next_unlisted_linked(uint32_t n)
{
	_part_start(n, true);
	(void)slSetEvent(_f);
	(void)slSetEvent(_g);
	EVENT * const q = slGetEvent();
	EVENT * const h = slGetEvent();
	q->next = h;
	q->before = NULL;
	h->before = q;
	h->next = NULL;
	EVENT * const next = slSetEventNext(q, _g);
	_ptr("g", q);
	_ptr("h", h);
	_ptr("n", next);
	_ptr("g->next", q->next);
	_ptr("n->next", next->next);
	_ptr("n->before", next->before);
	_ptr("h->before", h->before);
	_counts();
	_list();
	_part_end();
}

/* [set next, after the last] */
static void
_part_set_next_last(uint32_t n)
{
	_part_start(n, true);
	EVENT * const e1 = slSetEvent(_f);
	EVENT * const next = slSetEventNext(e1, _g);
	_ptr("n->work", next->work);
	_ptr("n->next", next->next);
	_list();
	_part_end();
}

/* [close, the two stacks at one place, ...]: WorkCount set so RemainWork[WorkCount] is RemainEvent[EventCount]. */
static void
_part_close_one_place(uint32_t n, bool two_works)
{
	_part_start(n, true);
	EVENT * const e1 = slSetEvent(_f);
	WORK * const w1 = slGetWork();
	WORK * const w2 = slGetWork();
	e1->work = w1;
	w1->next = two_works ? w2 : NULL;
	w2->next = NULL;
	WorkCount = OPEN_REMAIN_APART + EventCount;
	_long_set(&_remain_event[63], OPEN_FILL_LONG);
	_dec("entries_apart", (uint32_t)((EVENT **)_remain_event - (EVENT **)_remain_work));
	_ptr("one_place", (const void *)(uintptr_t)((void *)&_remain_work[WorkCount] ==
	    (void *)&_remain_event[EventCount]));
	_counts();
	slCloseEvent(e1);
	_counts();
	_ptr("the_place", _remain_event[63]);
	_ptr("the_next_place", _remain_event[64]);
	_part_end();
}

/* What an FFFF part calls. */
typedef enum {
	OPEN_SET_EVENT,
	OPEN_SET_EVENT_NEXT,
	OPEN_GET_EVENT,
	OPEN_GET_WORK,
	OPEN_RETURN_EVENT,
	OPEN_RETURN_WORK,
	OPEN_CLOSE_EVENT
} open_call_t;

/* [FFFF ...]: a take reads the two places, -2 and 65534, holding entries 20 and 30; a give is watched at -1 and
 * 65535, holding the pattern. */
static void
_part_ffff(uint32_t n, open_call_t call)
{
	_part_start(n, true);
	EVENT * const e1 = slSetEvent(_f);
	WORK * const w1 = slGetWork();
	const bool works = (call == OPEN_GET_WORK) || (call == OPEN_RETURN_WORK);
	const bool take = (call == OPEN_SET_EVENT) || (call == OPEN_SET_EVENT_NEXT) || (call == OPEN_GET_EVENT) ||
	    (call == OPEN_GET_WORK);
	void ** const base = works ? (void **)_remain_work : (void **)_remain_event;
	void ** const low = take ? (base - 2) : (base - 1);
	void ** const high = take ? (base + (OPEN_COUNT_FFFF - 1)) : (base + OPEN_COUNT_FFFF);

	if (take) {
		*low = works ? (void *)&_work_buf[OPEN_FFFF_LOW] : (void *)&_event_buf[OPEN_FFFF_LOW];
		*high = works ? (void *)&_work_buf[OPEN_FFFF_HIGH] : (void *)&_event_buf[OPEN_FFFF_HIGH];
	} else {
		_long_set(low, OPEN_FILL_LONG);
		_long_set(high, OPEN_FILL_LONG);
	}
	if (works) {
		WorkCount = OPEN_COUNT_FFFF;
	} else {
		EventCount = OPEN_COUNT_FFFF;
	}

	void *r = NULL;

	switch (call) {
	case OPEN_SET_EVENT:
		r = slSetEvent(_g);
		break;
	case OPEN_SET_EVENT_NEXT:
		r = slSetEventNext(e1, _g);
		break;
	case OPEN_GET_EVENT:
		r = slGetEvent();
		break;
	case OPEN_GET_WORK:
		r = slGetWork();
		break;
	case OPEN_RETURN_EVENT:
		slReturnEvent(e1);
		break;
	case OPEN_RETURN_WORK:
		slReturnWork(w1);
		break;
	case OPEN_CLOSE_EVENT:
		slCloseEvent(e1);
		break;
	}

	if (take) {
		_ptr("returned", r);
	}
	_counts();
	_ptr("at_-", *low);
	_ptr("at_+", *high);
	_part_end();
}

/* ---------------------------------------------------------------- the push lines */

typedef enum {
	OPEN_PUSH_RETURN_EVENT,
	OPEN_PUSH_CLOSE_EVENT,
	OPEN_PUSH_RETURN_WORK,
	OPEN_PUSH_CLOSE_WORK,
	OPEN_PUSH_KINDS
} open_push_t;

static const char * const _push_names[OPEN_PUSH_KINDS] = {
	"return event", "close event", "return work", "close event, its work"
};

/* The longwords of the whole block that hold the address, at most OPEN_PLACES_MAX of them. */
static uint32_t
_places_find(uintptr_t address, uint32_t **places)
{
	uint32_t * const words = (uint32_t *)&open_area;
	uint32_t found = 0;

	for (uint32_t i = 0; i < (sizeof(open_area) / sizeof(uint32_t)); i++) {
		if (words[i] == address) {
			if (found < OPEN_PLACES_MAX) {
				places[found] = &words[i];
			}
			found++;
		}
	}

	return found;
}

static bool
_place_known(uint32_t *place, uint32_t **places, uint32_t count)
{
	for (uint32_t i = 0; (i < count) && (i < OPEN_PLACES_MAX); i++) {
		if (places[i] == place) {
			return true;
		}
	}

	return false;
}

/* The record's push line: where the entry given back is written, for a count before the call. */
static void
_push(open_push_t kind, uint16_t count)
{
	static uint32_t *before[OPEN_PLACES_MAX];
	static uint32_t *after[OPEN_PLACES_MAX];

	_fill(true);
	EVENT * const e = slSetEvent(_f);
	WORK * const w = slGetWork();
	const bool works = (kind == OPEN_PUSH_RETURN_WORK) || (kind == OPEN_PUSH_CLOSE_WORK);

	if (kind == OPEN_PUSH_CLOSE_WORK) {
		e->work = w;
		w->next = NULL;
	} else {
		e->work = NULL;
	}
	_remain_event[63] = NULL;
	_remain_work[255] = NULL;
	if (works) {
		WorkCount = count;
	} else {
		EventCount = count;
	}

	const uintptr_t address = works ? (uintptr_t)w : (uintptr_t)e;
	const uint32_t before_count = _places_find(address, before);

	switch (kind) {
	case OPEN_PUSH_RETURN_EVENT:
		slReturnEvent(e);
		break;
	case OPEN_PUSH_CLOSE_EVENT:
	case OPEN_PUSH_CLOSE_WORK:
		slCloseEvent(e);
		break;
	case OPEN_PUSH_RETURN_WORK:
		slReturnWork(w);
		break;
	default:
		break;
	}

	const uint32_t after_count = _places_find(address, after);
	uint32_t *place = NULL;
	uint32_t new_places = 0;

	for (uint32_t i = 0; (i < after_count) && (i < OPEN_PLACES_MAX); i++) {
		if (!_place_known(after[i], before, before_count)) {
			place = after[i];
			new_places++;
		}
	}

	const uint16_t count_after = works ? WorkCount : EventCount;

	printf("PUSH push %s; count %04X -> ", _push_names[kind], (unsigned int)count);
	if ((new_places == 1) && (after_count <= OPEN_PLACES_MAX)) {
		const uint32_t *array = works ? (const uint32_t *)_remain_work : (const uint32_t *)_remain_event;

		printf("%s[%ld]", works ? "RemainWork" : "RemainEvent", (long)(place - array));
	} else {
		printf("%s", (new_places == 0) ? "none" : "many");
	}
	printf("; %04X\n", (unsigned int)count_after);
}

/* ---------------------------------------------------------------- main */

int
main(void)
{
	slInitSystem(OPEN_TV_320X224, NULL, OPEN_FRAMES);

	for (uint32_t i = 0; i < OPEN_WARM_UP; i++) {
		slSynch();
	}

	/* The record's parts, in its order */
	uint32_t n = 1;

	_part_empty_run(n++);
	_part_init_writes(n++);
	_part_get_work(n++);
	_part_get_return_event(n++);
	_part_return_event_works(n++);
	_part_return_event_twice(n++);
	_part_return_event_listed(n++);
	_part_return_work_twice(n++);
	_part_set_next_entry(n++);
	_part_set_next_none(n++);
	_part_set_next_unlisted(n++);
	_part_set_next_unlisted_linked(n++);
	_part_set_next_last(n++);
	_part_close_one_place(n++, false);
	_part_close_one_place(n++, true);
	_part_ffff(n++, OPEN_SET_EVENT);
	_part_ffff(n++, OPEN_SET_EVENT_NEXT);
	_part_ffff(n++, OPEN_GET_EVENT);
	_part_ffff(n++, OPEN_GET_WORK);
	_part_ffff(n++, OPEN_RETURN_EVENT);
	_part_ffff(n++, OPEN_RETURN_WORK);
	_part_ffff(n++, OPEN_CLOSE_EVENT);

	for (uint32_t c = 0; c < OPEN_PUSH_COUNTS; c++) {
		for (uint32_t k = 0; k < OPEN_PUSH_KINDS; k++) {
			_push((open_push_t)k, _push_counts[c]);
		}
	}

	printf("OPEN done\n");

	while (true) {
		slSynch();
	}

	return 0;
}
