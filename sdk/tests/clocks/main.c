/**
 *    Name:         main.c
 *    Description:  The C library's clocks on Janus (#498): time(), gettimeofday and timespec_get from the SMPC's
 *                  RTC, clock_gettime(CLOCK_MONOTONIC) from the FRT, clock_getres, and the monotonic time between
 *                  two of the RTC's seconds, printed through stdout (the master's SCI), which clocks.py checks
 *                  against the emulator's RTC. CLOCKS_CONTROL links the clocks as Janus had them before, none.
 *                  c11.c reads CLOCK_MONOTONIC as a strict C11 program (#565), and clock() is read between two
 *                  monotonic reads (#564).
 *    Version:      0.5.0
 *    Created:      08-12-2026
 *    Modified:     09-12-2026
 *                  13-12-2026 (0.3.0: the C11 read, #565)
 *                  13-12-2026 (0.4.0: clock(), #564)
 *                  24-12-2026 (0.5.0: time() in a loop with the display off, and after the clock is set, #1012)
 *    Author:       Sebastian Toyos
 *
 *    The program judges nothing: every value goes out as it came, and clocks.py holds the references (the
 *    emulator's RTC, the frame each line left in, C's and POSIX's rules). The two ways time() reads the RTC each have
 *    a disc: clocks asks the SMPC itself, and clocks_pads (CLOCKS_PADS) takes the pads' INTBACK's answer, whose
 *    first time() comes before the first INTBACK is complete and waits for it.
 */

// CLOCK_PROCESS_CPUTIME_ID, the unsupported clock asked for below: picolibc's time.h shows it to a GNU program only.
// CLOCK_MONOTONIC needs no feature macro since #565 (libc/libc/sys/cdefs.h; c11.c reads it as a strict C11 program).
#define _GNU_SOURCE

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/time.h>
#include <sys/times.h>
#include <time.h>

#include <janus.h>

// The RTC's seconds the monotonic clock is timed over: the longer, the smaller the share of the frame or so each end
// of it is seen late by (clocks.py's tolerance). CLOCKS_SPAN_SECONDS (clocks.py --span) gives another.
#ifndef SPAN_SECONDS
#define SPAN_SECONDS		5
#endif /* SPAN_SECONDS */

// How long a wait for the RTC's next second goes on before it gives up (the control's RTC never ticks): a little
// over the span, counted on the FRT by cpu_frt_count_1ms_get, which needs no clock of the C library.
#define WAIT_LIMIT_MS		((SPAN_SECONDS + 2) * 1000UL)

#define US_PER_MS		1000UL

// _loop's seconds, and how long a call of time() takes at least to be one that waited: an ask's hold alone is 300 us
// (libc/sys/time.c's SMPC_VBLANK_IN_HOLD_US) and its INTBACK 261 more, where a carried answer takes some 20 us.
#define LOOP_SECONDS		3
#define LOOP_WAIT_US		500UL
// The changes _set sees: 23:59:59, 00:00:00 and 00:00:01.
#define SET_SECONDS		3

// TCR's CKS1-0 (SH7604 hardware manual, 11.2.6, p. 302): the FRT's divisor, phi/8, /32, /128 or the external clock.
#define TCR_CKS_MASK		0x03

#ifdef CLOCKS_CONTROL
// The control (clocks.py --control none): the clocks as Janus had them before #498, none. tests/libgimbal's
// clock_gap.c gave a program these two, failing as POSIX says a missing clock fails, and clock_getres no one gave.
int
gettimeofday(struct timeval * restrict tv __unused, void * restrict tz __unused)
{
	errno = ENOSYS;
	return -1;
}

int
clock_gettime(clockid_t clock_id __unused, struct timespec *tp __unused)
{
	errno = ENOSYS;
	return -1;
}

int
clock_getres(clockid_t clock_id __unused, struct timespec *res __unused)
{
	errno = ENOSYS;
	return -1;
}

// picolibc's clock() calls times, which no one gave before #564: the link failed, or a stub like this one made
// clock() -1.
clock_t
times(struct tms *buffer __unused)
{
	errno = ENOSYS;
	return (clock_t)-1;
}
#endif /* CLOCKS_CONTROL */

// c11.c: CLOCK_MONOTONIC read from a file compiled -std=c11 -D_POSIX_C_SOURCE=200809L (#565)
extern int clocks_c11_monotonic(struct timespec *ts);

// clock_t is 64 bits in picolibc (sys/_types.h): printed as two 32-bit halves, high first.
#define CLOCK_HALF_BITS		32

// Every monotonic read of the program, so that one smaller than the one before is counted.
static uint32_t _monotonic_reads;
static uint32_t _monotonic_decreases;
static struct timespec _monotonic_last;

