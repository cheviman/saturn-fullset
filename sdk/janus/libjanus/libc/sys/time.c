/**
 *    Name:         time.c
 *    Description:  The clocks picolibc asks the system for (#498): gettimeofday and CLOCK_REALTIME read the SMPC's
 *                  RTC, CLOCK_MONOTONIC the FRT of the CPU that asks; clock_getres says what each one resolves;
 *                  times, which clock() calls, counts that same FRT
 *    Version:      0.4.1
 *    Created:      08-12-2026
 *    Modified:     08-12-2026
 *                  13-12-2026 (no _GNU_SOURCE: Janus has _POSIX_MONOTONIC_CLOCK, #565)
 *                  13-12-2026 (0.2.0: times, so picolibc's clock() links and has a time, #564)
 *                  13-12-2026 (the console's INTBACK timing in the comments, #744)
 *                  21-12-2026 (0.3.0: with the display off the window is found on VCNT, not EAGAIN, #566)
 *                  24-12-2026 (0.4.0: CLOCK_MONOTONIC carries the RTC's seconds between two asks, #1012)
 *                  24-12-2026 (0.4.1: an ask just before the second changes isn't made again after it, #1012)
 *    Author:       Sebastian Toyos
 *
 *    picolibc's time() calls gettimeofday, its timespec_get() and timespec_getres() call clock_gettime and
 *    clock_getres (TIME_UTC as CLOCK_REALTIME, TIME_MONOTONIC as CLOCK_MONOTONIC), and libjanus gave none of them.
 *    Its clock() calls times (#564).
 *
 *    The date and time: the SMPC's RTC, the console's only clock of the calendar, which counts seconds on its
 *    battery (ST-169-R1, 2.5). A program that reads the pads has it with every frame's INTBACK (smpc_peripheral.c),
 *    and these calls take the newest one, at most a frame or two old; one that doesn't has no INTBACK going out, so
 *    these calls ask the SMPC for its status themselves, in the window ST-169-R1 gives an INTBACK, which costs up to
 *    a frame's wait, and carry the answer on by CLOCK_MONOTONIC (which then takes the FRT's overflow interrupt, as
 *    below): the answers bound when the RTC's second changes, and a call inside those bounds asks again unless they
 *    are near (RTC_LATE_NS), where it gives the second before, two fields late at most (#1012). A program that calls
 *    them in a loop asks every frame until it has seen one second change, and once a second at most from then on. With
 *    the display off the window is found on the V counter, which counts on with DISP 0 (#416, #566: the console
 *    answers that INTBACK). It moves a second at a time: tv_usec and tv_nsec are 0. The RTC has no time zone: its date
 *    and time are taken as UTC, as a system with no TZ takes its clock (picolibc's localtime and gmtime then give back
 *    the RTC's own fields).
 *
 *    The time between two moments: the FRT of the CPU that asks, which counts the CPU clock divided by 8, 32 or 128
 *    (TCR's CKS1-0, SH7604 hardware manual, 11.2.6, p. 302), extended by cpu_perf's count of its wraps
 *    (cpu/perf.h). Each read adds the ticks since the one before, turned into nanoseconds at the divisor and the
 *    clock in force then, so a change of the clock (the horizontal resolution's, cpu/perf.h) changes the rate from
 *    that read on, and CLOCK_MONOTONIC never goes back. It starts at 0 at the first read on each CPU, and each CPU
 *    has its own: the master's and the slave's are two clocks.
 */

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/cdefs.h>
#include <sys/time.h>
#include <sys/times.h>
#include <time.h>

#include <cpu/dual.h>
#include <cpu/frt.h>
#include <cpu/intc.h>
#include <cpu/map.h>
#include <cpu/perf.h>
#include <cpu-internal.h>
#include <scu/ic.h>
#include <smpc/map.h>
#include <smpc/rtc.h>
#include <smpc/smc.h>
#include <smpc-internal.h>
#include <cpu/cache.h>
#include <vdp2/tvmd.h>
#include <vdp-internal.h>

#define NS_PER_SECOND		1000000000ULL

