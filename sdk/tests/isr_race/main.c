/**
 *    Name:         main.c
 *    Description:  The test program of #761, #762, #781 and #805: a setter racing the interrupt that reads what it
 *                  sets, and a reader racing the interrupt that sets what it reads.
 *                  TEST_DISC chooses the disc. The timer disc (#761) calls an SCU timer's setter with a new handler at
 *                  every point of a line after a fire of the timer, so that the next fire lands inside the setter: no
 *                  first call may go to the handler from before. The callback disc (#762) sets a callback_t in
 *                  a loop, two pairs in turn, while an FRT interrupt every few hundred cycles calls it: no call may
 *                  see one pair's handler with the other's work. Then (#805) the program calls the slot in a loop
 *                  with SR's mask at an interrupt's level while the FRT, above it, sets the other pair at each fire:
 *                  no call may mix them either. The dual disc (#781) sets a callback_t from the
 *                  slave with callback_shared_set, two pairs in turn, while an FRT interrupt of the master calls it
 *                  with callback_shared_call, and adds callbacks to a list from the slave while the master's interrupt
 *                  takes them (callback_list_shared_*): no call may see a mixed or a stale pair, no added callback
 *                  may be lost. Each disc runs, beside Janus's setter, the setter as it was
 *                  before its issue, copied here (callback_call before #805, for the call cases): the control,
 *                  which must miss. sdk/tests/isr_race.py reads what the discs write to their debug port.
 *    Version:      0.4.0
 *    Created:      14-12-2026
 *    Modified:     15-12-2026 (0.4.0: the callback disc's call cases, a higher interrupt setting the slot a call
 *                  reads, #805)
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdint.h>
#include <stdio.h>

//ok, 14-12-2026
/* The discs (CMakeLists.txt) */
#define TEST_DISC_TIMER    (1) /* scu_timer_t0_set and scu_timer_t1_set against a timer already waiting */
#define TEST_DISC_CALLBACK (2) /* callback_set in a loop against a fast interrupt, and callback_call against one (#805) */
#define TEST_DISC_DUAL     (3) /* callback_shared_set on the slave against the master's interrupt (#781) */

#ifndef TEST_DISC
#error "TEST_DISC is not set: CMakeLists.txt gives each disc one"
#endif

/* The byte port the native emulator's --mednafen-debug writes to a file (sdk/tests/isr_setters/main.c's) */
#define MEDNAFEN_DEBUG_PORT (0x22100001UL)
/* The longest line a disc prints */
#define LINE_SIZE (128)

/* The timer disc. Timer 1 counts T1S dots down from each line's H-blank-in and fires at 0, every line while T1MD's
 * bit 8 is 0, as scu_timer_enable leaves it (SCU User's Manual, Figure 3.19, p. 55; Figure 1.16, p. 11); a count of 0
 * is 512 (the SCU bulletin, item 31), so any other count fires within the line */
#define T1S_DOTS (0x80)
/* Timer 0 matches when its line count, one more at each H-blank-in, equals T0C (Figure 3.18, p. 55), so T0C set to the
 * line after a match fires a line later, as timer 1 does: each attempt waits for a match at one line and moves T0C to
 * the next. The lines go from T0C_FIRST to T0C_LAST, two an attempt, inside the field's 263.
 *? The console's timer 0 with T0C moved during the field is not measured: the native counts so (_scuTimer0Check), and
 *? a timer that didn't come a line later would leave the control with no hit, which isr_race.py fails */
#define T0C_FIRST (16)
#define T0C_LAST  (200)
#define T0C_STEP  (2)
/* An IST write: a 1 keeps a bit, a 0 resets it (Table 3.8, p. 59) */
#define IST_KEEP_ALL (0xFFFFFFFFUL)
/* How many reads of IST, or of which handler came first, before the disc gives up: more than a field's worth, timer
 * 0's longest wait */
