/**
 *    Name:         main.c
 *    Description:  libsgl's events and work memory against spec/sgl/event.md (#16): one disc per scenario of
 *                  event.md's records, each the records' control program (slInitSystem, 8 frames, the case, more
 *                  frames) around one case, which prints the lists over the master's SCI; sgl_events.py reads
 *                  them from --sci-out and compares them with event.md.
 *    Version:      0.6.0
 *    Created:      29-11-2026
 *    Modified:     30-11-2026 (0.2.0: the lines on the screen too, for the console)
 *                  05-12-2026 (0.3.0: the master's vector table before slInitSystem and after the frames, #364)
 *                  07-12-2026 (0.4.0: TEST_JANUS_SERVICES, the on-chip vectors' control, #504)
 *                  08-12-2026 (0.5.0: TEST_S9_SOUND, slCloseEvent's guard where the console showed a second write,
 *                  #364)
 *                  09-12-2026 (0.5.1: the crash screen through Janus's sys_crash_screen_set, #583)
 *                  21-12-2026 (0.6.0: the screen is there again, slInitSystem's planes off first, #665)
 *    Author:       Sebastian Toyos
 *
 *    0.2.0: every line still goes out over the SCI as 0.1.0 printed it, and a copy stays in _store: the console
 *    has no serial link (#1-#3), so once the case is done the program shows the same lines on the screen with
 *    Janus's dbgio (NBG3, 40 columns by 28 rows in TV_320x224), a page every TEST_PAGE_FIELDS, round and round,
 *    for a photo of each. Every page's header has the FNV-1a of the stored bytes (the hash --frame-hashes and
 *    mic3d's dual use): one photo says whether the console printed the native's bytes, and the pages say where
 *    they differ. The screen comes after the last slSynch and the loop never calls it again: slSynch hands
 *    libsgl's copy of the VDP2 registers to Janus's shadow at the V-blank-in, which would cover dbgio's. The
 *    lists are done by then, so what the test measures is as in 0.1.0; what the screen writes (the font at
 *    VDP2 VRAM 0x7C000, the page at 0x7E000, color RAM's palette 127) is what sgl_events.py sets aside when it
 *    compares the control's dumps with s2's. s9 stops in its address error before the screen. Until 0.3.0 the native
 *    showed Janus's exception screen there and the console only its green back colour (30-11-2026, //? #348); since
 *    #364 libsgl leaves the BIOS's exception vectors, as SGL does, and the screen is the BIOS handler's.
 *
 *    0.3.0 (#364): the 128 longwords of the master's vector table (at VBR) are read before slInitSystem and again
 *    after the 8 frames, and "<scenario> frames vectors changed=" lists the vectors that differ (system.md, "The
 *    exception vectors": none). TEST_CRASH_SCREEN 1 asks for Janus's crash screen first (sys_crash_screen_set,
 *    #583): the vectors control, whose line must list the exceptions Janus writes.
 *
 *    0.4.0 (#504): TEST_JANUS_SERVICES 1 asks, right after slInitSystem and before anything is printed, for each of
 *    Janus's services that runs on one of the master's on-chip interrupts, with a handler that does nothing, and
 *    turns each off again: the slave's notice (FRT ICI), FRT's compare A (OCI) and overflow (OVI), the WDT's interval
 *    timer (ITI), the DIVU's overflow (OVFI), both DMAC channels' ends, and the SCI's four. Before #504 Janus's start
 *    wrote those 11 vectors itself; since then the service writes its own when asked, so this disc's line must list
 *    exactly those 11 (sgl_events.py's VECTORS_JANUS) where the others list none.
 *
 *    0.5.0 (#364): TEST_S9_SOUND 1 is s9 with the entry's links pointing into sound RAM, each link one byte past a
 *    longword, so both link writes take an address error there, where the console showed that a second write right
 *    after the one that errs goes out (sdk/tests/sh2_write_error 0.1.0, rows 10 and 12, con-r5 of 08-12-2026). It is
 *    not one of event.md's scenarios (its name is s9_sound): s9's own pointer, 0xA5A5A5A5, makes both writes through
 *    the 101 partition, which on the console reach no memory (row 13), so s9 can't tell whether the second write
 *    went out. Before closing it prints where the writes aim and what each would write; sgl_events.py reads sound
 *    RAM's dump: the first lands, the second must not.
 *
 *    0.6.0 (#665): since #345 dbgio stops on an assertion when the program's planes leave it no two timings of
 *    VRAM-B1, and slInitSystem's take them, so no disc drew its screen. The case is over by then, so the program
 *    takes every plane off the display and gives back every timing before it starts dbgio. TEST_SCREEN_OVER_PLANES 1
 *    starts it over them, the control: its text must have the assertion sgl_events.py looks for in the others.
 *
 *    Written from event.md's description of #306's probe, not from that probe (the spec side's, which this side
 *    doesn't read): before slInitSystem every byte of EventBuf and WorkBuf, the five list variables and every
 *    entry of RemainEvent and RemainWork get the A5 pattern (TEST_SCENARIO_FILL 0 leaves them: s0_nofill), so
 *    what a call writes shows; each pointer is printed as the index of its entry in EventBuf or WorkBuf. The
 *    names only, never an address: built against libsgl or against SGL, the same source reads the same lists.
 *
 *    A line is "<scenario> <step> <fields>". The fields (sgl_events.py's EXPECTED writes the same):
 *      state: top= last= now= ec= wc= re= rw= list= back= work= fn=   the variables, both stacks, and the list
 *             walked from EventTop along next (list, with each entry's work and function) and from EventLast
 *             along before (back)
 *      ret=      what the calls returned, in order
 *      run=      the log the event functions keep: each call's function, EventNow, EventNow->next and EventCount
 *      peek=     the first 16 bytes of an entry, or of its user bytes
 *    A list of numbers is written in runs: "a..b" for three or more in a row going up or down by one, "x*n" for
 *    the same thing two or more times; "-" is NULL, "A5" the pattern's pointer, "?XXXXXXXX" anything else.
 *
 *    TEST_SCENARIO is the scenario (CMakeLists.txt builds one disc for each). The case runs only while
 *    _test_switch.on is 1: sgl_events.py's control is the s2 disc with that byte set to 0, the same binary but
 *    that byte (event.md, "How these were measured").
 */

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>