// The days from 1970-01-01, the epoch of time_t (POSIX), to 2000-01-01, the start of a 400-year Gregorian cycle.
#define DAYS_1970_TO_2000	10957
#define DAYS_PER_400_YEARS	146097
#define SECONDS_PER_DAY		86400
#define SECONDS_PER_HOUR	3600
#define SECONDS_PER_MINUTE	60

// The RTC's fields' ranges (ST-169-R1, SETTIME, p.46: a month over 12, hours over 23, minutes or seconds over 59 are
// values it doesn't count from). A date outside them is a clock that holds no time: EIO.
#define RTC_MONTH_MAX		12
#define RTC_DAY_MAX		31
#define RTC_HOURS_MAX		23
#define RTC_MINUTES_MAX		59
#define RTC_SECONDS_MAX		59

// TCR's CKS1-0 (SH7604 hardware manual, 11.2.6, p. 302): phi/8, /32, /128, or the external clock, which has no time.
#define TCR_CKS_MASK		0x03
#define TCR_CKS_EXTERNAL	0x03
#define FRT_DIV_BASE		8UL

// How long a read of the RTC waits, by the FRT, for what it needs: the collection's first INTBACK, which comes in
// during its first frame or two (the master's interrupts must be open to the SMPC's, level 8, for it to come at
// all), or, with no collection, a V-BLANK-IN to ask the SMPC after: five frames or more on both standards.
#define RTC_WAIT_MS		100UL

// SR's interrupt mask at its highest, 15 in I3-I0 (SH7604 hardware manual, 2.1.2, p. 16).
#define INTC_MASK_ALL		15

// ST-169-R1, 2.3 "Command Issue Timing" (p. 17, figure 2.5): no command may go out for 300 us from V-BLANK-IN, and
// an INTBACK goes out after them, before V-BLANK-OUT. The console doesn't need the hold (#744, docs/decisions.md):
// an INTBACK sent 300 us before V-BLANK-IN, at it or 600 us after it answers alike. The wait is kept: it is inside
// the window measured, and costs at most 300 us an ask.
#define SMPC_VBLANK_IN_HOLD_US	300UL
#define US_PER_MS		1000UL

// "Method for Acquiring Only SMPC Status" (ST-169-R1, p. 42): IREG0 01H, the status; IREG1 00H, PEN 0, no
// peripheral data. smpc_smc_intback_call writes IREG2's F0H.
#define INTBACK_IREG0_STATUS	0x01
#define INTBACK_IREG1_STATUS	0x00

// SF (ST-169-R1, 2.2, p. 16): 1 while a command runs, set by the SH-2 before it writes COMREG.
#define SMPC_SF_BUSY		0x01

// The status only ends "approximately 300 us after INTBACK command issue" (ST-169-R1, p. 17; p. 42 gives its time as
// "TBD"): an SMPC that has not ended it ten times as late is taken as one that holds no time. The console's status
// request came 261 us after COMREG, 301 us at most when the command lands on V-BLANK-IN (#744, docs/decisions.md).
#define INTBACK_STATUS_WAIT_US	3000UL

// OREG0's STE (ST-169-R1, p. 39): 1 when the RTC's time has been set, 0 when it holds none.
#define OREG0_STE		0x80

// The longest vertical blanking: a PAL field of 313 lines with the fewest lines displayed, 224 (ST-058-R2, TVMD's
// VRESO), is 89 lines of 64 us. TVSTAT's VBLANK at 1 for longer is the display off, DISP 0, whose VBLANK reads 1 all
// the time (ST-058-R2, TVSTAT, p. 21): the wait goes on on the V counter. The V counter in the blank for longer is
// a counter that doesn't count, and the wait ends there: EAGAIN.
#define VBLANK_LONGEST_US	6000UL

// TVMD's DISP (ST-058-R2, TVMD, bit 15): 1 displays, 0 doesn't.
#define VDP2_TVMD_DISP		0x8000

// How long an RTC asked of the SMPC is given again without asking: under the shortest field, NTSC's 16.7 ms, so it
// is never older than the answer of the pads' INTBACK, which comes every field. libGimbal's logger asks the time for
// every line it writes.
#define RTC_REUSE_NS		16000000ULL