#define POLL_LIMIT (1000000UL)
/* The setter's calls a case makes, and the turns of _spin each one waits after a fire: one more than the call before,
 * up to SPIN_SPAN and again from 0. SPIN_SPAN turns are more than a line (a turn some 8 cycles, a line some 1700:
 * timer 1's two windows came 106 turns apart, 14-12-2026), so that a fire lands inside the old order's window,
 * between its unmask and its store, in some calls; each wait is tried twice */
#define ATTEMPTS  (512UL)
#define SPIN_SPAN (256UL)

/* The callback disc. The FRT counts at the CPU's clock / 8 (cpu_frt_init) and its handler sets the count back to 0,
 * so compare match A comes FRT_PERIOD counts after each handler: about 320 cycles, against the loop's few dozen a set */
#define FRT_PERIOD (40)
/* The interrupt's level, above the main loop's mask of 0 (sdk/tests/isr_setters/main.c's MODULE_PRIORITY) */
#define FRT_PRIORITY (8)
/* The pairs of sets each case makes */
#define RACE_SETS (100000UL)
/* The loop waits (i & SPIN_MASK) turns after each set, so that the sets don't keep one phase against the FRT */
#define SPIN_MASK (7UL)
/* The call cases (#805): the program's SR mask while it calls the slot. A callback_call runs inside an interrupt
 * handler with the mask at that interrupt's level, which the SH-2 copies to SR's I3-I0 when it takes the interrupt
 * (SH7604 hardware manual, 5.4.1, step 6, p. 97); any level under FRT_PRIORITY lets the FRT come between the call's
 * loads */
#define READER_LEVEL (4)
/* The calls each call case makes */
#define CALL_CALLS (200000UL)

static void
_print(const char *text)
{
	while (*text != '\0') {
		*(volatile uint8_t *)MEDNAFEN_DEBUG_PORT = (uint8_t)*text++;
	}
}

#if TEST_DISC == TEST_DISC_TIMER
/* Which handler the interrupt called first since the setter */
#define FIRST_NONE (0)
#define FIRST_OLD  (1)
#define FIRST_NEW  (2)
/* No attempt gave the old handler the first call */
#define NO_HIT (0xFFFFFFFFUL)

typedef struct timer_case {
	const char *name;
	void (*set)(scu_timer_ihr_t ihr);
	scu_ic_interrupt_t vector;
	scu_ic_mask_t mask;
	uint32_t ist;
	bool timer_1;
} timer_case_t;

static void _t0_set_before_761(scu_timer_ihr_t ihr);
static void _t1_set_before_761(scu_timer_ihr_t ihr);

static const timer_case_t _timer_cases[] = {
	{ "t0_before", _t0_set_before_761, SCU_IC_INTERRUPT_TIMER_0, SCU_IC_MASK_TIMER_0, SCU_IC_IST_TIMER_0, false },
	{ "t0",        scu_timer_t0_set,   SCU_IC_INTERRUPT_TIMER_0, SCU_IC_MASK_TIMER_0, SCU_IC_IST_TIMER_0, false },
	{ "t1_before", _t1_set_before_761, SCU_IC_INTERRUPT_TIMER_1, SCU_IC_MASK_TIMER_1, SCU_IC_IST_TIMER_1, true },
	{ "t1",        scu_timer_t1_set,   SCU_IC_INTERRUPT_TIMER_1, SCU_IC_MASK_TIMER_1, SCU_IC_IST_TIMER_1, true }
};

#define TIMER_CASE_COUNT (sizeof(_timer_cases) / sizeof(_timer_cases[0]))

static volatile uint32_t _first;

static void
_old_ihr(void)
{
	if (_first == FIRST_NONE) {
		_first = FIRST_OLD;
	}
}

static void
_new_ihr(void)
{
	if (_first == FIRST_NONE) {
		_first = FIRST_NEW;
	}
}

