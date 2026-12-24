#!/usr/bin/env python3
"""
Name:         clocks.py
Description:  The test of the C library's clocks on Janus (#498) on the native emulator: builds sdk/tests/clocks, runs
              its discs with --sci-out and checks time(), gettimeofday, timespec_get, gmtime, clock_getres and the
              monotonic clock against the emulator's RTC and the frame each line left the master's SCI in; clock()
              against the monotonic clock (#564); CLOCK_MONOTONIC from a strict C11 file (#565)
Version:      0.7.0
Created:      08-12-2026
Modified:     24-12-2026 (0.7.0: time() in a loop with the display off waits once a second at most, #1012),
              21-12-2026 (0.6.0: time() with the display off gives the time, found on the V counter, #566),
              16-12-2026 (0.5.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.3.0: the runs stop on the program's last line, --sci-until, #621, after round
              emu-r12's 0.2.0, --span and the RTC's clock, #563)
              13-12-2026 (0.4.0: c11.c, #565)
              13-12-2026 (0.5.0: clock(), #564)
Author:       Sebastian Toyos

Why it is built this way (#498): the reference is external, the emulator's RTC, never what the program read. chevoz
starts its RTC at 1996-01-01 12:00:00 UTC and counts the emulated time, the SH-2's cycles at the clock in force
(emu/src/system_bus/system_bus.cpp, rtcTick, #563), so during frame f it reads between RTC_START + floor(f * ms per
frame) ms and the next frame's. Janus reads it through an INTBACK after a VBLANK-IN, so time() is that value
of a frame a little before the one its line left in: the window is RTC_LAG_FRAMES. The monotonic clock is the FRT:
its time between two of the RTC's seconds SPAN apart must be SPAN seconds, give or take the frame or so each end is
seen late by (SPAN_TOLERANCE_FRAMES). Both discs are checked the same way: clocks, whose time() asks the SMPC for its
status itself, and clocks_pads, whose time() takes the answer of the pads' INTBACK each frame. Before the display is
on, time() must give the time within a field or two: the window is found on the V counter (#566).
A loop of time() calls with the display off (#1012) must wait for the SMPC once at most in each of the RTC's seconds,
CLOCK_MONOTONIC carrying the time between, and see each second in the frames any time() may; and once the program sets
the clock, on the disc that asks the SMPC itself, time() must give the new one at once, and go on over a year's end.
clock() (#564) is read between two reads of CLOCK_MONOTONIC at each end of the span: Janus's times counts the same
clock from the same era, so clock()'s value, in units of CLOCKS_PER_SEC, must lie between the two reads truncated to
that unit (C17 7.27.2.1: the processor time, divided by CLOCKS_PER_SEC for seconds). CLOCKS_PER_SEC must be picolibc's,
1,000,000 on sh2eb-elf (its time.h's default; its machine/time.h names none for SH).
c11.c (#565) is compiled -std=c11 -D_POSIX_C_SOURCE=200809L into every disc and its read checked; here it is also
compiled in the default dialect with no feature macro, and, as the control, without Janus's sys/cdefs.h, the header
that says Janus has the Monotonic Clock option: then CLOCK_MONOTONIC is not declared and it must not compile.
The control, --control none, links the clocks as Janus had them before, none
(ENOSYS): every check but the done line must fail.

    py sdk/tests/clocks.py <repository's build of the sdk> [--control none] [--span SECONDS] [--keep <folder>]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]
"""

import argparse
import datetime
import os
import re
import subprocess
import sys
from pathlib import Path

import framecheck
import sci_project


# SDK discs leave the BIOS near frame 855 (at 600 they are still in it, ODE); the program's span is SPAN seconds after,
# and its last line goes out near frame 1620, or 2560 in the control, whose waits for a second all run out.
FRAMES = 2940
# The frames a second of span past SPAN_SECONDS adds to FRAMES: a margin over the 59.83 of NTSC.
FRAMES_PER_SPAN_SECOND = 60

