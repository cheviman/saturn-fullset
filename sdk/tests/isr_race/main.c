/**
 *    Name:         main.c
 *    Description:  The test program of #761 and #762: a setter racing the interrupt that reads what it sets.
 *                  TEST_DISC chooses the disc. The timer disc (#761) calls an SCU timer's setter with a new handler at
 *                  every point of a line after a fire of the timer, so that the next fire lands inside the setter: no
 *                  first call may go to the handler from before. The callback disc (#762) sets a callback_t in
 *                  a loop, two pairs in turn, while an FRT interrupt every few hundred cycles calls it: no call may
 *                  see one pair's handler with the other's work. Each disc runs, beside Janus's setter, the setter as
 *                  it was before its issue, copied here: the control, which must miss. sdk/tests/isr_race.py reads
 *                  what the discs write to their debug port.
 *    Version:      0.1.0
 *    Created:      14-12-2026
 *    Modified:     14-12-2026
 *    Author:       Sebastian Toyos
 */

#include <janus.h>

#include <stdint.h>
#include <stdio.h>

//ok, 14-12-2026
/* The discs (CMakeLists.txt) */
#define TEST_DISC_TIMER    (1) /* scu_timer_t0_set and scu_timer_t1_set against a timer already waiting */
#define TEST_DISC_CALLBACK (2) /* callback_set in a loop against a fast interrupt */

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

/* The slot the interrupt calls, and the two works: their addresses tell the pairs apart */
static callback_t _slot;
static uint32_t _work_a;
static uint32_t _work_b;

static volatile uint32_t _calls;
static volatile uint32_t _mixed;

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
#else
	cpu_frt_init(CPU_FRT_CLOCK_DIV_8);
	cpu_frt_interrupt_priority_set(FRT_PRIORITY);

	for (uint32_t i = 0; i < RACE_CASE_COUNT; i++) {
		_race_case(&_race_cases[i]);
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