/* scu_timer_t0_set and t1_set before #761, the control: the unmask before the handler's store */
static void
_timer_set_before_761(scu_ic_interrupt_t vector, scu_ic_mask_t mask, scu_timer_ihr_t ihr)
{
	scu_ic_mask_chg(SCU_IC_MASK_ALL, mask);

	if (ihr != NULL) {
		scu_ic_mask_chg(~mask, SCU_IC_MASK_NONE);
	}

	scu_ic_ihr_set(vector, ihr);
}

static void
_t0_set_before_761(scu_timer_ihr_t ihr)
{
	_timer_set_before_761(SCU_IC_INTERRUPT_TIMER_0, SCU_IC_MASK_TIMER_0, ihr);
}

static void
_t1_set_before_761(scu_timer_ihr_t ihr)
{
	_timer_set_before_761(SCU_IC_INTERRUPT_TIMER_1, SCU_IC_MASK_TIMER_1, ihr);
}

/* The timer stopped, masked, with no handler and its status bit reset */
static void
_timer_stop(const timer_case_t *c)
{
	scu_timer_disable();
	scu_ic_mask_chg(SCU_IC_MASK_ALL, c->mask);
	scu_ic_ihr_set(c->vector, NULL);
	scu_ic_status_set((scu_ic_status_reg_t)(IST_KEEP_ALL & ~c->ist));
}

static void
_spin(uint32_t turns)
{
	for (volatile uint32_t n = turns; n != 0; n--) {
	}
}

/* Whether the timer's IST bit rose before POLL_LIMIT reads */
static bool
_ist_wait(uint32_t ist)
{
	for (uint32_t polls = 0; polls < POLL_LIMIT; polls++) {
		if ((scu_ic_status_get() & ist) != 0) {
			return true;
		}
	}

	return false;
}

/* ATTEMPTS calls of the setter, each at its own wait after a fire, so that the next fire lands at every point of the
 * setter. Before #761 a fire between its unmask and its store went to the handler from
 * before. One already waiting at the call does not: the BIOS's unmask resets the IST bit of what it unmasks (BIOS
 * 1.01a on the native, 14-12-2026: the bit read 0 after scu_ic_mask_chg with SR's mask at 15, where nothing could
 * take the interrupt), so the first call is a later fire's whichever the order */
static void
_timer_case(const timer_case_t *c)
{
	char line[LINE_SIZE];
	uint32_t old_first = 0;
	uint32_t none = 0;
	uint32_t timeouts = 0;
	uint32_t hit_first = NO_HIT;
	uint32_t hit_last = NO_HIT;
	uint16_t t0c = T0C_FIRST;

	_timer_stop(c);

	if (c->timer_1) {
		scu_timer_t1_value_set(T1S_DOTS);
	}

	scu_timer_enable();

	for (uint32_t a = 0; a < ATTEMPTS; a++) {
		/* Masked, with the handler from before: nothing reaches it but a setter's race */
		scu_ic_mask_chg(SCU_IC_MASK_ALL, c->mask);
		scu_ic_ihr_set(c->vector, _old_ihr);
		_first = FIRST_NONE;

		if (!c->timer_1) {
			scu_timer_t0_value_set(t0c);
		}

		scu_ic_status_set((scu_ic_status_reg_t)(IST_KEEP_ALL & ~c->ist));

		/* A fire, masked: the phase the attempt starts from. The next comes a line later */
		if (!_ist_wait(c->ist)) {
			timeouts++;

			continue;
		}

		if (!c->timer_1) {
			scu_timer_t0_value_set(t0c + 1);

			t0c = ((t0c + T0C_STEP + 1) > T0C_LAST) ? T0C_FIRST : (t0c + T0C_STEP);
		}

		_spin(a % SPIN_SPAN);

		c->set(_new_ihr);

		for (uint32_t polls = 0; (_first == FIRST_NONE) && (polls < POLL_LIMIT); polls++) {
		}

		if (_first == FIRST_OLD) {
			old_first++;

			if (hit_first == NO_HIT) {
				hit_first = a;
			}

			hit_last = a;
		} else if (_first == FIRST_NONE) {
			none++;
		}
	}

	_timer_stop(c);

	if (hit_first == NO_HIT) {
		snprintf(line, sizeof(line), "case %s attempts=%lu old_first=%lu none=%lu timeouts=%lu hits=none\n", c->name,
		    (unsigned long)ATTEMPTS, (unsigned long)old_first, (unsigned long)none, (unsigned long)timeouts);
	} else {
		snprintf(line, sizeof(line), "case %s attempts=%lu old_first=%lu none=%lu timeouts=%lu hits=%lu-%lu\n",
		    c->name, (unsigned long)ATTEMPTS, (unsigned long)old_first, (unsigned long)none, (unsigned long)timeouts,
		    (unsigned long)hit_first, (unsigned long)hit_last);
	}

	_print(line);
}
#elif TEST_DISC == TEST_DISC_CALLBACK
typedef void (*callback_setter_t)(callback_t *callback, callback_handler_t handler, void *work);