#include <sgl.h>

#ifndef TEST_SCENARIO
#error "TEST_SCENARIO is set by CMakeLists.txt: the scenario of event.md's records"
#endif

#ifndef TEST_SCENARIO_FILL
#define TEST_SCENARIO_FILL	1
#endif

#ifndef TEST_CRASH_SCREEN
#define TEST_CRASH_SCREEN	0
#endif

#ifndef TEST_JANUS_SERVICES
#define TEST_JANUS_SERVICES	0
#endif

#ifndef TEST_S9_SOUND
#define TEST_S9_SOUND		0
#endif

#ifndef TEST_SCREEN_OVER_PLANES
#define TEST_SCREEN_OVER_PLANES	0
#endif

/* s9_sound (0.5.0): the two longwords the link writes aim at, in sound RAM through the cache-through partition
 * (SCU User's Manual, figure 1.5, p. 6: 0x25A00000), away from s9's 0x5A5A8; each write one byte past its longword,
 * where the console lands a longword write whole at the longword (sh2_write_error 0.1.0, rows 04, 10 and 12). */
#define TEST_S9_SOUND_FIRST	0x25A40000UL
#define TEST_S9_SOUND_SECOND	0x25A40010UL
#define TEST_S9_SOUND_OFF	1UL

/* The master's vector table: 128 longwords at VBR (SH7604 hardware manual, 4.1.3 and table 4.3, pp. 64-66). */
#define TEST_VECTORS		128

/* The records' control program (event.md, "How these were measured"): slInitSystem(TV_320x224, NULL, 1), then 8
 * frames before the case. */
#define TEST_TV_320X224		0x0000
#define TEST_FRAMES		1
#define TEST_WARM_UP		8

/* The pattern the probe writes before slInitSystem (event.md, "How these were measured"). */
#define TEST_FILL_BYTE		0xA5
#define TEST_FILL_HALF		0xA5A5
#define TEST_FILL_POINTER	0xA5A5A5A5UL

/* The bytes of an entry the records read (event.md: "the first 16 bytes"). */
#define TEST_PEEK_BYTES		16

/* s17's poll: "about four frames", counted here as four V-blank-ins of VDP2's TVSTAT, its VBLANK flag bit 3
 * (ST-058-R2, TVSTAT), so the program calls nothing while it waits. */
#define TEST_POLL_FRAMES	4
#define TEST_VDP2_TVSTAT	0x25F80004UL
#define TEST_TVSTAT_VBLANK	0x0008

/* s17: three slSynch between the poll and the run (event.md, "Who runs the list, and when"). */
#define TEST_SYNCHS		3

/* The probe's work area as event.md gives it ("MaxEvents 64, MaxWorks 256"), which libsgl's default work area
 * also has (workarea.c, SaturnRingLib's defaults): the arrays below are sized by it, and main stops if the work
 * area linked differs. */
#define TEST_MAX_EVENTS		64
#define TEST_MAX_WORKS		256

/* s7 sets two events more than MaxEvents, s8 takes two works more than MaxWorks (event.md: the 65th and 66th
 * calls, the 257th and 258th). */
#define TEST_PAST_FULL		2

/* The run's log: s7 runs 64 events, the most of any scenario. */
#define TEST_LOG_ENTRIES	80

/* The buffer one printed list is built in: 256 works of up to 10 characters. */
#define TEST_TEXT_BYTES		3072

/* The screen (0.2.0): the copy of every line printed, and the pages that show it. The longest scenario (s7) prints
 * about 1300 bytes; a store that fills shows how many bytes it lost. TV_320x224 gives 40 cells of 8 dots by 28;
 * the first row is the page's header, the rest the lines, cut every 40 characters. A page stays 8 s at 60 Hz,
 * as compress's pages do. */
#define TEST_VERSION		"0.6.0"
#define TEST_STORE_BYTES	6144
#define TEST_SCREEN_COLS	40
#define TEST_SCREEN_ROWS	28
#define TEST_HEADER_ROWS	1
#define TEST_PAGE_ROWS		(TEST_SCREEN_ROWS - TEST_HEADER_ROWS)
#define TEST_PAGE_FIELDS	480

/* FNV-1a, 32 bits (mic3d's dual.h, the native's --frame-hashes). */
#define TEST_FNV_OFFSET		0x811C9DC5UL
#define TEST_FNV_PRIME		0x01000193UL