// How long CLOCK_MONOTONIC carries an RTC asked of the SMPC on before it is asked again whatever the bounds say (#1012).
// A choice: a program that asks once a second or more keeps the bounds, and what the two clocks can come to differ by
// (FRC written by the program, a second set past smpc_rtc_settime_call) is mended within it.
#define RTC_CARRY_NS		(2 * NS_PER_SECOND)

// How near each other the bounds of the RTC's next second must be for it to be taken as changed only at the later one:
// it is seen that late at most, and no ask is spent on it (#1012). A choice: a PAL field, the longest, as the pads'
// INTBACK's time is a field or two old. An ask's answer can still come from before the change, and the bounds are then
// what is left of its field and the ones before: an ask made in the last second isn't made again while they are two
// fields apart or less.
#define RTC_LATE_NS		20000000ULL

// How far the RTC's crystal and the CPU's may drift apart: 1 in 1024 of the time gone by, 2 ms over RTC_CARRY_NS.
//? A choice, far over a quartz crystal's error: the console's two clocks haven't been measured against each other. More
//? than this only makes a second change that much early or late until the next ask.
#define RTC_DRIFT_SHIFT		10

// The days before each month in a year that isn't a leap year.
static const uint16_t _days_before_month[RTC_MONTH_MAX] = {
	0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334
};

// CLOCK_MONOTONIC's state, one per CPU (cpu_dual_executor_get), each written only by its own CPU.
typedef struct _monotonic {
	// __cpu_perf_count_wide_get at the last read, and the clock it was counted at
	uint64_t count;
	uint32_t hz;
	// The time so far: nanoseconds, and what is left of the last division, in 1/hz of a nanosecond
	uint64_t ns;
	uint64_t remainder;
} _monotonic_t;

static _monotonic_t _monotonic[2];

// The last RTC this CPU asked of the SMPC, in this CPU's CLOCK_MONOTONIC (#1012).
typedef struct _rtc_asked {
	bool valid;
	// __smpc_rtc_sets when it was asked: a clock set since is another one
	uint32_t sets;
	// When it came, and its second
	uint64_t at_ns;
	time_t seconds;
	// The RTC goes on to the next second between these two
	uint64_t next_early_ns;
	uint64_t next_late_ns;
} _rtc_asked_t;

static _rtc_asked_t _rtc_asked[2];

static bool _monotonic_ns(uint64_t *ns);

static bool
_leap(int32_t year)
{
	return ((year % 4) == 0) && (((year % 100) != 0) || ((year % 400) == 0));
}

// The days from 1970-01-01 to the first of January of year, in the Gregorian calendar, whose 400 years always
// hold the same days, so the years from 2000 are counted in whole cycles and then year by year.
static int64_t
_days_to_year(int32_t year)
{
	int64_t days = DAYS_1970_TO_2000;
	int32_t y = 2000;

	while (year - y >= 400) {
		days += DAYS_PER_400_YEARS;
		y += 400;
	}
	while (year < y) {
		y--;
		days -= _leap(y) ? 366 : 365;
	}
	while (y < year) {
		days += _leap(y) ? 366 : 365;
		y++;
	}

	return days;
}

// Adds to *waited the FRT ticks since *last. Called often enough that FRC never wraps twice between two calls (65536
// ticks are 18 ms at phi/8 on the fastest clock).
static void
_frt_count(uint32_t *waited, uint16_t *last)
{
	const uint16_t now = cpu_frt_count_get();

	*waited += (uint16_t)(now - *last);
	*last = now;
}

