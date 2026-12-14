/**
 *    Name:         main.c
 *    Description:  SETTIME then INTBACK (#749): the RTC set with smpc_rtc_settime_call and read back from the INTBACK
 *                  Janus sends every field, every field compared; the control sets the same date with the parameters
 *                  where Janus put them before #749 and must read a different day; the clock the console had is put
 *                  back at the end. Printed on the SCI (smpc_settime.py, native) and on the screen (the console,
 *                  through SAROO).
 *    Version:      0.1.0
 *    Created:      13-12-2026
 *    Modified:     13-12-2026
 *    Author:       Sebastian Toyos
 *
 *    The reference is ST-169-R1, not an emulator: SETTIME's parameters (p. 46) are IREG0-1 the year's four BCD digits,
 *    IREG2 the day of the week (0 Sunday to 6 Saturday) in bits 7-4 and the month (1 to C) in bits 3-0, IREG3 the day
 *    in BCD, IREG4-6 the hours, minutes and seconds in BCD; INTBACK's status gives them back in OREG1-7 in the same
 *    layout (p. 39). Before #749 Janus put the day in IREG2's bits 7-4 and the day of the week in IREG3.
 *
 *    The date is chosen so that the control's parameters are a date that exists too (a day that doesn't exist makes
 *    the count undefined, p. 46): Saturday 05-12-2026 sent the old way is IREG2 5CH (day of the week 5, December) and
 *    IREG3 06H (day 6). So the control reads day 06, not 05; its day of the week tells whether the SMPC keeps the
 *    one it was given (5) or counts it from the date (0, a Sunday), which the manual doesn't say and the native
 *    emulator takes to be the second (system_bus.cpp's SETTIME, a //?).
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#include <janus.h>

#define VERSION			"smpc_settime 0.1.0 (#749)"

// ---------- The date set (BCD where ST-169-R1 has BCD, p. 46) ----------
#define SET_YEAR		0x2026
#define SET_MONTH		SMPC_TIME_DECEMBER
#define SET_DAY			0x05
#define SET_WEEK_DAY		SMPC_TIME_SATURDAY
#define SET_HOURS		0x12
#define SET_MINUTES		0x34
#define SET_SECONDS		0x56

// What OREG31 holds when SETTIME ends: its own code (ST-169-R1, SETTIME's result parameter, p. 46)
#define SETTIME_OREG31		SMPC_RTC_SETTIME

// The collections waited after a SETTIME before its time is taken: the first may be one whose status the SMPC gave
// before the SETTIME (its result in the buffer not yet processed); the second's INTBACK went out after it ended.
#define READ_COLLECTIONS	2
// The seconds the reading may be past the one set: two collections are two or three fields after the SETTIME, and
// the RTC may tick once in them.
#define SECONDS_SLACK		1
// The fields a collection may take before the disc says so and goes on: with the pads read every field, one is
// complete every field or two; 120 is two seconds.
#define COLLECTION_FIELDS_MAX	120

// ---------- The clock put back: days since 01-01-1970 (a Thursday) ----------
#define SECONDS_PER_DAY		86400L
#define SECONDS_PER_HOUR	3600L
#define SECONDS_PER_MINUTE	60L
#define DAYS_PER_WEEK		7
#define EPOCH_WEEK_DAY		4
#define NS_PER_S		1000000000L
// The Gregorian calendar's 400-year era, as days_from_civil counts it (days 0 to 146096 of an era)
#define ERA_YEARS		400
#define ERA_DAYS		146097L
#define EPOCH_DAYS_FROM_0300	719468L

// ---------- The screen ----------
#define STRINGIFY_(x)		#x
#define STRINGIFY(x)		STRINGIFY_(x)
#define AT(row, col)		"\x1b[" STRINGIFY(row) ";" STRINGIFY(col) "H"
#define CLEAR			"\x1b[2J"

static uint32_t _row = 1;

static void
_screen_show(void)
{
	dbgio_flush();
	vdp2_sync();
	vdp2_sync_wait();
}

// One line on the SCI (the native's --sci-out) and on the screen, one row each: 40 characters at most, a row of
// the 320-pixel screen in dbgio's 8-pixel font.
static void
_line(const char *text)
{
	printf("%s\n", text);
	dbgio_printf("\x1b[%lu;1H%s", (unsigned long)_row, text);
	_row++;
	_screen_show();
}

// A field, and the collection Janus completed in it parsed: true when there was one.
static bool
_field(void)
{
	vdp2_sync();
	vdp2_sync_wait();

	return smpc_peripheral_process();
}

// The next `count` collections; false when one takes past COLLECTION_FIELDS_MAX.
static bool
_collections_wait(uint32_t count)
{
	for (uint32_t got = 0; got < count; got++) {
		uint32_t fields = 0;

		while (!_field()) {
			if (++fields >= COLLECTION_FIELDS_MAX) {
				return false;
			}
		}
	}

	return true;
}

static void
_time_text(char *buf, size_t size, const char *what, const smpc_time_t *t)
{
	snprintf(buf, size, "%-8s %04x-%02x-%02x wd %u %02x:%02x:%02x", what, (unsigned)t->year,
	    (unsigned)t->month, (unsigned)t->day, (unsigned)t->week_day, (unsigned)t->hours, (unsigned)t->minutes,
	    (unsigned)t->seconds);
}

// SETTIME with the parameters where Janus put them before #749: the day in IREG2's bits 7-4 (its tens digit past the
// byte) and the day of the week in IREG3. SF is taken first, as Janus does now, so the layout is the only difference.
static uint8_t
_settime_before_749(const smpc_time_t *t)
{
	smpc_smc_wait(true);

	MEMORY_WRITE(8, IREG(0), t->year >> 8);
	MEMORY_WRITE(8, IREG(1), t->year & 0xFF);
	MEMORY_WRITE(8, IREG(2), (t->day << 4) | t->month);
	MEMORY_WRITE(8, IREG(3), t->week_day);
	MEMORY_WRITE(8, IREG(4), t->hours);
	MEMORY_WRITE(8, IREG(5), t->minutes);
	MEMORY_WRITE(8, IREG(6), t->seconds);
	MEMORY_WRITE(8, SMPC(COMREG), SMPC_RTC_SETTIME);

	smpc_smc_wait(false);

	return MEMORY_READ(8, OREG(31));
}

// Days since 01-01-1970 of a Gregorian date, and back (H. Hinnant's days_from_civil and civil_from_days).
static int32_t
_days_from_civil(int32_t y, uint32_t m, uint32_t d)
{
	y -= (m <= 2) ? 1 : 0;

	const int32_t era = ((y >= 0) ? y : (y - (ERA_YEARS - 1))) / ERA_YEARS;
	const uint32_t yoe = (uint32_t)(y - (era * ERA_YEARS));
	const uint32_t doy = ((153 * ((m > 2) ? (m - 3) : (m + 9))) + 2) / 5 + d - 1;
	const uint32_t doe = (yoe * 365) + (yoe / 4) - (yoe / 100) + doy;

	return (era * ERA_DAYS) + (int32_t)doe - EPOCH_DAYS_FROM_0300;
}

static void
_civil_from_days(int32_t z, smpc_time_dec_t *t)
{
	z += EPOCH_DAYS_FROM_0300;

	const int32_t era = ((z >= 0) ? z : (z - (ERA_DAYS - 1))) / ERA_DAYS;
	const uint32_t doe = (uint32_t)(z - (era * ERA_DAYS));
	const uint32_t yoe = (doe - (doe / 1460) + (doe / 36524) - (doe / 146096)) / 365;
	const uint32_t doy = doe - ((365 * yoe) + (yoe / 4) - (yoe / 100));
	const uint32_t mp = ((5 * doy) + 2) / 153;
	const uint32_t d = doy - (((153 * mp) + 2) / 5) + 1;
	const uint32_t m = (mp < 10) ? (mp + 3) : (mp - 9);

	t->year = (uint16_t)((int32_t)yoe + (era * ERA_YEARS) + ((m <= 2) ? 1 : 0));
	t->month = (smpc_time_month_t)m;
	t->day = (uint8_t)d;
}

// The time `t` plus `seconds`, in BCD, with its day of the week from the date.
static void
_time_add(const smpc_time_t *t, int32_t seconds, smpc_time_t *out)
{
	smpc_time_dec_t dec;

	smpc_rtc_time_bcd_from(t, &dec);

	int32_t days = _days_from_civil(dec.year, dec.month, dec.day);
	int32_t in_day = (dec.hours * SECONDS_PER_HOUR) + (dec.minutes * SECONDS_PER_MINUTE) + dec.seconds + seconds;

	days += in_day / SECONDS_PER_DAY;
	in_day %= SECONDS_PER_DAY;

	_civil_from_days(days, &dec);
	dec.week_day = (smpc_time_week_day_t)(((days % DAYS_PER_WEEK) + EPOCH_WEEK_DAY + DAYS_PER_WEEK) % DAYS_PER_WEEK);
	dec.hours = (uint8_t)(in_day / SECONDS_PER_HOUR);
	dec.minutes = (uint8_t)((in_day % SECONDS_PER_HOUR) / SECONDS_PER_MINUTE);
	dec.seconds = (uint8_t)(in_day % SECONDS_PER_MINUTE);

	smpc_rtc_time_bcd_to(&dec, out);
}

static uint8_t
_bcd_value(uint8_t bcd)
{
	return (uint8_t)(((bcd >> 4) * 10) + (bcd & 0x0F));
}

int
main(void)
{
	char buf[96];

	dbgio_init();
	dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
	dbgio_dev_font_load();
	dbgio_printf(CLEAR);

	_line(VERSION);

	smpc_peripheral_init();

	if (!_collections_wait(1)) {
		_line("FAIL no collection");
		_line("done");
		for (;;) {
		}
	}

	struct timespec start;
	clock_gettime(CLOCK_MONOTONIC, &start);

	const smpc_time_t original = *smpc_rtc_time_get();
	_time_text(buf, sizeof(buf), "original", &original);
	_line(buf);

	const smpc_time_t set = {
		.year = SET_YEAR,
		.week_day = SET_WEEK_DAY,
		.month = SET_MONTH,
		.day = SET_DAY,
		.hours = SET_HOURS,
		.minutes = SET_MINUTES,
		.seconds = SET_SECONDS
	};

	// The fix: Janus's SETTIME, every field read back.
	const uint8_t fix_oreg31 = smpc_rtc_settime_call(&set);
	const bool fix_read = _collections_wait(READ_COLLECTIONS);
	const smpc_time_t fix = *smpc_rtc_time_get();

	_time_text(buf, sizeof(buf), "set", &set);
	_line(buf);
	_time_text(buf, sizeof(buf), "fix", &fix);
	_line(buf);

	const uint8_t seconds_past = (uint8_t)(_bcd_value(fix.seconds) - _bcd_value(set.seconds));
	const bool fix_ok = fix_read && (fix_oreg31 == SETTIME_OREG31) && (fix.year == set.year) &&
	    (fix.month == set.month) && (fix.day == set.day) && (fix.week_day == set.week_day) &&
	    (fix.hours == set.hours) && (fix.minutes == set.minutes) && (seconds_past <= SECONDS_SLACK);

	snprintf(buf, sizeof(buf), "fix year %s month %s day %s wd %s", (fix.year == set.year) ? "ok" : "BAD",
	    (fix.month == set.month) ? "ok" : "BAD", (fix.day == set.day) ? "ok" : "BAD",
	    (fix.week_day == set.week_day) ? "ok" : "BAD");
	_line(buf);
	snprintf(buf, sizeof(buf), "fix h %s m %s s %s oreg31 %02x", (fix.hours == set.hours) ? "ok" : "BAD",
	    (fix.minutes == set.minutes) ? "ok" : "BAD", (seconds_past <= SECONDS_SLACK) ? "ok" : "BAD",
	    (unsigned)fix_oreg31);
	_line(buf);
	_line(fix_ok ? "fix PASS" : "fix FAIL");

	// The control: the same date with the parameters as before #749.
	const uint8_t control_oreg31 = _settime_before_749(&set);
	const bool control_read = _collections_wait(READ_COLLECTIONS);
	const smpc_time_t control = *smpc_rtc_time_get();

	_time_text(buf, sizeof(buf), "control", &control);
	_line(buf);
	snprintf(buf, sizeof(buf), "control day %s wd %u oreg31 %02x", (control.day != set.day) ? "differs" : "SAME",
	    (unsigned)control.week_day, (unsigned)control_oreg31);
	_line(buf);
	_line((control_read && (control.day != set.day)) ? "control DIFFERS" : "control SAME");

	// The console's clock back: the time it had plus the time the disc took since it was read.
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);

	const int64_t elapsed_ns = ((int64_t)(now.tv_sec - start.tv_sec) * NS_PER_S) + (now.tv_nsec - start.tv_nsec);
	const int32_t elapsed_s = (int32_t)((elapsed_ns + (NS_PER_S / 2)) / NS_PER_S);
	smpc_time_t restore;

	_time_add(&original, elapsed_s, &restore);

	const uint8_t restore_oreg31 = smpc_rtc_settime_call(&restore);

	(void)_collections_wait(READ_COLLECTIONS);

	_time_text(buf, sizeof(buf), "restored", &restore);
	_line(buf);
	_time_text(buf, sizeof(buf), "now", smpc_rtc_time_get());
	_line(buf);
	snprintf(buf, sizeof(buf), "restore oreg31 %02x elapsed %ld s", (unsigned)restore_oreg31, (long)elapsed_s);
	_line(buf);
	_line("done");

	for (;;) {
		_field();
	}

	return 0;
}

void
user_init(void)
{
	vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
	vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x01FFFE), RGB1555(1, 0, 0, 0));
	vdp2_tvmd_display_set();
}