/* The list variables: no header declares them (interface.json, #306), so a program declares them itself, as
 * SaturnRingLib does SynchConst. */
extern EVENT *EventTop;
extern EVENT *EventLast;
extern EVENT *EventNow;
extern uint16_t EventCount;
extern uint16_t WorkCount;

/* The case's switch: a marker sgl_events.py finds in the disc's image, then the byte it clears for the control.
 * Volatile, so the compiler reads it and keeps both. */
#define TEST_SWITCH_MARKER	"SGL-EVENTS-SWITCH"

static volatile const struct {
	char marker[sizeof(TEST_SWITCH_MARKER)];
	uint8_t on;
} _test_switch = { TEST_SWITCH_MARKER, 1 };

/* The scenario's name as event.md writes it: s0 ... s17, and s0_nofill without the pattern. */
#define TEST_STR(x)		#x
#define TEST_XSTR(x)		TEST_STR(x)
#if TEST_S9_SOUND
#define TEST_NAME		"s" TEST_XSTR(TEST_SCENARIO) "_sound"
#elif TEST_SCENARIO_FILL
#define TEST_NAME		"s" TEST_XSTR(TEST_SCENARIO)
#else
#define TEST_NAME		"s" TEST_XSTR(TEST_SCENARIO) "_nofill"
#endif

typedef struct {
	const char *id;
	EVENT *now;
	EVENT *next;
	uint16_t count;
} test_log_t;

static test_log_t _log[TEST_LOG_ENTRIES];
static uint32_t _log_count;
static char _text[TEST_TEXT_BYTES];

/* ---------------------------------------------------------------- the store (0.2.0) */

static char _store[TEST_STORE_BYTES];
static uint32_t _store_used;
static uint32_t _store_dropped;

/* printf, and the same bytes kept for the screen: the SCI gets the line as 0.1.0's printf gave it, the store what
 * fits. */
static void
_say(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	(void)vfprintf(stdout, fmt, ap);
	va_end(ap);

	const uint32_t room = TEST_STORE_BYTES - _store_used;

	va_start(ap, fmt);
	const int n = vsnprintf(_store + _store_used, room, fmt, ap);
	va_end(ap);

	if (n < 0) {
		return;
	}
	if ((uint32_t)n < room) {
		_store_used += (uint32_t)n;
	} else {
		_store_dropped += (uint32_t)n - (room - 1);
		_store_used = TEST_STORE_BYTES - 1;
	}
}

static uint32_t
_store_fnv(void)
{
	uint32_t h = TEST_FNV_OFFSET;

	for (uint32_t i = 0; i < _store_used; i++) {
		h ^= (uint8_t)_store[i];
		h *= TEST_FNV_PRIME;
	}

	return h;
}

/* ---------------------------------------------------------------- printing */

typedef enum {
	TEST_TOKEN_INDEX,
	TEST_TOKEN_TEXT
} test_token_kind_t;

typedef struct {
	test_token_kind_t kind;
	int32_t index;
	char text[12];
} test_token_t;

static test_token_t
_token_pointer(const void *p, const void *base, uint32_t size, uint32_t count)
{
	test_token_t t = { .kind = TEST_TOKEN_TEXT, .index = 0, .text = "" };
	const uintptr_t a = (uintptr_t)p;
	const uintptr_t b = (uintptr_t)base;

	if (p == NULL) {
		strcpy(t.text, "-");
	} else if (a == TEST_FILL_POINTER) {
		strcpy(t.text, "A5");
	} else if ((a >= b) && (a < (b + (size * count))) && (((a - b) % size) == 0)) {
		t.kind = TEST_TOKEN_INDEX;
		t.index = (int32_t)((a - b) / size);
	} else {
		snprintf(t.text, sizeof(t.text), "?%08lX", (unsigned long)a);
	}

	return t;
}

static test_token_t
_token_event(const EVENT *e)
{
	return _token_pointer(e, EventBuf, sizeof(EVENT), MaxEvents);
}

static test_token_t
_token_work(const WORK *w)
{
	return _token_pointer(w, WorkBuf, sizeof(WORK), MaxWorks);
}

static test_token_t
_token_text(const char *text)
{
	test_token_t t = { .kind = TEST_TOKEN_TEXT, .index = 0, .text = "" };

	snprintf(t.text, sizeof(t.text), "%s", text);

	return t;
}

static test_token_t
_token_hex4(uint16_t v)
{
	test_token_t t = { .kind = TEST_TOKEN_TEXT, .index = 0, .text = "" };

	snprintf(t.text, sizeof(t.text), "%04X", v);

	return t;
}

static void
_token_write(char **out, const test_token_t *t)
{
	if (t->kind == TEST_TOKEN_INDEX) {
		*out += sprintf(*out, "%ld", (long)t->index);
	} else {
		*out += sprintf(*out, "%s", t->text);
	}
}

static bool
_token_same(const test_token_t *a, const test_token_t *b)
{
	if (a->kind != b->kind) {
		return false;
	}
	return (a->kind == TEST_TOKEN_INDEX) ? (a->index == b->index) : (strcmp(a->text, b->text) == 0);
}