// The RTC asked of the SMPC with an INTBACK of the status alone, when no peripheral collection runs: in the window
// ST-169-R1 gives an INTBACK, from 300 us after a V-BLANK-IN seen to happen (TVSTAT's VBLANK going from 0 to 1) to
// V-BLANK-OUT, so up to a frame's wait. Polled, with this CPU's interrupts masked from the window's start to the
// result: SF tells when it is complete (ST-169-R1, figure 2.4's note, p. 16), and the SMPC's interrupt request it
// leaves in the SCU's IST is withdrawn, so a collection started later never takes it for one of its own (a 0 in IST
// resets it, SCU User's Manual Table 3.8, p. 59). 0, or EAGAIN with no window found within RTC_WAIT_MS, or EIO.
// With the display off TVSTAT's VBLANK stays 1 (ST-058-R2, TVSTAT, p. 21), so the blank is the V counter's, as
// vdp2_tvmd_vblank_in_next_wait counts it (#416): it counts on with DISP 0, and the SMPC answers a status INTBACK
// then, in 261-264 us (US Model 2, sdk/tests/tvstat_dispoff, 21-12-2026, #566). Off is Janus's shadow of TVMD, or
// TVSTAT's VBLANK at 1 for longer than VBLANK_LONGEST_US: a display set and not yet committed by vdp2_sync.
//? The blanking is timed between two reads, so an interrupt handler of this CPU that runs from one blanking into the
//? next makes it look as long as the handler: TVSTAT's taken for the display off, and the V counter's for EAGAIN.
//? A program's own SMPC commands from the other CPU or from an interrupt handler raised past the window's mask meet
//? this one only through SF, as any two of its commands do.
//
// *timed is whether CLOCK_MONOTONIC counts, and then *issued_ns and *ended_ns are its times just before the INTBACK went
// out and after it ended: the RTC was read between them.
static int
_rtc_ask(smpc_time_t *bcd, uint16_t count_1ms, bool *timed, uint64_t *issued_ns, uint64_t *ended_ns)
{
	volatile uint8_t * const sf = (volatile uint8_t *)SMPC(SF);
	const uint32_t limit = RTC_WAIT_MS * count_1ms;
	// Rounded up: the hold is a minimum.
	const uint32_t hold = ((SMPC_VBLANK_IN_HOLD_US * count_1ms) + US_PER_MS - 1) / US_PER_MS;
	const uint32_t status_limit = (INTBACK_STATUS_WAIT_US * count_1ms) / US_PER_MS;
	const uint32_t longest_blank = (VBLANK_LONGEST_US * count_1ms) / US_PER_MS;
	uint32_t waited = 0;
	uint16_t last = cpu_frt_count_get();
	// A window starts at a V-BLANK-IN seen happen, so the first one is after the first active display seen.
	bool blank = true;
	// The FRT ticks VBLANK has read 1 for without a break
	uint32_t blank_for = 0;

	// The display off as Janus last set it (TVMD's DISP in its shadow, read through the cache-through partition for the
	// slave; vdp2_tvmd_display_set): the blank is the V counter's from the start.
	const volatile uint16_t * const tvmd =
	    (const volatile uint16_t *)(CPU_CACHE_THROUGH | (uintptr_t)&_state_vdp2()->shadow_regs.tvmd);

	bool vcount = ((*tvmd & VDP2_TVMD_DISP) == 0);

	while (waited < limit) {
		const bool now_blank = vcount ? __vdp2_tvmd_vcount_blank() : vdp2_tvmd_vblank_in();
		const uint32_t before = waited;

		_frt_count(&waited, &last);

		blank_for = now_blank ? (blank_for + (waited - before)) : 0;

		if (blank_for > longest_blank) {
			if (vcount) {
				return EAGAIN;
			}

			// TVSTAT in the blank for longer than any: the display is off in TVMD. A window starts at the V
			// counter's next blank seen happen.
			vcount = true;
			blank_for = 0;
			blank = true;

			continue;
		}

		if (now_blank && !blank) {
			const uint8_t level = cpu_intc_mask_get();

			cpu_intc_mask_set(INTC_MASK_ALL);

			uint32_t held = 0;
			uint16_t hold_last = cpu_frt_count_get();

			while (held < hold) {
				_frt_count(&held, &hold_last);
			}

			if ((vcount ? __vdp2_tvmd_vcount_blank() : vdp2_tvmd_vblank_in()) && ((*sf & SMPC_SF_BUSY) == 0)) {
				*timed = _monotonic_ns(issued_ns);

				smpc_smc_intback_call(INTBACK_IREG0_STATUS, INTBACK_IREG1_STATUS);

				uint32_t ran = 0;
				uint16_t ran_last = cpu_frt_count_get();

				while (((*sf & SMPC_SF_BUSY) != 0) && (ran < status_limit)) {
					_frt_count(&ran, &ran_last);
				}

				const bool ended = ((*sf & SMPC_SF_BUSY) == 0);

				*timed = *timed && _monotonic_ns(ended_ns);

				const uint8_t oreg0 = MEMORY_READ(8, OREG(0));
				const uint8_t oreg3 = MEMORY_READ(8, OREG(3));

				bcd->year = (MEMORY_READ(8, OREG(1)) << 8) | MEMORY_READ(8, OREG(2));
				bcd->week_day = oreg3 >> 4;
				bcd->month = oreg3 & 0x0F;
				bcd->day = MEMORY_READ(8, OREG(4));
				bcd->hours = MEMORY_READ(8, OREG(5));
				bcd->minutes = MEMORY_READ(8, OREG(6));
				bcd->seconds = MEMORY_READ(8, OREG(7));

				scu_ic_status_chg(~SCU_IC_IST_SYSTEM_MANAGER, SCU_IC_IST_NONE);

				cpu_intc_mask_set(level);

				return (ended && ((oreg0 & OREG0_STE) != 0)) ? 0 : EIO;
			}

			cpu_intc_mask_set(level);
		}

		blank = now_blank;
	}

	return EAGAIN;
}