static bool
_monotonic(struct timespec *ts)
{
	if (clock_gettime(CLOCK_MONOTONIC, ts) != 0) {
		return false;
	}

	if ((_monotonic_reads > 0) && ((ts->tv_sec < _monotonic_last.tv_sec) ||
	    ((ts->tv_sec == _monotonic_last.tv_sec) && (ts->tv_nsec < _monotonic_last.tv_nsec)))) {
		_monotonic_decreases++;
	}

	_monotonic_last = *ts;
	_monotonic_reads++;

	return true;
}

// clock() between two monotonic reads, printed with them (#564): its microseconds must lie between theirs, since
// times counts the same clock from the same era (libc/sys/time.c), and clocks.py checks it.
static void
_processor(const char *point)
{
	struct timespec before = { 0, -1 };
	struct timespec after = { 0, -1 };

	const bool before_read = _monotonic(&before);
	const clock_t processor = clock();
	const bool after_read = _monotonic(&after);

	printf("processor %s %d %ld.%09ld %08lx%08lx %ld.%09ld\n", point, (before_read && after_read) ? 0 : -1,
	    (long)before.tv_sec, before.tv_nsec, (unsigned long)(processor >> CLOCK_HALF_BITS),
	    (unsigned long)processor, (long)after.tv_sec, after.tv_nsec);
}

// Waits until time() gives more than after, reading the monotonic clock all the while, and returns the first time
// past it with the monotonic time read right after it; false if WAIT_LIMIT_MS went by first, counted on cpu_perf's
// FRT count with its wraps (a time() that asks the SMPC itself can take longer than FRC takes to wrap).
static bool
_next_second(time_t after, time_t *second, struct timespec *at)
{
	const uint32_t limit = WAIT_LIMIT_MS * cpu_frt_count_1ms_get();
	const uint32_t start = cpu_perf_count_get();

	while ((cpu_perf_count_get() - start) < limit) {
		const time_t now = time(NULL);
		struct timespec ts;

		const bool read = _monotonic(&ts);

		if ((now != (time_t)-1) && (now > after) && read) {
			*second = now;
			*at = ts;
			return true;
		}
	}

	return false;
}

// time() over and over with the display off (#1012), LOOP_SECONDS of the RTC's from one of its changes: how many of the
// calls in each waited for the SMPC and for how long, and the frame each change was seen in, which is its line's.
static void
_loop(void)
{
	const uint32_t count_1ms = cpu_frt_count_1ms_get();

	vdp2_tvmd_display_clear();
	vdp2_sync();
	vdp2_sync_wait();

	time_t second;
	struct timespec at;

	if (!_next_second(time(NULL), &second, &at)) {
		printf("loop none\n");
		return;
	}

	for (uint32_t s = 0; s < LOOP_SECONDS; s++) {
		const uint32_t start = cpu_perf_count_get();
		uint32_t calls = 0;
		uint32_t waits = 0;
		uint32_t waited = 0;
		time_t now = second;

		while ((now == second) && ((cpu_perf_count_get() - start) < (WAIT_LIMIT_MS * count_1ms))) {
			const uint32_t before = cpu_perf_count_get();

			now = time(NULL);

			const uint32_t took = cpu_perf_count_get() - before;

			calls++;
			if (took > ((LOOP_WAIT_US * count_1ms) / US_PER_MS)) {
				waits++;
				waited += took;
			}
		}

		second = now;

		printf("loop %ld %lu %lu %lu\n", (long)now, (unsigned long)calls, (unsigned long)waits,
		    (unsigned long)((waited / count_1ms) * US_PER_MS));
	}
}

#ifndef CLOCKS_PADS
// The clock set two seconds from the next century (#1012): time() gives it at once, not the second it was carrying, and
// goes on over the year's end.
static void
_set(void)
{
	const smpc_time_dec_t set = {
		.year = 1999, .month = 12, .day = 31, .week_day = 5, .hours = 23, .minutes = 59, .seconds = 58
	};
	smpc_time_t bcd;

	smpc_rtc_time_bcd_to(&set, &bcd);
	time(NULL);

	const uint8_t result = smpc_rtc_settime_call(&bcd);
	const time_t now = time(NULL);
	time_t last = now;
	struct timespec at;

	for (uint32_t s = 0; s < SET_SECONDS; s++) {
		if (!_next_second(last, &last, &at)) {
			break;
		}
	}

	printf("set %u %ld %ld\n", (unsigned)result, (long)now, (long)last);
}
#endif /* !CLOCKS_PADS */