/* The runs of the header: "a..b" for three or more indices in a row by one, "x*n" for a repeat. */
static void
_runs_write(char **out, const test_token_t *tokens, uint32_t count)
{
	uint32_t i = 0;

	if (count == 0) {
		*out += sprintf(*out, "none");
		return;
	}

	while (i < count) {
		if (i > 0) {
			*(*out)++ = ',';
		}

		uint32_t same = 1;
		while (((i + same) < count) && _token_same(&tokens[i], &tokens[i + same])) {
			same++;
		}
		if (same >= 2) {
			_token_write(out, &tokens[i]);
			*out += sprintf(*out, "*%lu", (unsigned long)same);
			i += same;
			continue;
		}

		uint32_t step = 1;
		if ((tokens[i].kind == TEST_TOKEN_INDEX) && ((i + 1) < count) && (tokens[i + 1].kind == TEST_TOKEN_INDEX)) {
			const int32_t d = tokens[i + 1].index - tokens[i].index;
			if ((d == 1) || (d == -1)) {
				while (((i + step) < count) && (tokens[i + step].kind == TEST_TOKEN_INDEX) &&
				    ((tokens[i + step].index - tokens[i + step - 1].index) == d)) {
					step++;
				}
			}
		}
		if (step >= 3) {
			_token_write(out, &tokens[i]);
			*out += sprintf(*out, "..");
			_token_write(out, &tokens[i + step - 1]);
			i += step;
			continue;
		}

		_token_write(out, &tokens[i]);
		i++;
	}
	**out = '\0';
}

static test_token_t _tokens[TEST_MAX_WORKS + TEST_PAST_FULL];

static const char *
_function_id(void (*f)(void));

/* The list walked from EventTop along next, at most MaxEvents + 1 entries (a list that loops stops there). */
static uint32_t
_walk(EVENT **entries, bool forward)
{
	uint32_t n = 0;
	EVENT *e = forward ? EventTop : EventLast;

	while ((e != NULL) && ((uintptr_t)e != TEST_FILL_POINTER) && (n <= MaxEvents)) {
		entries[n++] = e;
		e = forward ? e->next : e->before;
	}

	return n;
}

static void
_print_state(const char *step)
{
	static EVENT *entries[TEST_MAX_EVENTS + 1];
	char *out = _text;

	_say("%s %s state", TEST_NAME, step);

	test_token_t t = _token_event(EventTop);
	out = _text;
	_token_write(&out, &t);
	_say(" top=%s", _text);
	t = _token_event(EventLast);
	out = _text;
	_token_write(&out, &t);
	_say(" last=%s", _text);
	t = _token_event(EventNow);
	out = _text;
	_token_write(&out, &t);
	_say(" now=%s", _text);
	_say(" ec=%04X wc=%04X", EventCount, WorkCount);

	for (uint32_t i = 0; i < MaxEvents; i++) {
		_tokens[i] = _token_event(RemainEvent[i]);
	}
	out = _text;
	_runs_write(&out, _tokens, MaxEvents);
	_say(" re=%s", _text);

	for (uint32_t i = 0; i < MaxWorks; i++) {
		_tokens[i] = _token_work(RemainWork[i]);
	}
	out = _text;
	_runs_write(&out, _tokens, MaxWorks);
	_say(" rw=%s", _text);

	const uint32_t n = _walk(entries, true);
	for (uint32_t i = 0; i < n; i++) {
		_tokens[i] = _token_event(entries[i]);
	}
	out = _text;
	_runs_write(&out, _tokens, n);
	_say(" list=%s", _text);

	const uint32_t m = _walk(entries, false);
	for (uint32_t i = 0; i < m; i++) {
		_tokens[i] = _token_event(entries[i]);
	}
	out = _text;
	_runs_write(&out, _tokens, m);
	_say(" back=%s", _text);

	(void)_walk(entries, true);
	for (uint32_t i = 0; i < n; i++) {
		_tokens[i] = _token_work(entries[i]->work);
	}
	out = _text;
	_runs_write(&out, _tokens, n);
	_say(" work=%s", _text);

	for (uint32_t i = 0; i < n; i++) {
		_tokens[i] = _token_text(_function_id(entries[i]->exad));
	}
	out = _text;
	_runs_write(&out, _tokens, n);
	_say(" fn=%s\n", _text);
}

static void
_print_events(const char *step, const char *field, EVENT * const *events, uint32_t count)
{
	char *out = _text;

	for (uint32_t i = 0; i < count; i++) {
		_tokens[i] = _token_event(events[i]);
	}
	_runs_write(&out, _tokens, count);
	_say("%s %s %s=%s\n", TEST_NAME, step, field, _text);
}

static void
_print_works(const char *step, const char *field, WORK * const *works, uint32_t count)
{
	char *out = _text;

	for (uint32_t i = 0; i < count; i++) {
		_tokens[i] = _token_work(works[i]);
	}
	_runs_write(&out, _tokens, count);
	_say("%s %s %s=%s\n", TEST_NAME, step, field, _text);
}