typedef struct race_case {
	const char *name;
	callback_setter_t set;
} race_case_t;

static void _callback_set_before_762(callback_t *callback, callback_handler_t handler, void *work);

static const race_case_t _race_cases[] = {
	{ "before",       _callback_set_before_762 },
	{ "callback_set", callback_set }
};

#define RACE_CASE_COUNT (sizeof(_race_cases) / sizeof(_race_cases[0]))

typedef void (*callback_caller_t)(const callback_t *callback);

typedef struct call_case {
	const char *name;
	callback_caller_t call;
} call_case_t;

static void _callback_call_before_805(const callback_t *callback);
static void _callback_call_library(const callback_t *callback);

static const call_case_t _call_cases[] = {
	{ "call_before", _callback_call_before_805 },
	{ "call",        _callback_call_library }
};

#define CALL_CASE_COUNT (sizeof(_call_cases) / sizeof(_call_cases[0]))

/* The slot the interrupt calls, and the two works: their addresses tell the pairs apart */
static callback_t _slot;
static uint32_t _work_a;
static uint32_t _work_b;

static volatile uint32_t _calls;
static volatile uint32_t _mixed;
/* The FRT's sets in a call case */
static volatile uint32_t _sets;

static void
_handler_a(void *work)
{
	_calls++;

	if (work != &_work_a) {
		_mixed++;
	}
}

static void
_handler_b(void *work)
{
	_calls++;

	if (work != &_work_b) {
		_mixed++;
	}
}

/* callback_set before #762, the control: two stores an interrupt can come between, with #741's barrier after */
static void
_callback_set_before_762(callback_t *callback, callback_handler_t handler, void *work)
{
	callback->handler = handler;
	callback->work = work;

	__compiler_membar();
}

static void
_frt_ihr(void)
{
	callback_call(&_slot);

	cpu_frt_count_set(0);
}

static void
_spin(uint32_t turns)
{
	for (volatile uint32_t n = turns; n != 0; n--) {
	}
}

static void
_race_case(const race_case_t *c)
{
	char line[LINE_SIZE];

	c->set(&_slot, _handler_a, &_work_a);

	_calls = 0;
	_mixed = 0;

	cpu_frt_count_set(0);
	cpu_frt_oca_set(FRT_PERIOD, _frt_ihr);

	for (uint32_t i = 0; i < RACE_SETS; i++) {
		c->set(&_slot, _handler_b, &_work_b);
		_spin(i & SPIN_MASK);
		c->set(&_slot, _handler_a, &_work_a);
		_spin((i >> 3) & SPIN_MASK);
	}

	cpu_frt_oca_clear();

	snprintf(line, sizeof(line), "race %s sets=%lu calls=%lu mixed=%lu\n", c->name, (unsigned long)(2 * RACE_SETS),
	    (unsigned long)_calls, (unsigned long)_mixed);
	_print(line);
}

/* callback_call before #805, the control: the handler and the work with two plain loads, which the FRT can come
 * between */
static void
_callback_call_before_805(const callback_t *callback)
{
	callback->handler(callback->work);
}

