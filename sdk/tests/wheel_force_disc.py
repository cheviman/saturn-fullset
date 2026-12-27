#!/usr/bin/env python3
"""
Name:         wheel_force_disc.py
Description:  The wheel force library (#1071) on the native emulator: the input sample's 14 cases read the same with forces
              asked of both ports every frame, and what a message takes the master SH-2
Version:      0.1.0
Created:      26-12-2026
Modified:     26-12-2026
Author:       Sebastian Toyos

    py sdk/tests/wheel_force_disc.py <repository's build of the sdk> [--keep <folder>] [--cases a,b] [the emulator's options]

The cases are samples/input's own expected-<case>.json, with the program of the sample and its input_update() replaced by
one that asks for a spring, a constant force and a shake too (wheel_force_disc/force.c). The control is the same disc not
giving the ports back: its wheel case has to fail.

What this doesn't say: the emulator has no adapter yet (cheviman/saturn-chevoz#345), and a wheel's lines in direct mode read 1
there because it doesn't model them. So no greeting goes out in these cases, and what an original wheel does with one is
the console's to say (docs/wheel-force.md, section 10). The protocol itself is checked on the PC (sdk/tests/wheel_force).

The message's time is the console's own part, with answers that are there at once; the adapter's 48 come on top.
"""

import argparse
import re
import sys

import framecheck
import sci_project

FRAMES = 1500
LAST_LINE = "wheel_force_time end"
CONTROL_CASE = "wheel"
EDGES = 48
# The FRT's divisor as Janus leaves it, phi/8
CYCLES_PER_TICK = 8
CALLS = 96
# A message's writes of PDR: two a bit, one an edge of the 8 others, and the two that set the lines around them
LIMIT_US = 1000


def fields(line):
	return {name: int(value) for name, value in re.findall(r"(\w+)=(\d+)", line)}


def cases_run(run, base, disc, sdk, names):
	"""{case: whether its frame is the sample's}."""
	result = {}
	folder = sdk / "samples" / "input"
	for name in names:
		steps = folder / f"input-{name}.json"
		print(f"-- {disc}, {name}")
		code, _, stderr = framecheck.check_disc(run, str(base / "build" / f"{disc}.cue"), str(folder / f"expected-{name}.json"),
			out_png=str(base / f"{disc}-{name}.png"), input_path=str(steps) if steps.is_file() else None)
		if code == 2:
			raise sci_project.ProjectError(f"FAIL {disc} {name}: {stderr}")
		result[name] = code == 0
	return result


def time_checks(lines):
	plain = stand = None
	messages, quiet, pad = [], [], []
	ms = 0
	for line in lines:
		got = fields(line)
		if line.startswith("plain"):
			m = re.match(r"plain write=(\d+) read=(\d+) stand write=(\d+) read=(\d+)", line)
			plain, stand = (int(m[1]), int(m[2])), (int(m[3]), int(m[4]))
		elif line.startswith("message"):
			messages.append(got)
		elif line.startswith("quiet"):
			quiet.append(got["ticks"])
		elif line.startswith("pad"):
			pad.append(got["ticks"])
		elif line.startswith("ms"):
			ms = got["ticks"]
	if LAST_LINE not in lines or not messages or not ms or plain is None:
		return [("the time disc got to its end", False)]

	# The stand-ins' own time: a call's, by the number of calls. Every edge has one read, and one before them.
	extra_write = (stand[0] - plain[0]) / CALLS
	extra_read = (stand[1] - plain[1]) / CALLS
	writes = 2 * 40 + 8 + 3
	last = messages[-1]
	own = last["ticks"] - extra_write * writes - extra_read * last["reads"]
	us = own * 1000 / ms
	first = messages[0]["ticks"] - extra_write * writes - extra_read * messages[0]["reads"]
	print(f"     a message: {own * CYCLES_PER_TICK:.0f} cycles of the master, {us:.0f} us (the first, with a cold cache, "
		f"{first * CYCLES_PER_TICK:.0f}); as timed {last['ticks'] * CYCLES_PER_TICK}, the stand-ins' part taken away")
	print(f"     with the adapter's answers at 2 us each, {us + EDGES * 2:.0f} us; at 10 us each, {us + EDGES * 10:.0f} us")
	print(f"     a field with nothing to send: {quiet[-1] * CYCLES_PER_TICK} cycles with a wheel, "
		f"{pad[-1] * CYCLES_PER_TICK} with a pad")
	return [
		("every message has its 48 edges and one read each, and one before", all(m["edges"] == EDGES and
			m["reads"] == EDGES + 1 and m["available"] == 1 for m in messages)),
		(f"with answers at 10 us a message is under T6, {LIMIT_US} us", us + EDGES * 10 < LIMIT_US),
	]


def main():
	parser = argparse.ArgumentParser(description="The wheel force library on the native emulator (#1071).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--cases", help="only these of the input sample's cases, by commas")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"wheel_force_disc: {e}")
		return 2
	if run.kind != "native":
		print("wheel_force_disc: the native emulator's: htmlsaturn has no port 2", file=sys.stderr)
		return 2

	base = None
	try:
		sdk, entries = sci_project.sdk_folder(args.build)
		names = sorted(p.stem[len("expected-"):] for p in (sdk / "samples" / "input").glob("expected-*.json"))
		if args.cases:
			names = [name for name in names if name in args.cases.split(",")]
		base = sci_project.folder(args.keep, "janus-wheel-force-")
		sci_project.build(entries, sdk / "tests" / "wheel_force_disc", base)
		lines = sci_project.run_disc(run, base, "wheel_force_time", FRAMES, until=LAST_LINE)
		checks = time_checks(lines)
		same = cases_run(run, base, "input_force", sdk, names)
		kept = cases_run(run, base, "input_force_kept", sdk, [CONTROL_CASE])
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	checks += [(f"input, {name}: the frame without forces", ok) for name, ok in same.items()]
	checks.append((f"control: the ports not given back, {CONTROL_CASE} fails", not kept[CONTROL_CASE]))
	for name, ok in checks:
		print(f"{'ok  ' if ok else 'FAIL'} {name}")
	good = all(ok for _, ok in checks)
	print("PASS: wheel_force_disc" if good else "FAIL: wheel_force_disc")
	return 0 if good else 1


if __name__ == "__main__":
	sys.exit(main())