/* The run's log, four lists: the functions, EventNow, EventNow->next and EventCount at each call. */
static void
_print_run(const char *step)
{
	char *out = _text;

	_say("%s %s run", TEST_NAME, step);
	for (uint32_t i = 0; i < _log_count; i++) {
		_tokens[i] = _token_text(_log[i].id);
	}
	_runs_write(&out, _tokens, _log_count);
	_say(" ids=%s", _text);
	for (uint32_t i = 0; i < _log_count; i++) {
		_tokens[i] = _token_event(_log[i].now);
	}
	out = _text;
	_runs_write(&out, _tokens, _log_count);
	_say(" now=%s", _text);
	for (uint32_t i = 0; i < _log_count; i++) {
		_tokens[i] = _token_event(_log[i].next);
	}
	out = _text;
	_runs_write(&out, _tokens, _log_count);
	_say(" next=%s", _text);
	for (uint32_t i = 0; i < _log_count; i++) {
		_tokens[i] = _token_hex4(_log[i].count);
	}
	out = _text;
	_runs_write(&out, _tokens, _log_count);
	_say(" ec=%s\n", _text);

	_log_count = 0;
}

static void
_print_peek(const char *step, const char *what, const void *p)
{
	const uint8_t *b = p;
	char *out = _text;

	for (uint32_t i = 0; i < TEST_PEEK_BYTES; i++) {
		out += sprintf(out, "%02X", b[i]);
	}
	_say("%s %s peek %s=%s\n", TEST_NAME, step, what, _text);
}

/* ---------------------------------------------------------------- the event functions */

static void
_log_call(const char *id)
{
	if (_log_count < TEST_LOG_ENTRIES) {
		_log[_log_count].id = id;
		_log[_log_count].now = EventNow;
		_log[_log_count].next = (EventNow == NULL) ? NULL : EventNow->next;
		_log[_log_count].count = EventCount;
		_log_count++;
	}
}

static void _f_a(void) { _log_call("a"); }
static void _f_b(void) { _log_call("b"); }
static void _f_c(void) { _log_call("c"); }
static void _f_d(void) { _log_call("d"); }
static void _f_x(void) { _log_call("x"); }
static void _f_y(void) { _log_call("y"); }

/* The functions that change the list (s12 to s16) do it on their first call only, so a second run shows what is
 * left and changes nothing more. */
static bool _changed;

/* s12: sets an event at the end of the list while the run goes on. */
static void
_f_add(void)
{
	_log_call("add");
	if (!_changed) {
		_changed = true;
		(void)slSetEvent(_f_x);
	}
}

/* s13: closes itself. */
static void
_f_self(void)
{
	_log_call("self");
	if (!_changed) {
		_changed = true;
		slCloseEvent(EventNow);
	}
}

/* s14: closes the one after it. */
static void
_f_cnext(void)
{
	_log_call("cnext");
	if (!_changed) {
		_changed = true;
		slCloseEvent(EventNow->next);
	}
}

/* s15: inserts an event right after itself. */
static void
_f_snext(void)
{
	_log_call("snext");
	if (!_changed) {
		_changed = true;
		(void)slSetEventNext(EventNow, _f_y);
	}
}

/* s16: closes the one before it, which already ran. */
static void
_f_cbef(void)
{
	_log_call("cbef");
	if (!_changed) {
		_changed = true;
		slCloseEvent(EventNow->before);
	}
}

static const struct {
	void (*f)(void);
	const char *id;
} _functions[] = {
	{ _f_a, "a" }, { _f_b, "b" }, { _f_c, "c" }, { _f_d, "d" }, { _f_x, "x" }, { _f_y, "y" },
	{ _f_add, "add" }, { _f_self, "self" }, { _f_cnext, "cnext" }, { _f_snext, "snext" }, { _f_cbef, "cbef" },
};

static const char *
_function_id(void (*f)(void))
{
	if (f == NULL) {
		return "-";
	}
	if ((uintptr_t)f == TEST_FILL_POINTER) {
		return "A5";
	}
	for (uint32_t i = 0; i < (sizeof(_functions) / sizeof(_functions[0])); i++) {
		if (_functions[i].f == f) {
			return _functions[i].id;
		}
	}
	return "?";
}

/* ---------------------------------------------------------------- before slInitSystem */

#if TEST_SCENARIO_FILL
static void
_fill(void)
{
	memset(EventBuf, TEST_FILL_BYTE, sizeof(EVENT) * MaxEvents);
	memset(WorkBuf, TEST_FILL_BYTE, sizeof(WORK) * MaxWorks);
	for (uint32_t i = 0; i < MaxEvents; i++) {
		RemainEvent[i] = (EVENT *)TEST_FILL_POINTER;
	}
	for (uint32_t i = 0; i < MaxWorks; i++) {
		RemainWork[i] = (WORK *)TEST_FILL_POINTER;
	}
	EventTop = (EVENT *)TEST_FILL_POINTER;
	EventLast = (EVENT *)TEST_FILL_POINTER;
	EventNow = (EVENT *)TEST_FILL_POINTER;
	EventCount = TEST_FILL_HALF;
	WorkCount = TEST_FILL_HALF;
}
#endif

/* The master's vector table before slInitSystem (0.3.0, #364). */
static uint32_t _vectors[TEST_VECTORS];

static const uint32_t *
_vbr_table(void)
{
	uint32_t vbr;

	__asm__ volatile ("stc vbr, %0" : "=r" (vbr));

	return (const uint32_t *)vbr;
}

static void
_vectors_keep(void)
{
	memcpy(_vectors, _vbr_table(), sizeof(_vectors));
}