static void
_callback_call_library(const callback_t *callback)
{
	callback_call(callback);
}

/* The call cases' interrupt: the other pair at each fire, with the library's setter (#762's, right against this
 * CPU's interrupts) */
static void
_frt_set_ihr(void)
{
	if ((_sets & 1) == 0) {
		callback_set(&_slot, _handler_b, &_work_b);
	} else {
		callback_set(&_slot, _handler_a, &_work_a);
	}

	_sets++;

	cpu_frt_count_set(0);
}

static void
_call_case(const call_case_t *c)
{
	char line[LINE_SIZE];

	callback_set(&_slot, _handler_a, &_work_a);

	_calls = 0;
	_mixed = 0;
	_sets = 0;

	const uint8_t sr_mask = cpu_intc_mask_get();

	cpu_intc_mask_set(READER_LEVEL);

	cpu_frt_count_set(0);
	cpu_frt_oca_set(FRT_PERIOD, _frt_set_ihr);

	for (uint32_t i = 0; i < CALL_CALLS; i++) {
		c->call(&_slot);
		_spin(i & SPIN_MASK);
	}

	cpu_frt_oca_clear();

	cpu_intc_mask_set(sr_mask);

	snprintf(line, sizeof(line), "call %s calls=%lu sets=%lu mixed=%lu\n", c->name, (unsigned long)_calls,
	    (unsigned long)_sets, (unsigned long)_mixed);
	_print(line);
}
#elif TEST_DISC == TEST_DISC_DUAL
/* The works the slave cycles through; set g uses _works[g % RING], so a work's index tells a set's generation modulo
 * RING and its parity tells which handler it belongs to (RING even) */
#define RING (1024UL)
/* The sets the slave makes in a case */
#define DUAL_SETS (100000UL)
/* The master's polls of the slave's flags before it gives up: far more than the slave takes to answer (as
 * sdk/tests/atomics' WAIT_POLLS) */
#define WAIT_POLLS (0x00400000UL)
/* The list's slots */
#define LIST_SLOTS (4UL)
/* The callbacks the slave adds in a list case */
#define LIST_ADDS (20000UL)
/* How many scans of the list the control's add makes before it gives up on an add: the slave's cache can keep a slot
 * it set as taken after the master cleared it, and then no scan finds one; a few, so that such a case still ends in
 * well under a second */
#define ADD_TRIES (64UL)
/* SR's interrupt mask that holds off every interrupt but the NMI (SH7604 hardware manual, the status register's
 * I3-I0, 2.1.2, p. 16): the controls' setter, as callback-list.c's MASK_ALL */
#define MASK_ALL (15)

/* Shared state between the master and the slave: every one uncached, as sdk/tests/atomics' _slave_done, so that
 * neither side's cache keeps a stale value */
static volatile uint32_t _case_index __uncached;
static volatile uint32_t _slave_started __uncached;
static volatile uint32_t _slave_done __uncached;
/* The generation of the slave's last finished set */
static volatile uint32_t _done_gen __uncached;
/* Adds the slave finished */
static volatile uint32_t _list_added __uncached;
/* Calls the master's list handler made */
static volatile uint32_t _list_called __uncached;
/* Adds the slave gave up */
static volatile uint32_t _list_gave_up __uncached;

/* The slot and the list storage: plain statics, the library is what must reach them correctly */
static callback_t _slot;
static callback_t _list_slots[LIST_SLOTS];
static callback_list_t _list;
static uint32_t _works[RING];
static uint32_t _list_work;

/* Master-only counters */
static volatile uint32_t _calls;
static volatile uint32_t _mixed;
static volatile uint32_t _stale;
static volatile uint32_t _isr_done;

typedef void (*dual_setter_t)(callback_t *callback, callback_handler_t handler, void *work);
typedef void (*dual_caller_t)(const callback_t *callback);

typedef struct dual_case {
	const char *name;
	dual_setter_t set;
	dual_caller_t call;
} dual_case_t;