# The emulator's RTC at power on: Date.UTC(1996, 0, 1, 12, 0, 0) in seconds (system_bus.cpp, rtcMs's start).
RTC_START_SECONDS = 820497600

# cpu_perf_clock_get()'s values (cpu/perf.h) and their CPU clock in Hz (cpu/frt.h's CPU_CLOCK_* table).
CLOCKS = {0: ("ntsc", 26874100), 1: ("ntsc", 28636400), 2: ("pal", 26687500), 3: ("pal", 28437500)}

# A field in SH-2 cycles by cpu_perf_clock_get()'s value: 263 lines on NTSC and 313 on PAL, of four cycles a dot of the
# line's 427 dots (320) or 455 (352) (system_bus.h, #197). The emulator's RTC adds a field's time at the CPU's clock.
FIELD_CYCLES = {0: 263 * 1708, 1: 263 * 1820, 2: 313 * 1708, 3: 313 * 1820}

# FRT ticks are 8 << (2 * CKS) CPU cycles (SH7604 hardware manual, 11.2.6, p. 302).
FRT_DIV_BASE = 8

# How many frames before its line's first character a time() may have read: the INTBACK's answer is the one of the
# VBLANK-IN before (one frame), it is read some time later (another), and the line is printed after it.
RTC_LAG_FRAMES = 4

# The span main.c times, and how far its monotonic time may be from it: each end is seen at the first time() past an
# RTC second, which is at most a frame after the frame the second changed in, plus the INTBACK's frame.
# --span sets another (#563 measures 30 s, where a rate error shows: 1001/60 ms a field, as before #563, was +53.8 ms of
# CLOCK_MONOTONIC over 30 of the RTC's seconds).
SPAN_SECONDS = 5
SPAN_TOLERANCE_FRAMES = 3

# The fewest monotonic reads the waits for the RTC's seconds must make, per second of the span: one with every time(),
# which with no pads' INTBACK asks the SMPC once a frame, so at least the frames of the span at 50 Hz.
MIN_READS_PER_SPAN_SECOND = 50

NS_PER_SECOND = 1_000_000_000

# With the display off, time() with no pads' INTBACK finds its window on the V counter (#566): a field's wait at
# most, with the shadow off, and the longest blanking first, 6 ms (libc/sys/time.c's VBLANK_LONGEST_US), with the
# shadow on and TVMD off. Two NTSC fields and a little are the bound, against the 100 ms of RTC_WAIT_MS.
DISPLAY_OFF_LIMIT_US = 40000
# The seconds between the display-off lines and the time line, which follows them once the display is on.
DISPLAY_OFF_BEFORE_SECONDS = 5
# picolibc's EAGAIN (errno.h)
EAGAIN = 11

# main.c's LOOP_SECONDS, and how many calls of time() may wait in each (#1012): the one that asks when the second
# changes. Before, one in every field did.
LOOP_SECONDS = 3
LOOP_WAITS = 1
# The clock main.c sets, 1999-12-31 23:59:58, and the seconds it sees change after it (SET_SECONDS).
SET_CLOCK = 946684798
SET_SECONDS = 3
# OREG31 after a command: its code, SETTIME's 16H (ST-169-R1, p. 46).
SETTIME_CODE = 0x16

LOOP = re.compile(r'^loop (-?\d+) (\d+) (\d+) (\d+)$')
SET = re.compile(r'^set (\d+) (-?\d+) (-?\d+)$')
DISPLAY_OFF = re.compile(r'^display (off|unsynced) (-?\d+) (\d+) (\d+)$')
TIME = re.compile(r'^time (-?\d+) (\d+)$')
GETTIMEOFDAY = re.compile(r'^gettimeofday (-?\d+) (-?\d+) (-?\d+)$')
UTC = re.compile(r'^timespec_get utc (-?\d+) (-?\d+) (-?\d+)$')
GMTIME = re.compile(r'^gmtime (\d{4})-(\d\d)-(\d\d) (\d\d):(\d\d):(\d\d) (\d+) (\d+)$')
CLOCK = re.compile(r'^clock (\d+) (\d+)$')
GETRES = re.compile(r'^getres (realtime|monotonic) (-?\d+) (-?\d+) (-?\d+)$')
UNSUPPORTED = re.compile(r'^unsupported (-?\d+) (\d+)$')
MONO_BASE = re.compile(r'^timespec_get monotonic (-?\d+)$')
SPAN = re.compile(r'^span (\d+) (\d+) (\d+)\.(\d{9}) (\d+)\.(\d{9})$')
MONOTONIC = re.compile(r'^monotonic (\d+) (\d+)$')
PROCESSOR = re.compile(r'^processor (start|end) (-?\d+) (\d+)\.(\d{9}) ([0-9a-f]{16}) (\d+)\.(\d{9})$')
PER_SEC = re.compile(r'^clocks_per_sec (\d+)$')
C11 = re.compile(r'^c11 monotonic (-?\d+) (\d+)\.(\d{9})$')