// The RTC's fields as seconds since the epoch, or false with errno EIO when they are no date.
static bool
_rtc_bcd_seconds(const smpc_time_t *bcd, time_t *seconds)
{
	smpc_time_dec_t dec;

	smpc_rtc_time_bcd_from(bcd, &dec);

	if ((dec.month < 1) || (dec.month > RTC_MONTH_MAX) || (dec.day < 1) || (dec.day > RTC_DAY_MAX) ||
	    (dec.hours > RTC_HOURS_MAX) || (dec.minutes > RTC_MINUTES_MAX) || (dec.seconds > RTC_SECONDS_MAX)) {
		errno = EIO;
		return false;
	}

	int64_t days = _days_to_year(dec.year) + _days_before_month[dec.month - 1] + (dec.day - 1);

	if ((dec.month > 2) && _leap(dec.year)) {
		days++;
	}

	*seconds = (time_t)((days * SECONDS_PER_DAY) + (dec.hours * SECONDS_PER_HOUR) +
	    (dec.minutes * SECONDS_PER_MINUTE) + dec.seconds);

	return true;
}

// The RTC's second now, from this CPU's last ask and the time gone by, or false when it has to be asked: there is none,
// it is too old, or the second may be changing now and the bounds are too far apart to give the one before it
// (RTC_LATE_NS). An answer younger than RTC_REUSE_NS is given again even then.
static bool
_rtc_carried(time_t *seconds)
{
	const uint8_t level = cpu_intc_mask_get();
	uint64_t now_ns;
	bool carried = false;

	// Masked: a handler of this CPU that asks the time changes the bounds.
	cpu_intc_mask_set(INTC_MASK_ALL);

	const _rtc_asked_t * const asked = &_rtc_asked[cpu_dual_executor_get()];

	// Before asked is read: a count that starts again makes it no longer valid.
	const bool counts = _monotonic_ns(&now_ns);

	if (counts && asked->valid && (asked->sets == __smpc_rtc_sets) && ((now_ns - asked->at_ns) < RTC_CARRY_NS)) {
		const uint64_t age_ns = now_ns - asked->at_ns;
		const uint64_t drift_ns = age_ns >> RTC_DRIFT_SHIFT;
		uint64_t early_ns = asked->next_early_ns;
		uint64_t late_ns = asked->next_late_ns;
		time_t now = asked->seconds;

		// The seconds that have gone by for sure, one a turn and RTC_CARRY_NS at most
		while (now_ns >= (late_ns + drift_ns)) {
			now++;
			early_ns += NS_PER_SECOND;
			late_ns += NS_PER_SECOND;
		}

		const uint64_t apart_ns = (late_ns - early_ns) + (2 * drift_ns);
		const bool near = (apart_ns <= RTC_LATE_NS) ||
		    ((age_ns < NS_PER_SECOND) && (apart_ns <= (2 * RTC_LATE_NS)));

		if (((now_ns + drift_ns) < early_ns) || near || (age_ns < RTC_REUSE_NS)) {
			*seconds = now;
			carried = true;
		}
	}

	cpu_intc_mask_set(level);

	return carried;
}