/* The vectors whose longword differs from _vectors', as their numbers. */
static void
_print_vectors(const char *step)
{
	const uint32_t * const table = _vbr_table();
	uint32_t n = 0;

	for (uint32_t v = 0; v < TEST_VECTORS; v++) {
		if (table[v] != _vectors[v]) {
			_tokens[n].kind = TEST_TOKEN_INDEX;
			_tokens[n].index = (int32_t)v;
			n++;
		}
	}
	char *out = _text;
	_runs_write(&out, _tokens, n);
	_say("%s %s vectors changed=%s\n", TEST_NAME, step, _text);
}

#if TEST_JANUS_SERVICES
/* stdout's own SCI setup (cpu_sci.c): cpu_sci_config_set below turns the SCI off and sets its format, so stdout's
 * is set again after it, before the first character. */
extern void __cpu_sci_stdio_init(void);

/* FRT's compare A at 1: any count but 0 sets it (cpu_frt_oca_set). */
#define TEST_FRT_COUNT		1

static void
_no_service(void)
{
}

static void
_no_service_work(void *work __unused)
{
}

/* 0.4.0 (#504): each service that runs on an on-chip interrupt of the master, asked for and turned off again. */
static void
_janus_services_ask(void)
{
	cpu_dual_master_set(_no_service);
	cpu_dual_master_set(NULL);

	cpu_frt_oca_set(TEST_FRT_COUNT, _no_service);
	cpu_frt_oca_set(0, NULL);
	cpu_frt_ovi_set(_no_service);
	cpu_frt_ovi_set(NULL);

	/* TME stays 0: cpu_wdt_timer_mode_set clears it, and nothing starts the timer here. */
	cpu_wdt_timer_mode_set(CPU_WDT_MODE_INTERVAL, _no_service);

	cpu_divu_ovfi_set(_no_service);
	cpu_divu_ovfi_set(NULL);

	/* DE stays 0: cpu_dmac_channel_config_set doesn't start the channel, and libsgl's next copy sets it again. */
	for (uint32_t ch = 0; ch < CPU_DMAC_CHANNEL_COUNT; ch++) {
		const cpu_dmac_cfg_t cfg = {
			.channel = ch,
			.ihr = _no_service_work
		};

		cpu_dmac_channel_config_set(&cfg);
	}

	const cpu_sci_cfg_t sci = {
		.ihr_eri = _no_service_work,
		.ihr_rxi = _no_service_work,
		.ihr_txi = _no_service_work,
		.ihr_tei = _no_service_work
	};

	cpu_sci_config_set(&sci);
	__cpu_sci_stdio_init();
}
#endif

/* What slInitSystem and the frames leave (event.md: in all 18 scenarios, before slInitEvent). */
static void
_print_untouched(const char *step)
{
	_say("%s %s vars", TEST_NAME, step);
	test_token_t t = _token_event(EventTop);
	char *out = _text;
	_token_write(&out, &t);
	_say(" top=%s", _text);
	t = _token_event(EventLast);
	out = _text;
	_token_write(&out, &t);
	_say(" last=%s", _text);
	t = _token_event(EventNow);
	out = _text;
	_token_write(&out, &t);
	_say(" now=%s ec=%04X wc=%04X", _text, EventCount, WorkCount);

	for (uint32_t i = 0; i < MaxEvents; i++) {
		_tokens[i] = _token_event(RemainEvent[i]);
	}
	out = _text;
	_runs_write(&out, _tokens, MaxEvents);
	_say(" re=%s", _text);
	for (uint32_t i = 0; i < MaxWorks; i++) {
		_tokens[i] = _token_work(RemainWork[i]);
	}
	out = _text;
	_runs_write(&out, _tokens, MaxWorks);
	_say(" rw=%s\n", _text);

	_print_peek(step, "e0", &EventBuf[0]);
	_print_peek(step, "e63", &EventBuf[MaxEvents - 1]);
	_print_peek(step, "w0", &WorkBuf[0]);
	_print_peek(step, "w255", &WorkBuf[MaxWorks - 1]);
}

/* ---------------------------------------------------------------- the screen (0.2.0) */

/* The store's rows: each line cut every TEST_SCREEN_COLS characters. The rows from first on, count of them, are
 * written on the screen below the header; the number of rows is returned (with count 0 it only counts). */
static uint32_t
_screen_rows(uint32_t first, uint32_t count)
{
	char row_text[TEST_SCREEN_COLS + 1];
	uint32_t row = 0;
	uint32_t i = 0;

	while (i < _store_used) {
		uint32_t n = 0;

		while (((i + n) < _store_used) && (_store[i + n] != '\n') && (n < TEST_SCREEN_COLS)) {
			n++;
		}
		if ((row >= first) && (row < (first + count))) {
			memcpy(row_text, &_store[i], n);
			row_text[n] = '\0';
			dbgio_printf("\x1b[%lu;1H%s", (unsigned long)(TEST_HEADER_ROWS + 1 + row - first), row_text);
		}
		row++;
		i += n;
		if ((i < _store_used) && (_store[i] == '\n')) {
			i++;
		}
	}

	if (_store_dropped != 0) {
		if ((row >= first) && (row < (first + count))) {
			dbgio_printf("\x1b[%lu;1H(%lu bytes more, not kept)",
			    (unsigned long)(TEST_HEADER_ROWS + 1 + row - first), (unsigned long)_store_dropped);
		}
		row++;
	}

	return row;
}

