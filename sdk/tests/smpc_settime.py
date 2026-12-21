#!/usr/bin/env python3
"""
Name:         smpc_settime.py
Description:  The disc's SETTIME parameters against ST-169-R1, on the native emulator: builds sdk/tests/smpc_settime,
              runs it with sci_project.run_disc until "done", and checks the lines the disc printed on the master's SCI.
Version:      0.1.3
Created:      13-12-2026
Modified:     21-12-2026 (0.1.3: the control's day of the week checked, 5 as the console, cheviman/saturn-chevoz#269),
              16-12-2026 (0.1.2: frames counted from power on with the console drive's boot, #832),
              13-12-2026
              13-12-2026 (0.1.1: the console's day of the week in the info line, #749)
Author:       Sebastian Toyos

Why it is built this way (#749): the reference is ST-169-R1, not the disc's own judgement.
- ST-169-R1, p. 46 (SETTIME's parameters): IREG2 carries the day of the week in bits 7-4 and the month in bits 3-0,
  IREG3 the day in BCD. A command is issued only after the one before it has ended, as SF says (p. 19).
- INTBACK's status gives the parameters back in OREG1-7 in the same layout (p. 39), so the day read back from Janus's
  INTBACK is IREG3's day, and the day of the week is IREG2's bits 7-4.
- The disc sets Saturday 05-12-2026 12:34:56 with Janus's smpc_rtc_settime_call and reads it back from Janus's INTBACK:
  the fix's year, month, day, wd, hours and minutes must equal the set's, and its seconds must be 56 or one more, the
  field having ticked while the command ran. The seconds are re-checked here, on the host, as BCD decimal.
- The control sets the same date with the parameters as before #749 (the day in IREG2's bits 7-4, the day of the week
  in IREG3): IREG2 5CH and IREG3 06H, so it must read day 06, which is not the set's day. Which day of the week it
  gives back, 5 (kept as set) or 0 (counted from the date, a Sunday), the manual doesn't say: the console keeps it
  (5, SAROO, 13-12-2026), so it must read 5 (cheviman/saturn-chevoz#269; the native counted it from the date, 0,
  before it).
- The restore puts the time the clock had back, plus the seconds the disc took, through smpc_rtc_time_bcd_to: the
  date read after it must be the original's (the disc takes under a second on the native). Before #749 that
  conversion put the year's BCD digits in reverse order (1996 became 6991), which this check fails on.
- The disc prints "done" last.
The draft of this script was the local worker's, reviewed.

    py sdk/tests/smpc_settime.py <repository's build of the sdk> [--keep <folder>]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]
"""

import argparse
import re
import sys

import framecheck
import sci_project

# The SDK's discs start near frame 855 (BIOS 1.01a); the disc then waits a few collections, about 20 fields.
FRAMES = 1780

# One time line, the BCD fields as the disc prints them, into a dict keyed by the first word (original, set, fix, ...).
TIME = re.compile(r"^(\w+)\s+([0-9a-f]{4})-([0-9a-f]{2})-([0-9a-f]{2}) wd (\d) ([0-9a-f]{2}):([0-9a-f]{2}):([0-9a-f]{2})$")

# The set's seconds (12:34:56) and the one the field may have ticked to while the command ran.
SET_SECONDS = 56
TICKED_SECONDS = 57

# The control's parameters as before #749: IREG2 5CH, IREG3 06H, so day 06 (the module docstring says why).
CONTROL_DAY = "06"
# The day of the week the control sends in IREG2's bits 7-4, which the console gives back (cheviman/saturn-chevoz#269).
CONTROL_WEEKDAY = "5"

# SETTIME's code, ST-169-R1 p. 46.
OREG31 = "16"


def parse_times(lines):
	"""The time lines of lines, as a dict keyed by the first word, each value the 7 strings the regex caught."""
	times = {}
	for line in lines:
		m = TIME.match(line.strip())
		if m:
			times[m.group(1)] = m.groups()[1:]
	return times


def bcd(s):
	"""A BCD pair as the decimal it is."""
	return int(s[0]) * 10 + int(s[1])