// Keeps an answer of the SMPC's: seconds, read between issued_ns and ended_ns. The RTC goes on to the next second after
// the first and at most a second after the second, and what the asks before knew narrows that, unless they disagree: the
// clock was set, or CLOCK_MONOTONIC lost some time.
static void
_rtc_carry_set(time_t seconds, uint32_t sets, uint64_t issued_ns, uint64_t ended_ns)
{
	const uint8_t level = cpu_intc_mask_get();

	cpu_intc_mask_set(INTC_MASK_ALL);

	_rtc_asked_t * const asked = &_rtc_asked[cpu_dual_executor_get()];
	uint64_t early_ns = issued_ns;
	uint64_t late_ns = ended_ns + NS_PER_SECOND;

	if (asked->valid && (asked->sets == sets) && (seconds >= asked->seconds) && (ended_ns >= asked->at_ns)) {
		const uint64_t gone_ns = (uint64_t)(seconds - asked->seconds) * NS_PER_SECOND;
		const uint64_t drift_ns = (ended_ns - asked->at_ns) >> RTC_DRIFT_SHIFT;
		const uint64_t known_early_ns = asked->next_early_ns + gone_ns;
		const uint64_t known_late_ns = asked->next_late_ns + gone_ns + drift_ns;

		if ((known_early_ns < (late_ns + drift_ns)) && (early_ns < known_late_ns)) {
			if (known_early_ns > (early_ns + drift_ns)) {
				early_ns = known_early_ns - drift_ns;
			}
			if (known_late_ns < late_ns) {
				late_ns = known_late_ns;
			}
		}
	}

	asked->sets = sets;
	asked->at_ns = ended_ns;
	asked->seconds = seconds;
	asked->next_early_ns = early_ns;
	asked->next_late_ns = late_ns;
	asked->valid = true;

	cpu_intc_mask_set(level);
}

// The RTC's date and time as seconds since the epoch, or false with errno: EAGAIN when it couldn't be read within
// RTC_WAIT_MS, EIO when it holds no date.
static bool
_rtc_seconds(time_t *seconds)
{
	smpc_time_t bcd;

	// Every wait is counted on this CPU's FRC, which counts as long as the CPU runs once Janus has set it up.
	const uint16_t count_1ms = cpu_frt_count_1ms_get();

	smpc_rtc_latest_t latest = __smpc_rtc_latest_get(&bcd);

	if (latest == SMPC_RTC_LATEST_NONE) {
		// With no monotonic clock (the FRT on the external clock) nothing is carried and the ask fails: its waits
		// count the same FRT.
		if (_rtc_carried(seconds)) {
			return true;
		}

		const uint32_t sets = __smpc_rtc_sets;
		bool timed = false;
		uint64_t issued_ns = 0;
		uint64_t ended_ns = 0;
		const int error = (count_1ms != 0) ? _rtc_ask(&bcd, count_1ms, &timed, &issued_ns, &ended_ns) : EAGAIN;

		if (error != 0) {
			errno = error;
			return false;
		}

		if (!_rtc_bcd_seconds(&bcd, seconds)) {
			return false;
		}

		if (timed) {
			_rtc_carry_set(*seconds, sets, issued_ns, ended_ns);
		}

		return true;
	} else {
		// The collection's first INTBACK: on the master only while the SMPC's interrupt can be taken; the slave
		// waits for the master's.
		const bool can_wait = (count_1ms != 0) &&
		    ((cpu_dual_executor_get() != CPU_MASTER) ||
		    (cpu_intc_mask_get() < CPU_INTC_PRIORITY_SYSTEM_MANAGER));

		if ((latest == SMPC_RTC_LATEST_PENDING) && can_wait) {
			const uint32_t limit = RTC_WAIT_MS * count_1ms;
			uint32_t waited = 0;
			uint16_t last = cpu_frt_count_get();

			while ((latest == SMPC_RTC_LATEST_PENDING) && (waited < limit)) {
				_frt_count(&waited, &last);
				latest = __smpc_rtc_latest_get(&bcd);
			}
		}

		if (latest != SMPC_RTC_LATEST_READ) {
			errno = EAGAIN;
			return false;
		}
	}

	return _rtc_bcd_seconds(&bcd, seconds);
}

