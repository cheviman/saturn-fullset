/**
 *    Name:         main.c
 *    Description:  The ports, slRequestCommand, Smpc_Peripheral and Smpc_Status on libsgl (#932): with SGL_SMPC_CALLS,
 *                  the file of calls sdk/tests/sgl_smpc.py writes from spec/sgl/records/smpc_ports.txt, each between two
 *                  marks, so that it reads the registers a call writes from the native's events; without it, the
 *                  peripherals of both ports and the status, printed when they change
 *    Version:      0.1.0
 *    Created:      21-12-2026
 *    Modified:     21-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The marks are reads of the SCU's version register (SCU User's Manual: VER at 25FE00C8H), which no code of
 *    Janus's or libsgl's reads, as sgl_sys's. A control (CONTROL_<name>) replaces one function by nothing: its
 *    checks must fail then, and only that says they look at it.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <janus.h>

#include <sgl.h>

#define TEST_TV_320X224		0x0000
#define TEST_MARK()		((void)MEMORY_READ(32, SCU(VER)))
/* Smpc_Peripheral's entries, 15 to each port, and the frame the status is printed in, some INTBACKs after the first. */
#define TEST_ENTRIES		30
#define TEST_STATUS_FRAME	30
/* What a control's call returns: the opposite of what most of its lines give. */
#define CONTROL_RETURN		0

#ifdef CONTROL_slSetPortDir1
#define slSetPortDir1(v)	((void)(v), CONTROL_RETURN)
#endif
#ifdef CONTROL_slSetPortDir2
#define slSetPortDir2(v)	((void)(v), CONTROL_RETURN)
#endif
#ifdef CONTROL_slSetPortData1
#define slSetPortData1(v)	((void)(v))
#endif
#ifdef CONTROL_slSetPortData2
#define slSetPortData2(v)	((void)(v))
#endif
#ifdef CONTROL_slGetPortData1
#define slGetPortData1()	(CONTROL_RETURN)
#endif
#ifdef CONTROL_slGetPortData2
#define slGetPortData2()	(CONTROL_RETURN)
#endif
#ifdef CONTROL_slSetPortSelect1
#define slSetPortSelect1(v)	((void)(v), CONTROL_RETURN)
#endif
#ifdef CONTROL_slSetPortSelect2
#define slSetPortSelect2(v)	((void)(v), CONTROL_RETURN)
#endif
#ifdef CONTROL_slSetPortExt1
#define slSetPortExt1(v)	((void)(v), CONTROL_RETURN)
#endif
#ifdef CONTROL_slSetPortExt2
#define slSetPortExt2(v)	((void)(v), CONTROL_RETURN)
#endif
#ifdef CONTROL_slRequestCommand
#define slRequestCommand(c, w)	((void)(c), (void)(w), CONTROL_RETURN)
#endif

static void
synch(uint32_t frames)
{
	for (uint32_t i = 0; i < frames; i++) {
		slSynch();
	}
}

#ifdef SGL_SMPC_CALLS
/* A call between two marks, with the frames before the next one that the records' programs leave; what it returned is
 * kept and printed at the end, as printing takes frames. */
#define FRAMES_AFTER	3
#define RESULTS_MAX	64

static int32_t _results[RESULTS_MAX];
static uint32_t _count;

#define CALL(call) do {								\
	TEST_MARK();								\
	const int32_t result = (call);						\
	TEST_MARK();								\
	_results[_count++] = result;						\
	synch(FRAMES_AFTER);							\
} while (false)

/* A void function's, which returns nothing to print. */
#define CALL_VOID(call) do {							\
	TEST_MARK();								\
	call;									\
	TEST_MARK();								\
	_results[_count++] = 0;							\
	synch(FRAMES_AFTER);							\
} while (false)
#endif

int
main(void)
{
	slInitSystem(TEST_TV_320X224, NULL, 1);
	printf("start\n");

#ifdef SGL_SMPC_CALLS
	synch(2);
#include SGL_SMPC_CALLS
	TEST_MARK();

	for (uint32_t i = 0; i < _count; i++) {
		printf("%08lX\n", (unsigned long)_results[i]);
	}
	printf("end\n");

	while (true) {
		synch(1);
	}
#else
#ifdef CONTROL_Smpc_Peripheral
	static PerDigital nothing[TEST_ENTRIES];
	PerDigital * const peripherals = nothing;
#else
	PerDigital * const peripherals = Smpc_Peripheral;
#endif
#ifdef CONTROL_Smpc_Status
	static SmpcStatus no_status;
	const SmpcStatus * const status = &no_status;
#else
	const SmpcStatus * const status = Smpc_Status;
#endif
	/* What each entry held when it was last printed: nothing connected, as slInitSystem leaves them all. */
	static PerDigital before[TEST_ENTRIES];

	for (uint32_t i = 0; i < TEST_ENTRIES; i++) {
		before[i].id = PER_ID_NotConnect;
		before[i].data = 0xFFFF;
	}

	for (uint32_t frame = 0; true; frame++) {
		for (uint32_t i = 0; i < TEST_ENTRIES; i++) {
			const PerDigital now = peripherals[i];

			/* The bytes after pull: a pointer's x and y, an analog pad's axes. */
			if ((now.id != before[i].id) || (now.data != before[i].data) ||
			    (memcmp(now.dummy2, before[i].dummy2, sizeof(now.dummy2)) != 0)) {
				printf("entry %lu id %02X data %04X bytes", (unsigned long)i, now.id, now.data);
				for (uint32_t j = 0; j < sizeof(now.dummy2); j++) {
					printf(" %02X", ((const uint8_t *)now.dummy2)[j]);
				}
				printf("\n");
				before[i] = now;
			}
		}

		if (frame == TEST_STATUS_FRAME) {
			printf("status year %04X month %02X date %02X smem %08lX\n", status->rtc.year, status->rtc.month,
			    status->rtc.date, (unsigned long)status->smem);
		}

		synch(1);
	}
#endif

	return 0;
}