typedef bool (*list_adder_t)(callback_list_t *list, callback_handler_t handler, void *work);
typedef void (*list_taker_t)(callback_list_t *list);

typedef struct list_case {
	const char *name;
	list_adder_t add;
	list_taker_t take;
	bool waits_for_room;	/* Janus's add asserts on a full list: the slave adds only when one is free */
} list_case_t;

static void _dual_set_before_781(callback_t *callback, callback_handler_t handler, void *work);
static void _dual_call_before_781(const callback_t *callback);
static void _dual_call_through(const callback_t *callback);
static bool _list_add_before_781(callback_list_t *list, callback_handler_t handler, void *work);
static void _list_take_before_781(callback_list_t *list);
static bool _list_add_library(callback_list_t *list, callback_handler_t handler, void *work);
static void _list_take_library(callback_list_t *list);

/* "before" is #762's code on both sides, which the master's cache keeps stale (callback_set and callback_call, for a
 * slot one CPU sets and reads, are still that code); "through" reads memory but without the lock, which mixes pairs;
 * "library" is Janus's for a slot both CPUs touch */
static const dual_case_t _dual_cases[] = {
	{ "before",  _dual_set_before_781, _dual_call_before_781 },
	{ "through", _dual_set_before_781, _dual_call_through },
	{ "library", callback_shared_set,  callback_shared_call }
};

#define DUAL_CASE_COUNT (sizeof(_dual_cases) / sizeof(_dual_cases[0]))

/* "list_before" is the add and the process and clear as they were, with #762's setter; "list" is Janus's */
static const list_case_t _list_cases[] = {
	{ "list_before", _list_add_before_781, _list_take_before_781, false },
	{ "list",        _list_add_library,    _list_take_library,    true }
};

#define LIST_CASE_COUNT (sizeof(_list_cases) / sizeof(_list_cases[0]))

/* callback_set as #762 left it, before #781, the control: the two stores with SR's mask at 15, which masks only the
 * interrupts of the CPU that sets */
static void
_dual_set_before_781(callback_t *callback, callback_handler_t handler, void *work)
{
	const uint8_t sr_mask = cpu_intc_mask_get();

	cpu_intc_mask_set(MASK_ALL);

	callback->handler = handler;
	callback->work = work;

	cpu_intc_mask_set(sr_mask);
}

/* callback_call before #781, the control: two plain, cached reads */
static void
_dual_call_before_781(const callback_t *callback)
{
	callback->handler(callback->work);
}

/* The two reads through the slot's cache-through address, no lock: the master sees the slave's stores, but its two
 * reads can still come on either side of one of the slave's sets */
static void
_dual_call_through(const callback_t *callback)
{
	const volatile callback_t * const s = (const volatile callback_t *)(CPU_CACHE_THROUGH | (uintptr_t)callback);
	const callback_handler_t handler = s->handler;
	void * const work = s->work;

	handler(work);
}

/* The slot's free value: a slot is free when its handler is the one callback_init stores, which is not exported, so
 * the disc reads it from a slot it just initialised */
static callback_handler_t _free_handler;

/* callback_list_callback_add before #781, the control: scan for the slot whose handler is the free value (plain
 * reads), then set it with _dual_set_before_781; returns true when it found one (the library asserts instead) */
static bool
_list_add_before_781(callback_list_t *list, callback_handler_t handler, void *work)
{
	for (uint32_t i = 0; i < LIST_SLOTS; i++) {
		if (list->callbacks[i].handler == _free_handler) {
			_dual_set_before_781(&list->callbacks[i], handler, work);

			return true;
		}
	}

	return false;
}

/* callback_list_process and then callback_list_clear before #781 (vdp_sync.c's V-blank took its list so), the
 * control: call each slot's handler with plain reads, then reset each slot to the free value with
 * _dual_set_before_781 */