// CLOCK_MONOTONIC on this CPU, in nanoseconds; false when its FRT counts the external clock, which has no time.
static bool
_monotonic_ns(uint64_t *ns)
{
	volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

	const uint8_t cks = cpu_ioregs->tcr & TCR_CKS_MASK;

	if (cks == TCR_CKS_EXTERNAL) {
		return false;
	}

	// Masked: an interrupt handler of this CPU that reads the clock waits for this read to finish.
	const uint8_t level = cpu_intc_mask_get();

	cpu_intc_mask_set(INTC_MASK_ALL);

	_monotonic_t * const m = &_monotonic[cpu_dual_executor_get()];

	// cpu_perf_init takes this CPU's FRT overflow interrupt to count FRC's wraps. When the count is not running (the
	// first read, or a cpu_frt_init or cpu_frt_ovi_set since) it starts again from where FRC is: the time between the
	// last read and then is not counted, and the clock goes on from where it was.
	//? A program that takes the OVI or resets FRC loses CLOCK_MONOTONIC's time since its last read. cpu_perf has the
	// same rule (cpu/perf.h), which a program that measures already follows.
	if (!cpu_perf_counting()) {
		// The RTC's seconds can't be carried over the time lost (#1012).
		_rtc_asked[cpu_dual_executor_get()].valid = false;

		cpu_perf_init();
		m->count = __cpu_perf_count_wide_get();
		m->hz = __cpu_perf_clock_hz_get();
		m->remainder = 0;
	}

	const uint64_t now = __cpu_perf_count_wide_get();
	const uint32_t hz = __cpu_perf_clock_hz_get();

	if (hz != m->hz) {
		// The ticks since the last read are counted at the new clock, and some ran at the old one (#1012).
		_rtc_asked[cpu_dual_executor_get()].valid = false;

		m->hz = hz;
		m->remainder = 0;
	}

	// Ticks to CPU cycles, then to nanoseconds in two steps, the whole seconds and what is left, so the product
	// stays inside 64 bits whatever the time between two reads (2^48 ticks at phi/128 are 2^55 cycles).
	const uint64_t cycles = (now - m->count) * (FRT_DIV_BASE << (2 * cks));
	const uint64_t fraction = ((cycles % hz) * NS_PER_SECOND) + m->remainder;

	m->ns += ((cycles / hz) * NS_PER_SECOND) + (fraction / hz);
	m->remainder = fraction % hz;
	m->count = now;

	*ns = m->ns;

	cpu_intc_mask_set(level);

	return true;
}

// __used, as _exit.c says of _exit: only picolibc's libc.a asks for these, after LTO has dropped what no LTO object
// named (tests/libgimbal's clock_gap.c needed the same).
__used int
gettimeofday(struct timeval * restrict tv, void * restrict tz __unused)
{
	time_t seconds;

	if (!_rtc_seconds(&seconds)) {
		return -1;
	}

	if (tv != NULL) {
		tv->tv_sec = seconds;
		tv->tv_usec = 0;
	}

	return 0;
}