int
main(void)
{
	// The waits' limits and the display off's time; the control has no clock that starts it. CLOCK_MONOTONIC goes on
	// from the count it finds.
	cpu_perf_init();

	// The display is off until a program turns it on, and with DISP 0 TVSTAT's VBLANK reads 1 all the time (ST-058-R2,
	// TVSTAT, p. 21): time() with no pads' INTBACK finds the window on the V counter (libc/sys/time.c, #566) and gives
	// the time within a field or so.
	const uint32_t off_start = cpu_perf_count_get();
	errno = 0;
	const time_t off = time(NULL);
	const int off_errno = errno;
	const uint32_t off_us = ((cpu_perf_count_get() - off_start) * US_PER_MS) / cpu_frt_count_1ms_get();

	printf("display off %ld %d %lu\n", (long)off, off_errno, (unsigned long)off_us);

	// The display on, as a program that shows anything has it. Between vdp2_tvmd_display_set and the vdp2_sync that
	// writes it, Janus's shadow says on and TVMD off: time() tells only by the length of the blanking, and goes on
	// on the V counter.
	vdp2_tvmd_display_set();

	const uint32_t unsynced_start = cpu_perf_count_get();
	errno = 0;
	const time_t unsynced = time(NULL);
	const int unsynced_errno = errno;
	const uint32_t unsynced_us = ((cpu_perf_count_get() - unsynced_start) * US_PER_MS) / cpu_frt_count_1ms_get();

	printf("display unsynced %ld %d %lu\n", (long)unsynced, unsynced_errno, (unsigned long)unsynced_us);

	vdp2_sync();
	vdp2_sync_wait();

#ifdef CLOCKS_PADS
	// clocks_pads: the pads' INTBACK every frame, whose answer time() takes instead of asking the SMPC itself. The
	// first time() comes before its first INTBACK is complete, so it waits for it.
	smpc_peripheral_init();
#endif /* CLOCKS_PADS */

	const time_t first = time(NULL);
	const int first_errno = errno;

	printf("time %ld %d\n", (long)first, (first == (time_t)-1) ? first_errno : 0);

	struct timeval tv = { 0, -1 };
	const int tv_ret = gettimeofday(&tv, NULL);
	printf("gettimeofday %d %ld %ld\n", tv_ret, (long)tv.tv_sec, (long)tv.tv_usec);

	struct timespec utc = { 0, -1 };
	const int utc_base = timespec_get(&utc, TIME_UTC);
	printf("timespec_get utc %d %ld %ld\n", utc_base, (long)utc.tv_sec, utc.tv_nsec);

	if (first != (time_t)-1) {
		const struct tm * const tm = gmtime(&first);
		printf("gmtime %04d-%02d-%02d %02d:%02d:%02d %d %d\n", tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday,
		    tm->tm_hour, tm->tm_min, tm->tm_sec, tm->tm_wday, tm->tm_yday);
	} else {
		printf("gmtime none\n");
	}

	// The CPU clock and the FRT's divisor, the two values clock_getres(CLOCK_MONOTONIC) comes from.
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;
	const cpu_perf_clock_t clock = cpu_perf_clock_get();
	printf("clock %d %d\n", (int)clock, (int)(cpu_ioregs->tcr & TCR_CKS_MASK));

	struct timespec res = { -1, -1 };
	int res_ret = clock_getres(CLOCK_REALTIME, &res);
	printf("getres realtime %d %ld %ld\n", res_ret, (long)res.tv_sec, res.tv_nsec);
	res.tv_sec = -1;
	res.tv_nsec = -1;
	res_ret = clock_getres(CLOCK_MONOTONIC, &res);
	printf("getres monotonic %d %ld %ld\n", res_ret, (long)res.tv_sec, res.tv_nsec);

	struct timespec unsupported;
	errno = 0;
	const int unsupported_ret = clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &unsupported);
	printf("unsupported %d %d\n", unsupported_ret, (unsupported_ret == -1) && (errno == EINVAL));

	struct timespec mono = { 0, -1 };
	const int mono_base = timespec_get(&mono, TIME_MONOTONIC);
	printf("timespec_get monotonic %d\n", mono_base);

	struct timespec c11 = { 0, -1 };
	const int c11_ret = clocks_c11_monotonic(&c11);
	printf("c11 monotonic %d %ld.%09ld\n", c11_ret, (long)c11.tv_sec, c11.tv_nsec);

	printf("clocks_per_sec %lu\n", (unsigned long)CLOCKS_PER_SEC);

	// The span: from the start of one of the RTC's seconds to the start of the one SPAN_SECONDS later, each seen
	// the same way, at the first time() past it.
	time_t start_second;
	time_t end_second;
	struct timespec start;
	struct timespec end;

	bool spanned = _next_second(first, &start_second, &start);

	_processor("start");
	spanned = spanned && _next_second(start_second + SPAN_SECONDS - 1, &end_second, &end);
	_processor("end");

	if (spanned) {
		printf("span %ld %ld %ld.%09ld %ld.%09ld\n", (long)start_second, (long)end_second,
		    (long)start.tv_sec, start.tv_nsec, (long)end.tv_sec, end.tv_nsec);
	} else {
		printf("span none\n");
	}

	_loop();
#ifndef CLOCKS_PADS
	_set();
#endif /* !CLOCKS_PADS */

	printf("monotonic %lu %lu\n", (unsigned long)_monotonic_reads, (unsigned long)_monotonic_decreases);
	printf("clocks: done\n");

	return 0;
}