/* The lines on the screen, a page at a time, for ever: after the last slSynch, with Janus's dbgio on NBG3 (the
 * file's header says why slSynch is not called again). */
static void
_screen_show(void)
{
	const uint32_t fnv = _store_fnv();

#if !TEST_SCREEN_OVER_PLANES
	/* slInitSystem's planes: off the display (BGON, ST-058-R2 p. 49), and every timing of VRAM no access (p. 39). */
	vdp2_scrn_display_set(VDP2_SCRN_DISP_NONE);
	vdp2_vram_cycp_clear();
#endif
	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();

	const uint32_t rows = _screen_rows(0, 0);
	const uint32_t pages = (rows == 0) ? 1 : ((rows + TEST_PAGE_ROWS - 1) / TEST_PAGE_ROWS);

	for (uint32_t page = 0; true; page = (page + 1) % pages) {
		dbgio_printf("\x1b[2J\x1b[1;1H#16 " TEST_VERSION " %s p%lu/%lu fnv %08lX", TEST_NAME,
		    (unsigned long)(page + 1), (unsigned long)pages, (unsigned long)fnv);
		(void)_screen_rows(page * TEST_PAGE_ROWS, TEST_PAGE_ROWS);
		dbgio_flush();
		vdp2_sync();
		vdp2_sync_wait();
		vdp2_tvmd_vblank_in_next_wait(TEST_PAGE_FIELDS);
	}
}

/* ---------------------------------------------------------------- the cases */

static void
_three(void (*f1)(void), void (*f2)(void), void (*f3)(void))
{
	EVENT *r[3];

	r[0] = slSetEvent(f1);
	r[1] = slSetEvent(f2);
	r[2] = slSetEvent(f3);
	_print_events("set", "ret", r, 3);
}