__used int
clock_gettime(clockid_t clock_id, struct timespec *tp)
{
	switch (clock_id) {
	case CLOCK_REALTIME: {
		time_t seconds;

		if (!_rtc_seconds(&seconds)) {
			return -1;
		}

		tp->tv_sec = seconds;
		tp->tv_nsec = 0;

		return 0;
	}
	case CLOCK_MONOTONIC: {
		uint64_t ns;

		if (!_monotonic_ns(&ns)) {
			errno = EINVAL;
			return -1;
		}

		tp->tv_sec = (time_t)(ns / NS_PER_SECOND);
		tp->tv_nsec = (long)(ns % NS_PER_SECOND);

		return 0;
	}
	default:
		errno = EINVAL;
		return -1;
	}
}

// What each clock resolves: a second for the RTC; for the FRT, one tick at the divisor and the clock in force,
// rounded up to whole nanoseconds (it is a little under 298 ns at phi/8 in NTSC 320 mode).
__used int
clock_getres(clockid_t clock_id, struct timespec *res)
{
	switch (clock_id) {
	case CLOCK_REALTIME:
		if (res != NULL) {
			res->tv_sec = 1;
			res->tv_nsec = 0;
		}

		return 0;
	case CLOCK_MONOTONIC: {
		volatile cpu_ioregs_t * const cpu_ioregs = (volatile cpu_ioregs_t *)CPU_IOREG_BASE;

		const uint8_t cks = cpu_ioregs->tcr & TCR_CKS_MASK;

		if (cks == TCR_CKS_EXTERNAL) {
			errno = EINVAL;
			return -1;
		}

		const uint64_t hz = __cpu_perf_clock_hz_get();
		const uint64_t cycles = FRT_DIV_BASE << (2 * cks);

		if (res != NULL) {
			res->tv_sec = 0;
			res->tv_nsec = (long)(((cycles * NS_PER_SECOND) + hz - 1) / hz);
		}

		return 0;
	}
	default:
		errno = EINVAL;
		return -1;
	}
}

// times (POSIX), for picolibc's clock(), which returns the sum of the four fields, or (clock_t)-1 when times does
// (C17 7.27.2.1: the processor time, in CLOCKS_PER_SEC units). picolibc's time.h makes CLOCKS_PER_SEC 1,000,000 on
// sh2eb-elf (its machine/time.h names no other for SH) and CLK_TCK the same, so the fields count microseconds.
//
// A program has its CPU to itself: no other process, no system time and no children, so tms_utime is this CPU's
// time since the era began and the other three fields are 0; what times returns, the real time from the same point,
// is the same count. The era (C17 leaves it to the implementation, "related only to the program invocation") is
// CLOCK_MONOTONIC's on the CPU that asks: its first read on that CPU, by times or clock_gettime. The count is the
// FRT's, as CLOCK_MONOTONIC's, truncated to whole microseconds, so clock() never goes back either. Its resolution is
// the coarser of the microsecond and the FRT's tick: 8, 32 or 128 cycles of phi (TCR's CKS1-0, SH7604 hardware
// manual, 11.2.6, p. 302), phi being 26.8741 or 28.6364 MHz on NTSC and 26.6875 or 28.4375 MHz on PAL (ST-169-R1 p.3,
// table 1.1; cpu/frt.h): at phi/8, Janus's start's divisor (cpu_init.c), a tick is 279 to 300 ns and the microsecond
// is the step; at phi/32, 1.12 to 1.20 us, and at phi/128, 4.47 to 4.80 us. clock_t is 64 bits in picolibc
// (sys/_types.h): it doesn't wrap in any program's run. The external clock (CKS 11) has no time: -1 and EINVAL, as
// clock_gettime gives for it.
#define NS_PER_CLOCK_TICK	(NS_PER_SECOND / CLOCKS_PER_SEC)

__used clock_t
times(struct tms *buffer)
{
	uint64_t ns;

	if (!_monotonic_ns(&ns)) {
		errno = EINVAL;
		return (clock_t)-1;
	}

	const clock_t ticks = (clock_t)(ns / NS_PER_CLOCK_TICK);

	if (buffer != NULL) {
		buffer->tms_utime = ticks;
		buffer->tms_stime = 0;
		buffer->tms_cutime = 0;
		buffer->tms_cstime = 0;
	}

	return ticks;
}
