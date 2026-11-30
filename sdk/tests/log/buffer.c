/**
 *    Name:         buffer.c
 *    Description:  The log's FIFO (#26): what a field that logs takes, with more lines than fit and with fewer, and
 *                  the overflow line, before a newer line, with no newer line and before an assert
 *    Version:      0.1.0
 *    Created:      30-11-2026
 *    Modified:     30-11-2026
 *    Author:       Sebastian Toyos
 *
 *    A field is timed from one V-BLANK-IN interrupt to the next with the FRT. The CPU purges its cache before each
 *    sleep, so the handler's fetches before it reads FRC are the same misses whatever the field did: without it, or
 *    with one purge after the work, the read came up to 18 ticks later in the field of a burst that ended after
 *    V-BLANK-OUT, whose handler shares code with V-BLANK-IN's, while the CPU took the interrupt on the same cycle
 *    (449,204 after the one before, the native's --events). The control of the time is a field whose text goes
 *    through stdout, which waits for the SCI.
 */

#include <stdio.h>

#include <janus.h>

// log.py has these same numbers and texts (keep them in step).
//
// A line of the bursts is 50 characters with its level and its newline. The FIFO's 1024 take 20, 24 characters
// short: the SCI takes 2 at once (TDR and TSR) and 1 more each 29,440 cycles, 16.3 a field, so a burst within a
// field can't get the 21st in.
#define BURST_LINES	40
#define FEW_LINES	10
#define STDOUT_LINES	2	// 100 characters: 6 fields at 9600 bit/s
#define LINE_FORMAT	"%s %02d ................................."

#define DRAIN_FIELDS	80	// the FIFO's 1024 characters and the overflow line are 66 fields
#define HALF_FIELDS	32	// half of them: room for the overflow line and a new one, and lines still to send

#define FRT_DIVISOR	CPU_FRT_CLOCK_DIV_8	// phi/8: a field is 59,832 ticks, under FRC's 65,536

typedef struct field_time {
	uint32_t fields;	// from the V-BLANK-IN before the work to the first one after it
	uint32_t ticks;		// the FRT's ticks between the two, if there was one field
	uint32_t work;		// the FRT's ticks the work took, if it took less than a wrap
} field_time_t;

static volatile uint32_t _fields = 0;
static volatile uint16_t _field_frc = 0;

static void
_vblank_in(void *work __unused)
{
	_field_frc = cpu_frt_count_get();
	_fields++;
}

static void
_field_wait(void)
{
	const uint32_t field = _fields;

	while (_fields == field) {
		cpu_cache_purge();
		cpu_instr_sleep();
	}
}

static void
_fields_wait(uint32_t count)
{
	while (count > 0) {
		_field_wait();
		count--;
	}
}

static void
_field_measure(void (*work)(void), field_time_t *time)
{
	_field_wait();

	const uint32_t first = _fields;
	const uint16_t first_frc = _field_frc;
	const uint16_t start = cpu_frt_count_get();

	work();

	time->work = (uint16_t)(cpu_frt_count_get() - start);

	_field_wait();

	time->fields = _fields - first;
	time->ticks = (uint16_t)(_field_frc - first_frc);
}

static void
_work_nothing(void)
{
}

static void
_burst(const char *name)
{
	for (int i = 0; i < BURST_LINES; i++) {
		log_error(LINE_FORMAT, name, i);
	}
}

static void
_work_first(void)
{
	_burst("first");

	// It fits in what the 20 lines left, but lines were lost before it: it can't go out ahead of their count.
	log_error("short");
}

static void
_work_few(void)
{
	for (int i = 0; i < FEW_LINES; i++) {
		log_error(LINE_FORMAT, "fewer", i);
	}
}

static void
_work_stdout(void)
{
	for (int i = 0; i < STDOUT_LINES; i++) {
		printf("error: " LINE_FORMAT "\n", "print", i);
	}
}

static void
_time_print(const char *name, const field_time_t *time)
{
	printf("time %s: %lu fields, %lu ticks, work %lu\n", name, time->fields, time->ticks, time->work);
}

void
main(void)
{
	field_time_t nothing;
	field_time_t first;
	field_time_t few;
	field_time_t print;

	cpu_frt_init(FRT_DIVISOR);
	vdp_sync_vblank_in_set(_vblank_in, NULL);

	_fields_wait(1);
	_field_measure(_work_nothing, &nothing);

	// More than the FIFO holds. The line after it comes when there is room and the FIFO still has lines: the
	// overflow line goes before it.
	_field_measure(_work_first, &first);
	_fields_wait(HALF_FIELDS);
	log_error("newer");
	_fields_wait(DRAIN_FIELDS);

	// The control of the overflow: fewer than it holds lose none.
	_field_measure(_work_few, &few);
	_fields_wait(DRAIN_FIELDS);

	// The control of the time.
	_field_measure(_work_stdout, &print);

	_time_print("nothing", &nothing);
	_time_print("first", &first);
	_time_print("few", &few);
	_time_print("print", &print);

	// With no line after it, the overflow line goes out when the lines before it have.
	_fields_wait(1);
	_burst("alone");
	_fields_wait(DRAIN_FIELDS);

	// An assert with the FIFO full and lines lost: the lines, the overflow line and the assert's text.
	_burst("crash");
	dbgio_dev_default_init(DBGIO_DEV_COUNT);
}