static void
_case(void)
{
	static EVENT *r[TEST_MAX_EVENTS + TEST_PAST_FULL];
	static WORK *w[TEST_MAX_WORKS + TEST_PAST_FULL];

	switch (TEST_SCENARIO) {
	case 0:
		/* s0: slInitEvent never called: the lists stay as memory held them. */
		break;
	case 1:
		slInitEvent();
		_print_state("init");
		break;
	case 2:
		/* s2: three events set, then two runs. */
		slInitEvent();
		_three(_f_a, _f_b, _f_c);
		_print_state("set");
		_print_peek("set", "user63", EventBuf[MaxEvents - 1].user);
		slExecuteEvent();
		_print_run("run1");
		_print_state("run1");
		slExecuteEvent();
		_print_run("run2");
		_print_state("run2");
		break;
	case 3:
		/* s3: two set, one inserted after the first, one after the last. */
		slInitEvent();
		r[0] = slSetEvent(_f_a);
		r[1] = slSetEvent(_f_b);
		r[2] = slSetEventNext(&EventBuf[MaxEvents - 1], _f_c);
		_print_events("next1", "ret", r, 3);
		_print_state("next1");
		r[0] = slSetEventNext(&EventBuf[MaxEvents - 2], _f_d);
		_print_events("next2", "ret", r, 1);
		_print_state("next2");
		slExecuteEvent();
		_print_run("run");
		break;
	case 4:
		/* s4: four set; the middle one closed, then the first, then the last. */
		slInitEvent();
		r[0] = slSetEvent(_f_a);
		r[1] = slSetEvent(_f_b);
		r[2] = slSetEvent(_f_c);
		r[3] = slSetEvent(_f_d);
		_print_events("set", "ret", r, 4);
		_print_state("set");
		slCloseEvent(r[1]);
		_print_state("middle");
		slCloseEvent(r[0]);
		_print_state("first");
		slCloseEvent(r[3]);
		_print_state("last");
		_print_peek("last", "user62", r[1]->user);
		break;
	case 5:
		/* s5: three works taken, one given back, then an event with a chain of two works closed. */
		slInitEvent();
		w[0] = slGetWork();
		w[1] = slGetWork();
		w[2] = slGetWork();
		_print_works("get", "ret", w, 3);
		_print_state("get");
		_print_peek("get", "user255", w[0]->user);
		slReturnWork(&WorkBuf[MaxWorks - 2]);
		_print_state("return");
		r[0] = slSetEvent(_f_a);
		w[0] = slGetWork();
		w[1] = slGetWork();
		_print_works("chain", "ret", w, 2);
		r[0]->work = w[0];
		w[0]->next = w[1];
		w[1]->next = NULL;
		_print_state("chain");
		slCloseEvent(r[0]);
		_print_state("close");
		break;
	case 6:
		/* s6: an entry taken and given back, never linked. */
		slInitEvent();
		r[0] = slGetEvent();
		_print_events("get", "ret", r, 1);
		_print_state("get");
		_print_peek("get", "e63", r[0]);
		_print_peek("get", "user63", r[0]->user);
		slReturnEvent(r[0]);
		_print_state("return");
		break;
	case 7:
		/* s7: MaxEvents + 2 events set, then a run of the 64. */
		slInitEvent();
		for (uint32_t i = 0; i < (TEST_MAX_EVENTS + TEST_PAST_FULL); i++) {
			r[i] = slSetEvent(_f_a);
		}
		_print_events("set", "ret", r, MaxEvents + TEST_PAST_FULL);
		_print_state("set");
		slExecuteEvent();
		_print_run("run");
		break;
	case 8:
		/* s8: MaxWorks + 2 works taken. */
		slInitEvent();
		for (uint32_t i = 0; i < (TEST_MAX_WORKS + TEST_PAST_FULL); i++) {
			w[i] = slGetWork();
		}
		_print_works("get", "ret", w, MaxWorks + TEST_PAST_FULL);
		_print_state("get");
		break;
	case 9:
		/* s9: an entry never set closed: its links hold the pattern. */
		slInitEvent();
		r[0] = slGetEvent();
		_print_events("get", "ret", r, 1);
#if TEST_S9_SOUND
		{
			volatile uint32_t * const first = (volatile uint32_t *)TEST_S9_SOUND_FIRST;
			volatile uint32_t * const second = (volatile uint32_t *)TEST_S9_SOUND_SECOND;

			*first = TEST_FILL_POINTER;
			*second = TEST_FILL_POINTER;
			/* before->next is the first write's address, next->before the second's. */
			r[0]->before = (EVENT *)(TEST_S9_SOUND_FIRST + TEST_S9_SOUND_OFF - offsetof(EVENT, next));
			r[0]->next = (EVENT *)(TEST_S9_SOUND_SECOND + TEST_S9_SOUND_OFF - offsetof(EVENT, before));
			_say("%s links first=%08lX second=%08lX next=%08lX before=%08lX\n", TEST_NAME,
			    (unsigned long)TEST_S9_SOUND_FIRST, (unsigned long)TEST_S9_SOUND_SECOND,
			    (unsigned long)r[0]->next, (unsigned long)r[0]->before);
		}
#endif
		_say("%s close\n", TEST_NAME);
		slCloseEvent(r[0]);
		_say("%s after\n", TEST_NAME);
		_print_state("after");
		break;
	case 10:
		/* s10: two set, the second closed twice. */
		slInitEvent();
		r[0] = slSetEvent(_f_a);
		r[1] = slSetEvent(_f_b);
		_print_events("set", "ret", r, 2);
		slCloseEvent(r[1]);
		_print_state("close1");
		slCloseEvent(r[1]);
		_print_state("close2");
		break;
	case 11:
		/* s11: a work given back twice; the second lands at RemainWork[MaxWorks], past the array. It is read
		 * right after the write: what lies past RemainWork is whatever the link put there (here the probe's own
		 * _tokens, which printing the state rewrites). */
		slInitEvent();
		w[0] = slGetWork();
		_print_works("get", "ret", w, 1);
		slReturnWork(w[0]);
		_print_state("return1");
		slReturnWork(w[0]);
		w[1] = RemainWork[MaxWorks];
		_print_state("return2");
		_print_works("return2", "past", &w[1], 1);
		break;
	case 12:
	case 13:
	case 14:
	case 15:
	case 16: {
		/* s12 to s16: the middle one of three changes the list while the run goes on. */
		static void (* const middle[])(void) = { _f_add, _f_self, _f_cnext, _f_snext, _f_cbef };

		slInitEvent();
		_three(_f_a, middle[TEST_SCENARIO - 12], _f_c);
		slExecuteEvent();
		_print_run("run1");
		_print_state("run1");
		if (TEST_SCENARIO == 13) {
			_print_events("run1", "closed_next", &EventBuf[MaxEvents - 2].next, 1);
		}
		slExecuteEvent();
		_print_run("run2");
		_print_state("run2");
		break;
	}
	case 17: {
		/* s17: two set; nothing called for four frames, then three slSynch, then one slExecuteEvent. */
		volatile const uint16_t * const tvstat = (volatile const uint16_t *)TEST_VDP2_TVSTAT;

		slInitEvent();
		r[0] = slSetEvent(_f_a);
		r[1] = slSetEvent(_f_b);
		_print_events("set", "ret", r, 2);
		for (uint32_t i = 0; i < TEST_POLL_FRAMES; i++) {
			while ((*tvstat & TEST_TVSTAT_VBLANK) != 0) {
			}
			while ((*tvstat & TEST_TVSTAT_VBLANK) == 0) {
			}
		}
		_print_run("poll");
		for (uint32_t i = 0; i < TEST_SYNCHS; i++) {
			slSynch();
		}
		_print_run("synch");
		slExecuteEvent();
		_print_run("run");
		break;
	}
	default:
		break;
	}
}

int
main(void)
{
	if ((MaxEvents != TEST_MAX_EVENTS) || (MaxWorks != TEST_MAX_WORKS)) {
		_say("%s work area %u %u, not event.md's\n", TEST_NAME, (unsigned int)MaxEvents, (unsigned int)MaxWorks);
		while (true) {
		}
	}

#if TEST_SCENARIO_FILL
	_fill();
#endif
#if TEST_CRASH_SCREEN
	sys_crash_screen_set();
#endif
	_vectors_keep();

	slInitSystem(TEST_TV_320X224, NULL, TEST_FRAMES);
#if TEST_JANUS_SERVICES
	_janus_services_ask();
#endif
	_print_untouched("init");

	for (uint32_t i = 0; i < TEST_WARM_UP; i++) {
		slSynch();
	}
	_print_untouched("frames");
	_print_vectors("frames");

	_say("%s start\n", TEST_NAME);
	if (_test_switch.on) {
		_case();
	}
	_say("%s end\n", TEST_NAME);

	_screen_show();

	return 0;
}