# picolibc's CLOCKS_PER_SEC on sh2eb-elf: time.h's _CLOCKS_PER_SEC_ default (#564)
PICOLIBC_CLOCKS_PER_SEC = 1_000_000
# clock()'s (clock_t)-1, 64 bits in picolibc (sys/_types.h)
CLOCK_FAILED = 0xFFFFFFFFFFFFFFFF

# c11.c's compiles (#565): (name, the dialect's flags, with Janus's sys/cdefs.h, must compile). Janus's sys/cdefs.h is
# libjanus's libc/libc folder (sdk/cmake/libjanus.cmake's include folders).
JANUS_CDEFS_DIR = ("janus", "libjanus", "libc", "libc")
C11_COMPILES = (
	("c11.c compiles as -std=c11 with _POSIX_C_SOURCE", ("-std=c11", "-D_POSIX_C_SOURCE=200809L"), True, True),
	("c11.c compiles in the default dialect, no feature macro", (), True, True),
	("control: c11.c without Janus's sys/cdefs.h doesn't compile", ("-std=c11", "-D_POSIX_C_SOURCE=200809L"), False,
		False),
)
DONE = "clocks: done"
# The runs stop at the end of the frame DONE went out in, frames (FRAMES and --span's) only the cap (#621).


def rtc_seconds(frame, clock_id):
	"""The emulator's RTC at the start of frame, in seconds since 1970."""
	hz = CLOCKS.get(clock_id, CLOCKS[0])[1]
	return RTC_START_SECONDS + (frame * FIELD_CYCLES.get(clock_id, FIELD_CYCLES[0]) * 1000 // hz) // 1000


def find(lines, pattern):
	"""The first (frame, match) of pattern in lines, or (None, None)."""
	for frame, line in lines:
		m = pattern.match(line)
		if m:
			return frame, m
	return None, None


def check(lines, span_seconds, sets_clock):
	"""The checks: a list of (name, passed, detail). sets_clock: the disc sets the clock (not clocks_pads)."""
	results = []
	_, clock = find(lines, CLOCK)
	clock_id = int(clock.group(1)) if clock else None
	hz = CLOCKS[clock_id][1] if clock_id in CLOCKS else None
	cks = int(clock.group(2)) if clock else None

	# off: Janus's shadow of TVMD says so; unsynced: the shadow says on and TVMD is still off, so only the blanking's
	# length tells. Both give the time (against the time line's, after them), soon (#566).
	_, time_line = find(lines, TIME)
	later = int(time_line.group(1)) if time_line else None
	for state in ("off", "unsynced"):
		m = next((mm for mm in (DISPLAY_OFF.match(line) for (_, line) in lines) if mm and mm.group(1) == state), None)
		results.append((f"time() with the display {state} gives the time soon",
			m is not None and later is not None and int(m.group(3)) == 0 and
			0 <= later - int(m.group(2)) <= DISPLAY_OFF_BEFORE_SECONDS and int(m.group(4)) <= DISPLAY_OFF_LIMIT_US,
			f"{m.group(0)}, want the time line's ({later}) or up to {DISPLAY_OFF_BEFORE_SECONDS} s before, errno 0, "
			f"in {DISPLAY_OFF_LIMIT_US} us at most" if m else f"no display {state} line"))

	frame, m = find(lines, TIME)
	t0 = None
	if m is None or frame is None:
		results.append(("time() reads the RTC", False, "no time line"))
	else:
		t0 = int(m.group(1))
		low, high = rtc_seconds(max(frame - RTC_LAG_FRAMES, 0), clock_id), rtc_seconds(frame + 1, clock_id)
		results.append(("time() reads the RTC", low <= t0 <= high,
			f"{t0} (errno {m.group(2)}), the RTC was {low}..{high} (frames {frame - RTC_LAG_FRAMES}..{frame + 1})"))

	_, m = find(lines, GETTIMEOFDAY)
	ok = m is not None and t0 is not None and int(m.group(1)) == 0 and t0 <= int(m.group(2)) <= t0 + 1 \
		and int(m.group(3)) == 0
	results.append(("gettimeofday", ok, m.group(0) if m else "no gettimeofday line"))

	_, m = find(lines, UTC)
	# C17 7.27.2.5: timespec_get returns base when it succeeds; the RTC has whole seconds, so nsec is 0.
	ok = m is not None and t0 is not None and int(m.group(1)) == 1 and t0 <= int(m.group(2)) <= t0 + 1 \
		and int(m.group(3)) == 0
	results.append(("timespec_get(TIME_UTC)", ok, m.group(0) if m else "no timespec_get utc line"))

	_, m = find(lines, GMTIME)
	if m is None or t0 is None:
		results.append(("gmtime of time()", False, "no gmtime line"))
	else:
		d = datetime.datetime.fromtimestamp(t0, datetime.timezone.utc)
		want = (d.year, d.month, d.day, d.hour, d.minute, d.second, (d.weekday() + 1) % 7,
			d.timetuple().tm_yday - 1)
		got = tuple(int(g) for g in m.groups())
		results.append(("gmtime of time()", got == want, f"{got}, want {want}"))

	_, m = next(((f, mm) for (f, mm) in ((f, GETRES.match(line)) for (f, line) in lines)
		if mm and mm.group(1) == "realtime"), (None, None))
	results.append(("clock_getres(CLOCK_REALTIME) is 1 s",
		m is not None and (int(m.group(2)), int(m.group(3)), int(m.group(4))) == (0, 1, 0),
		m.group(0) if m else "no getres realtime line"))

	_, m = next(((f, mm) for (f, mm) in ((f, GETRES.match(line)) for (f, line) in lines)
		if mm and mm.group(1) == "monotonic"), (None, None))
	if m is None or hz is None or cks is None or cks > 2:
		results.append(("clock_getres(CLOCK_MONOTONIC) is an FRT tick", False,
			f"{m.group(0) if m else 'no getres monotonic line'}, clock {clock_id} CKS {cks}"))
	else:
		cycles = FRT_DIV_BASE << (2 * cks)
		want_ns = -(-cycles * NS_PER_SECOND // hz)
		got = (int(m.group(2)), int(m.group(3)), int(m.group(4)))
		results.append(("clock_getres(CLOCK_MONOTONIC) is an FRT tick", got == (0, 0, want_ns),
			f"{got}, want (0, 0, {want_ns}): {cycles} cycles at {hz} Hz"))

	_, m = find(lines, UNSUPPORTED)
	results.append(("an unsupported clock fails with EINVAL", m is not None and m.groups() == ("-1", "1"),
		m.group(0) if m else "no unsupported line"))

	_, m = find(lines, MONO_BASE)
	# picolibc's TIME_MONOTONIC is 2 (time.h); timespec_get returns it when clock_gettime(CLOCK_MONOTONIC) succeeds.
	results.append(("timespec_get(TIME_MONOTONIC)", m is not None and int(m.group(1)) == 2,
		m.group(0) if m else "no timespec_get monotonic line"))

	_, m = find(lines, SPAN)
	if m is None:
		results.append(("the RTC ticks seconds", False, "span none"))
		results.append(("the monotonic clock keeps the RTC's time", False, "span none"))
	else:
		s1, s2 = int(m.group(1)), int(m.group(2))
		m1 = int(m.group(3)) * NS_PER_SECOND + int(m.group(4))
		m2 = int(m.group(5)) * NS_PER_SECOND + int(m.group(6))
		tolerance = (SPAN_TOLERANCE_FRAMES * FIELD_CYCLES.get(clock_id, FIELD_CYCLES[0]) * NS_PER_SECOND
			// (hz or CLOCKS[0][1]))
		error = (m2 - m1) - span_seconds * NS_PER_SECOND
		results.append(("the RTC ticks seconds", s2 - s1 == span_seconds, f"{s1} to {s2}"))
		results.append(("the monotonic clock keeps the RTC's time", s2 - s1 == span_seconds and abs(error) <= tolerance,
			f"{(m2 - m1) / NS_PER_SECOND:.6f} s over {s2 - s1} RTC seconds, off by {error / 1e6:+.3f} ms, "
			f"tolerance {tolerance / 1e6:.3f} ms"))
		print(f"clocks: span {(m2 - m1) / NS_PER_SECOND:.9f} s over {s2 - s1} RTC seconds ({error / 1e6:+.3f} ms)")

	_, m = find(lines, C11)
	results.append(("CLOCK_MONOTONIC from a strict C11 file", m is not None and int(m.group(1)) == 0 and
		int(m.group(3)) < NS_PER_SECOND, m.group(0) if m else "no c11 line"))

	_, m = find(lines, PER_SEC)
	per_sec = int(m.group(1)) if m else None
	for point in ("start", "end"):
		m = next((mm for mm in (PROCESSOR.match(line) for (_, line) in lines) if mm and mm.group(1) == point), None)
		name = f"clock() between two monotonic reads ({point} of the span)"
		if m is None or per_sec is None:
			results.append((name, False, f"no processor {point} or clocks_per_sec line"))
			continue
		before = int(m.group(3)) * NS_PER_SECOND + int(m.group(4))
		after = int(m.group(6)) * NS_PER_SECOND + int(m.group(7))
		processor = int(m.group(5), 16)
		unit = NS_PER_SECOND // PICOLIBC_CLOCKS_PER_SEC
		ok = (int(m.group(2)) == 0 and per_sec == PICOLIBC_CLOCKS_PER_SEC and processor != CLOCK_FAILED and
			before // unit <= processor <= after // unit)
		results.append((name, ok, f"{m.group(0)}; CLOCKS_PER_SEC {per_sec}, want {PICOLIBC_CLOCKS_PER_SEC}; "
			f"clock() {processor}, the reads {before // unit} and {after // unit} us"))

	loop = [(f, m) for (f, m) in ((f, LOOP.match(line)) for (f, line) in lines) if m]
	said = "; ".join(f"[{f}] {m.group(0)}" for (f, m) in loop) or "no loop line"
	results.append((f"time() in a loop with the display off waits {LOOP_WAITS} time a second at most",
		len(loop) == LOOP_SECONDS and all(int(m.group(3)) <= LOOP_WAITS for (_, m) in loop), said))
	results.append(("time() in a loop with the display off reads the RTC", len(loop) == LOOP_SECONDS and
		all(int(b[1].group(1)) == int(a[1].group(1)) + 1 for a, b in zip(loop, loop[1:])) and
		all(rtc_seconds(f - RTC_LAG_FRAMES, clock_id) <= int(m.group(1)) <= rtc_seconds(f + 1, clock_id)
			for (f, m) in loop), said))
	if sets_clock:
		_, m = find(lines, SET)
		results.append(("time() gives the clock the program sets, at once and over the year's end", m is not None and
			int(m.group(1)) == SETTIME_CODE and SET_CLOCK <= int(m.group(2)) <= SET_CLOCK + 1 and
			int(m.group(3)) == int(m.group(2)) + SET_SECONDS, f"{m.group(0)}, want {SETTIME_CODE} {SET_CLOCK} "
			f"{SET_CLOCK + SET_SECONDS}" if m else "no set line"))

	_, m = find(lines, MONOTONIC)
	ok = m is not None and int(m.group(1)) >= span_seconds * MIN_READS_PER_SPAN_SECOND and int(m.group(2)) == 0
	results.append(("monotonic reads never decrease", ok,
		f"{m.group(1)} reads, {m.group(2)} decreases" if m else "no monotonic line"))

	results.append(("done", any(line == DONE for (_, line) in lines), "no done line"))
	return results


def compile_c11(entries, sdk):
	"""c11.c compiled as C11_COMPILES says, each with or without Janus's sys/cdefs.h: [(name, passed, detail)]."""
	toolchain = entries.get("SATURN_TOOLCHAIN")
	if not toolchain:
		return [(name, False, "SATURN_TOOLCHAIN not in CMakeCache.txt") for (name, _, _, _) in C11_COMPILES]
	gcc = Path(toolchain) / "bin" / ("sh2eb-elf-gcc" + (".exe" if os.name == "nt" else ""))
	source = Path(__file__).resolve().parent / "clocks" / "c11.c"
	cdefs = Path(sdk).joinpath(*JANUS_CDEFS_DIR)
	results = []
	for name, flags, with_janus, must_compile in C11_COMPILES:
		include = ["-I", str(cdefs)] if with_janus else []
		cmd = [str(gcc), "-fsyntax-only", "-Wall", "-Werror", *flags, *include, str(source)]
		r = subprocess.run(cmd, capture_output=True, text=True)
		compiled = r.returncode == 0
		said = (r.stderr.strip().splitlines() or ["no output"])[0]
		results.append((name, compiled == must_compile, f"{'compiled' if compiled else 'failed'}: {said}"))
	return results


def main():
	parser = argparse.ArgumentParser(description="The test of the C library's clocks on Janus (#498) on the native "
		"emulator.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--control", choices=["none"],
		help="none: the control, the clocks as Janus had them before #498 (ENOSYS); every check but done must FAIL")
	parser.add_argument("--span", metavar="SECONDS", type=int, default=SPAN_SECONDS,
		help="the seconds of the RTC the monotonic clock is timed over (default %(default)s)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"clocks: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("clocks: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = None
	discs = ["clocks_control"] if args.control else ["clocks", "clocks_pads"]
	outputs = {}
	try:
		sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-clocks-")
		sci_project.build(entries, sdk / "tests" / "clocks", base, [f"-DCLOCKS_SPAN_SECONDS={args.span}"])
		frames = FRAMES + max(args.span - SPAN_SECONDS, 0) * FRAMES_PER_SPAN_SECOND
		for disc in discs:
			outputs[disc] = sci_project.run_disc_frames(run, base, disc, frames, until=DONE)
	except (sci_project.ProjectError, OSError) as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	total = 0
	failures = 0
	if not args.control:
		for name, passed, detail in compile_c11(entries, sdk):
			print(f"{'ok  ' if passed else 'FAIL'} {name}" + ("" if passed else f": {detail}"))
			total += 1
			failures += not passed
	for disc in discs:
		lines = outputs[disc]
		for frame, line in lines:
			if line:
				print(f"  {disc} [{frame}] {line}")
		results = check(lines, args.span, disc != "clocks_pads")
		for name, passed, detail in results:
			print(f"{'ok  ' if passed else 'FAIL'} {disc}: {name}" + ("" if passed else f": {detail}"))
		failed = {name for (name, passed, _) in results if not passed}
		total += len(results)
		failures += len(failed)

		if args.control:
			want = {name for (name, _, _) in results} - {"done"}
			if failed != want:
				print(f"FAIL control: failed {sorted(failed)}, want every check but done")
				return 1
			print(f"clocks: control: {len(failed)} of {len(results)} checks failed without the clocks, as they must")
			return 0
	if failures:
		print(f"clocks: {failures} of {total} checks failed")
		return 1
	print(f"clocks: {total} checks passed ({', '.join(discs)})")
	return 0


if __name__ == "__main__":
	sys.exit(main())