static void
_list_take_before_781(callback_list_t *list)
{
	for (uint32_t i = 0; i < LIST_SLOTS; i++) {
		list->callbacks[i].handler(list->callbacks[i].work);
	}

	for (uint32_t i = 0; i < LIST_SLOTS; i++) {
		_dual_set_before_781(&list->callbacks[i], _free_handler, NULL);
	}
}

/* Janus's add for a list both CPUs touch, called only when the list has room (waits_for_room): it asserts on a full
 * list */
static bool
_list_add_library(callback_list_t *list, callback_handler_t handler, void *work)
{
	return (callback_list_shared_callback_add(list, handler, work) >= 0);
}

/* Janus's take for a list both CPUs touch: each slot read and cleared in one hold of the lock and called after it, so
 * a slot the slave adds is either called now or kept for the next take */
static void
_list_take_library(callback_list_t *list)
{
	callback_list_shared_process_clear(list);
}

/* The slave's spin, as the other discs each have their own */
static void
_spin(uint32_t turns)
{
	for (volatile uint32_t n = turns; n != 0; n--) {
	}
}

/* The check both slot handlers share: parity tells which handler the work belongs to, and the pair's generation is
 * stale when it is older than the set the slave had finished before the interrupt read it */
static void
_dual_check(void *work, uint32_t parity)
{
	_calls++;

	uint32_t i = (uint32_t)((uint32_t *)work - _works);

	if ((i & 1) != parity) {
		_mixed++;
	}

	if (((i - (_isr_done % RING)) % RING) >= (RING / 2)) {
		_stale++;
	}
}

static void
_dual_handler_a(void *work)
{
	_dual_check(work, 0);
}

static void
_dual_handler_b(void *work)
{
	_dual_check(work, 1);
}

/* The master's FRT handler for slot cases: record the generation the slave had finished, then call the slot */
static const dual_case_t *_isr_case;

static void
_dual_frt_ihr(void)
{
	_isr_done = _done_gen;
	_isr_case->call(&_slot);
	cpu_frt_count_set(0);
}

/* The list handler: the work must be _list_work */
static void
_list_handler(void *work)
{
	_list_called++;

	if (work != &_list_work) {
		_mixed++;
	}
}

/* The master's FRT handler for list cases */
static const list_case_t *_isr_list;

static void
_list_frt_ihr(void)
{
	_isr_list->take(&_list);
	cpu_frt_count_set(0);
}

/* The slave's entry: run the case _case_index names, then signal _slave_done */
static void
_slave_entry(void)
{
	_slave_started = 1;

	if (_case_index < DUAL_CASE_COUNT) {
		const dual_case_t * const c = &_dual_cases[_case_index];

		for (uint32_t g = 1; g <= DUAL_SETS; g++) {
			c->set(&_slot, ((g & 1) == 0) ? _dual_handler_a : _dual_handler_b, &_works[g % RING]);
			_done_gen = g;
			_spin(g & SPIN_MASK);
		}
	} else {
		const list_case_t * const c = &_list_cases[_case_index - DUAL_CASE_COUNT];

		for (uint32_t n = 0; n < LIST_ADDS; n++) {
			bool added = false;

			if (c->waits_for_room) {
				/* Every add not yet called holds a slot: a call is counted after its slot was cleared, so fewer
				 * than LIST_SLOTS of them leave one free. A lost add holds its count for good, and the wait gives
				 * up rather than call the add on a full list */
				uint32_t w = 0;

				while (((_list_added - _list_called) >= LIST_SLOTS) && (w < WAIT_POLLS)) {
					w++;
				}

				if ((_list_added - _list_called) < LIST_SLOTS) {
					added = c->add(&_list, _list_handler, &_list_work);
				}
			} else {
				for (uint32_t t = 0; (t < ADD_TRIES) && !added; t++) {
					added = c->add(&_list, _list_handler, &_list_work);
				}
			}

			if (!added) {
				_list_gave_up++;
			} else {
				_list_added++;
			}

			_spin(n & SPIN_MASK);
		}
	}

	_slave_done = 1;
}