def check(lines, times):
	"""Checks the disc's lines. Returns (failed, checks)."""
	failed = 0
	checks = 0
	text = [line.strip() for line in lines]

	control = times.get("control")

	# 1. the line "done" is present.
	checks += 1
	if "done" in text:
		print("ok   done line present")
	else:
		print("FAIL done line present: missing")
		failed += 1

	# 2. the line "fix PASS" is present.
	checks += 1
	if "fix PASS" in text:
		print("ok   fix PASS line present")
	else:
		print("FAIL fix PASS line present: missing")
		failed += 1

	# 3. fix's year, month, day, wd, hours and minutes equal set's, its seconds 56 or 57.
	checks += 1
	fix = times.get("fix")
	set_ = times.get("set")
	if fix is None or set_ is None:
		print(f"FAIL fix equals set: the lines are missing (fix {fix}, set {set_})")
		failed += 1
	else:
		bad = []
		for name, i in (("year", 0), ("month", 1), ("day", 2), ("wd", 3), ("hours", 4), ("minutes", 5)):
			if fix[i] != set_[i]:
				bad.append(f"{name} {fix[i]} != {set_[i]}")
		seconds = bcd(fix[6])
		if seconds not in (SET_SECONDS, TICKED_SECONDS):
			bad.append(f"seconds {fix[6]} is neither {SET_SECONDS:02d} nor {TICKED_SECONDS:02d}")
		if bad:
			print(f"FAIL fix equals set: {', '.join(bad)}")
			failed += 1
		else:
			print(f"ok   fix equals set (seconds {fix[6]})")

	# 4. "fix h ... oreg31 16".
	checks += 1
	h = [line for line in text if line.startswith("fix h ")]
	if not h:
		print("FAIL fix h line: missing")
		failed += 1
	elif f"oreg31 {OREG31}" in h[0]:
		print(f"ok   fix h line's oreg31 == {OREG31}")
	else:
		print(f"FAIL fix h line's oreg31 == {OREG31}: got {h[0]}")
		failed += 1

	# 5. "control DIFFERS", control's day not set's and "06".
	checks += 1
	if "control DIFFERS" not in text:
		print("FAIL control DIFFERS line present: missing")
		failed += 1
	elif control is None or set_ is None:
		print("FAIL control DIFFERS line present: control's or set's time line is missing")
		failed += 1
	elif control[2] == set_[2]:
		print(f"FAIL control DIFFERS: control's day {control[2]} is set's")
		failed += 1
	elif control[2] != CONTROL_DAY:
		print(f"FAIL control DIFFERS: control's day {control[2]} != {CONTROL_DAY}")
		failed += 1
	else:
		print(f"ok   control DIFFERS (control's day {control[2]})")

	# 5b. the control's day of the week as it was sent, as the console gives it back (cheviman/saturn-chevoz#269).
	checks += 1
	if control is None:
		print("FAIL control's day of the week: the control's time line is missing")
		failed += 1
	elif control[3] != CONTROL_WEEKDAY:
		print(f"FAIL control's day of the week: {control[3]} != {CONTROL_WEEKDAY} (the console keeps it as set)")
		failed += 1
	else:
		print(f"ok   control's day of the week {control[3]} as sent")

	# 6. "restore oreg31 16" present.
	checks += 1
	restore = [line for line in text if line.startswith("restore oreg31 ")]
	if not restore:
		print("FAIL restore oreg31 line: missing")
		failed += 1
	elif f"oreg31 {OREG31}" in restore[0]:
		print(f"ok   restore oreg31 == {OREG31}")
	else:
		print(f"FAIL restore oreg31 == {OREG31}: got {restore[0]}")
		failed += 1

	# 7. the clock put back: the date read after the restore is the original's (year, month, day).
	checks += 1
	original = times.get("original")
	now = times.get("now")
	if original is None or now is None:
		print(f"FAIL clock put back: the lines are missing (original {original}, now {now})")
		failed += 1
	elif now[0:3] != original[0:3]:
		print(f"FAIL clock put back: now {'-'.join(now[0:3])} != original {'-'.join(original[0:3])}")
		failed += 1
	else:
		print(f"ok   clock put back ({'-'.join(now[0:3])})")

	return failed, checks


def main():
	parser = argparse.ArgumentParser(description="The test of the SETTIME parameters (#749) on the native emulator.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"smpc_settime: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("smpc_settime: --sci-out is the native emulator's (chevoz_headless)", file=sys.stderr)
		return 2

	base = None
	try:
		sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-smpc-settime-")
		sci_project.build(entries, sdk / "tests" / "smpc_settime", base)

		lines = sci_project.run_disc(run, base, "smpc_settime", FRAMES, until="done")
		for line in lines:
			print(f"  {line}")
		failed, checks = check(lines, parse_times(lines))

		if failed:
			print(f"smpc_settime: {failed} of {checks} wrong")
			return 1
		print(f"smpc_settime: {checks} of {checks} right")
		return 0
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)


if __name__ == "__main__":
	sys.exit(main())