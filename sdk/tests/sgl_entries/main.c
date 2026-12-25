/**
 *    Name:         main.c
 *    Description:  Smpc_Peripheral and Smpc_Status slSynch by slSynch, and slRequestCommand's plans, on libsgl (#948): what
 *                  they hold before each slSynch, kept when it changes and printed at the end in the words of
 *                  spec/sgl/records/smpc_entries.txt and smpc_commands.txt
 *    Version:      0.2.0
 *    Created:      25-12-2026
 *    Modified:     25-12-2026 (0.2.0: it says the frame its f 0 is in, #948)
 *    Author:       Sebastian Toyos
 *
 *    TEST_PLAN is a file sdk/tests/sgl_entries.py writes: PLAN_START_WAIT, the fields the program waits before
 *    slInitSystem, and PLAN_SYNCHS_BEFORE, how many slSynch it makes before its f 0, for f 0 to be in the record's frame;
 *    PLAN_SYNCHS, how many it makes from there; PLAN, its calls, each STEP(f, call) made before slSynch number f; and
 *    PLAN_FRC, what the master's FRC is written with before each slSynch, or -1. The calls and what the variables hold
 *    are kept in memory: printing takes frames.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>

#include <sgl.h>

#include TEST_PLAN

#define TEST_TV_320X224		0x0000
#define TEST_ENTRIES		30
#define TEST_ENTRY_BYTES	24
#define TEST_LINES_MAX		1200

/* SGL's copy of EXTEN, which its headers don't declare: a program that has a gun does (peripheral.md, the Stunner). */
extern uint16_t VDP2_EXTEN;

/* What a line of the log is. */
typedef enum {
	LOG_ENTRY,
	LOG_STATUS,
	LOG_CALL
} log_kind_t;

typedef struct {
	uint16_t f;
	uint8_t kind;
	uint8_t index;
	const char *name;
	int32_t value;
	uint8_t bytes[TEST_ENTRY_BYTES];
} log_line_t;

static log_line_t _log[TEST_LINES_MAX];
static uint32_t _logged;
static uint32_t _f;

static PerDigital _before[TEST_ENTRIES];
static SmpcStatus _status_before;

static log_line_t *
log_take(log_kind_t kind)
{
	log_line_t * const line = &_log[(_logged < TEST_LINES_MAX) ? _logged++ : (TEST_LINES_MAX - 1)];

	line->f = (uint16_t)_f;
	line->kind = (uint8_t)kind;

	return line;
}

static void __unused
call_log(const char *name, int32_t value)
{
	log_line_t * const line = log_take(LOG_CALL);

	line->name = name;
	line->value = value;
}

/* The entries and the status that differ from the last ones kept; at f 0 the entries the record gives there. */
static void
variables_log(void)
{
	for (uint32_t i = 0; i < TEST_ENTRIES; i++) {
		const bool shown = (_f == 0) && ((i < 2) || (i == 15) || (i == 16) || (i == 29));

		if (shown || (memcmp(&Smpc_Peripheral[i], &_before[i], TEST_ENTRY_BYTES) != 0)) {
			log_line_t * const line = log_take(LOG_ENTRY);

			line->index = (uint8_t)i;
			_before[i] = Smpc_Peripheral[i];
			(void)memcpy(line->bytes, &_before[i], TEST_ENTRY_BYTES);
		}
	}

	if ((_f == 0) || (memcmp(Smpc_Status, &_status_before, sizeof(_status_before)) != 0)) {
		log_line_t * const line = log_take(LOG_STATUS);

		_status_before = *Smpc_Status;
		(void)memcpy(line->bytes, &_status_before, sizeof(_status_before));
	}
}

static void
bytes_print(const uint8_t *bytes, uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		printf("%02X", bytes[i]);
	}
	printf("\n");
}

#define STEP(at, call)	do {							\
	if (_f == (at)) {							\
		call;								\
	}									\
} while (false)
/* The marks are reads of the SCU's version register (SCU User's Manual: VER at 25FE00C8H), which no code of Janus's or
 * libsgl's reads, as sgl_smpc's. */
#define TEST_MARK()	((void)MEMORY_READ(32, SCU(VER)))
#define CALL(name, call)	do {						\
	TEST_MARK();								\
	const int32_t returned = (call) ? -1 : 0;				\
	TEST_MARK();								\
	call_log((name), returned);						\
} while (false)
/* A call whose accesses the test doesn't look at. */
#define CALL_PLAIN(name, call)	call_log((name), (call) ? -1 : 0)

int
main(void)
{
	for (uint32_t i = 0; i < TEST_ENTRIES; i++) {
		(void)memset(&_before[i], 0xFF, TEST_ENTRY_BYTES);
		_before[i].ext = 0;
		(void)memset(_before[i].dummy2, 0, sizeof(_before[i].dummy2));
	}

	/* The record's f 0 is in the emulator's frame 875 with an interval of 1: the seconds of the status and the plan's
	 * input count from it. */
	for (uint32_t i = 0; i < PLAN_START_WAIT; i++) {
		vdp2_tvmd_vblank_out_wait();
		vdp2_tvmd_vblank_in_wait();
	}
	/* From a V-blank-in slInitSystem ended beside another one, before it or after it by the program's size and the start's
	 * frame, and with an interval of 2 or 3 the first slSynch took a field more or less. From a V-blank-out it ends
	 * some 40 lines past it. */
	vdp2_tvmd_vblank_out_wait();

	slInitSystem(TEST_TV_320X224, NULL, TEST_INTERVAL);

	for (uint32_t i = 0; i < PLAN_SYNCHS_BEFORE; i++) {
		slSynch();
	}

	/* The first character sent says the frame f 0 is in: with an interval above 1 it isn't given by the frame slInitSystem
	 * ends in, but also by the side of a V-blank-in it ends on. The script moves PLAN_START_WAIT for it. */
	printf("\n");
	TEST_MARK();
	for (_f = 0; _f < PLAN_SYNCHS; _f++) {
		variables_log();
		PLAN;
		if (PLAN_FRC >= 0) {
			cpu_frt_count_set((uint16_t)PLAN_FRC);
		}
		slSynch();
	}

	printf("start\n");
	for (uint32_t i = 0; i < _logged; i++) {
		const log_line_t * const line = &_log[i];

		switch (line->kind) {
		case LOG_ENTRY:
			printf("f %u e %u :", line->f, line->index);
			bytes_print(line->bytes, TEST_ENTRY_BYTES);
			break;
		case LOG_STATUS:
			printf("f %u status:", line->f);
			bytes_print(line->bytes, sizeof(SmpcStatus));
			break;
		default:
			printf("f %u %s=%08lX\n", line->f, line->name, (unsigned long)line->value);
			break;
		}
	}
	printf("end\n");

	while (true) {
		slSynch();
	}

	return 0;
}