/* Waits for the slave to say it is done, at most WAIT_POLLS reads: 1 when it never did */
static uint32_t
_slave_wait(void)
{
	for (uint32_t p = 0; p < WAIT_POLLS; p++) {
		if (_slave_done != 0) {
			return 0;
		}
	}

	return 1;
}

/* One slot case: the slave sets the slot in a loop, the master's FRT interrupt calls it */
static void
_dual_case(const dual_case_t *c)
{
	char line[LINE_SIZE];

	_calls = _mixed = _stale = 0;
	_done_gen = 0;
	c->set(&_slot, _dual_handler_a, &_works[0]);
	_isr_case = c;
	_case_index = (uint32_t)(c - _dual_cases);
	_slave_started = 0;
	_slave_done = 0;

	cpu_frt_count_set(0);
	cpu_frt_oca_set(FRT_PERIOD, _dual_frt_ihr);

	cpu_dual_slave_notify();

	const uint32_t timeout = _slave_wait();

	cpu_frt_oca_clear();

	snprintf(line, sizeof(line), "dual %s sets=%lu calls=%lu mixed=%lu stale=%lu timeout=%lu\n", c->name,
	    (unsigned long)DUAL_SETS, (unsigned long)_calls, (unsigned long)_mixed, (unsigned long)_stale,
	    (unsigned long)timeout);
	_print(line);
}

/* One list case: the slave adds callbacks to the list, the master's FRT interrupt takes them */
static void
_list_case(const list_case_t *c)
{
	char line[LINE_SIZE];

	/* Read the free handler from a slot callback_init just stored */
	callback_t probe;

	callback_init(&probe);
	_free_handler = probe.handler;

	callback_list_init(&_list, _list_slots, LIST_SLOTS);
	_list_added = _list_called = _list_gave_up = 0;
	_mixed = 0;
	_isr_list = c;
	_case_index = DUAL_CASE_COUNT + (uint32_t)(c - _list_cases);
	_slave_started = 0;
	_slave_done = 0;

	cpu_frt_count_set(0);
	cpu_frt_oca_set(FRT_PERIOD, _list_frt_ihr);

	cpu_dual_slave_notify();

	const uint32_t timeout = _slave_wait();

	cpu_frt_oca_clear();

	/* One last take with the FRT off, for what the slave added after the interrupt's last take */
	c->take(&_list);

	snprintf(line, sizeof(line), "list %s adds=%lu added=%lu called=%lu gave_up=%lu mixed=%lu timeout=%lu\n",
	    c->name, (unsigned long)LIST_ADDS, (unsigned long)_list_added, (unsigned long)_list_called,
	    (unsigned long)_list_gave_up, (unsigned long)_mixed, (unsigned long)timeout);
	_print(line);
}
#else
#error "TEST_DISC is not one of the discs"
#endif

int
main(void)
{
	vdp2_sync();
	vdp2_sync_wait();

#if TEST_DISC == TEST_DISC_TIMER
	for (uint32_t i = 0; i < TIMER_CASE_COUNT; i++) {
		_timer_case(&_timer_cases[i]);
	}
#elif TEST_DISC == TEST_DISC_CALLBACK
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_frt_interrupt_priority_set(FRT_PRIORITY);

	for (uint32_t i = 0; i < RACE_CASE_COUNT; i++) {
		_race_case(&_race_cases[i]);
	}

	for (uint32_t i = 0; i < CALL_CASE_COUNT; i++) {
		_call_case(&_call_cases[i]);
	}
#else
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_frt_interrupt_priority_set(FRT_PRIORITY);
	cpu_dual_slave_set(_slave_entry);

	for (uint32_t i = 0; i < DUAL_CASE_COUNT; i++) {
		_dual_case(&_dual_cases[i]);
	}

	for (uint32_t i = 0; i < LIST_CASE_COUNT; i++) {
		_list_case(&_list_cases[i]);
	}
#endif

	_print("done\n");

	while (true) {
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_240);

	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));

	vdp2_tvmd_display_set();
}
