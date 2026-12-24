#!/usr/bin/env python3
"""
Name:         pad_frame.py
Description:  The field a loop sees each press in (#998), on the native emulator: builds sdk/tests/pad_frame, presses
              the pad at known fields and gives the delay of every change, with the work before the read steady and not,
              in the driver's two ways (smpc_peripheral_steady_set)
Version:      0.1.0
Created:      23-12-2026
Modified:     23-12-2026
Author:       Sebastian Toyos

The control is the disc's own phase `varied`: the driver's default with a work that isn't the same every frame has to
show two delays, a field apart. With the steady way the same work has one, and it is the one of a loop that reads as
soon as its wait ends (`early`). `late`, which always reads after the collection, has a field less in the default and
keeps it: that is why the steady way is asked for.

A frame of two fields reads every other one, so a press waits up to a field more for its read: those phases are asked
whether one delay explains every change.

    py sdk/tests/pad_frame.py <repository's build of the sdk> [--keep <folder>] [the emulator's options]
"""

import argparse
import json
import re
import sys

import framecheck
import sci_project

# The program starts near frame 855; the run stops on its last line
FRAMES = 4000
LAST_LINE = "pad_frame end"
FIELD = re.compile(r"^field (\d+)$")
PHASE = re.compile(r"^phase (\w+) step=(\d+) fields=(\d+)-(\d+) frames=(\d+) readings=(\d+)$")
EDGE = re.compile(r"^edge (\d+) ([0-9a-f]{4})$")

# Button A down and up in turn, one change every 5 fields: no multiple of the 7 works, so each work gets some
FIRST_PRESS = 700
PRESS_FIELDS = 5
# The port's first byte (ST-169 table 3.10): 0 when pressed, A its bit 2
A_DOWN = 0xFF & ~0x04
RELEASED = 0xFF
INPUT_A = 0x0400
# The least changes a phase has to have shown
EDGES_LEAST = 25


def presses():
	"""The frame and the state of each change of the pad, True for A down."""
	return [(frame, i % 2 == 0) for i, frame in enumerate(range(FIRST_PRESS, FRAMES, PRESS_FIELDS))]


def read_phases(lines):
	"""{phase: (step, frames, readings, [(field, down)])}, and the frame number of field 0."""
	phases = {}
	origin = None
	edges = None
	for frame, line in lines:
		if m := FIELD.match(line):
			origin = frame - int(m.group(1))
		elif m := PHASE.match(line):
			edges = []
			phases[m.group(1)] = (int(m.group(2)), int(m.group(5)), int(m.group(6)), edges)
		elif (m := EDGE.match(line)) and edges is not None:
			edges.append((int(m.group(1)), int(m.group(2), 16) == INPUT_A))
	return phases, origin


def delays(edges, origin):
	"""The fields from each change of the pad to the read that saw it."""
	found = []
	for field, down in edges:
		frame = field + origin
		found.append(frame - max(p for p, state in presses() if p <= frame and state == down))
	return found


def explained(found, step):
	"""The delays that explain every change when only every step-th field reads: one waits up to step - 1 more."""
	return [d for d in range(max(found) + 1) if all(d <= got < d + step for got in found)]


def main():
	parser = argparse.ArgumentParser(description="The field a loop sees each press in (#998).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"pad_frame: {e}")
		return 2
	if run.kind != "native":
		print("pad_frame: --sci-out is the native emulator's", file=sys.stderr)
		return 2

	base = None
	try:
		sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-pad-frame-")
		sci_project.build(entries, sdk / "tests" / "pad_frame", base)
		steps = [{"frame": 1, "set": {"peripheral1": "pad", "pad1a": RELEASED, "pad1b": RELEASED}}]
		steps += [{"frame": frame, "set": {"pad1a": A_DOWN if down else RELEASED}} for frame, down in presses()]
		(base / "input.json").write_text(json.dumps(steps), encoding="utf-8")
		lines = sci_project.run_disc_frames(run, base, "pad_frame", FRAMES,
			extra=("--input", str(base / "input.json")), until=LAST_LINE)
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	phases, origin = read_phases(lines)
	if origin is None or LAST_LINE not in (line for _, line in lines):
		print("FAIL: the program didn't get to its end")
		return 1

	got = {}
	for name, (step, frames, readings, edges) in phases.items():
		found = delays(edges, origin)
		got[name] = (found, explained(found, step) if found else [], frames, readings)
		counts = ", ".join(f"{found.count(d)} of {d}" for d in sorted(set(found)))
		print(f"     {name}: {len(found)} changes, fields of delay: {counts}; one delay for all: "
			f"{got[name][1] or 'none'}; {readings} readings in {frames} frames")

	checks = [(f"{name}: at least {EDGES_LEAST} changes", len(found) >= EDGES_LEAST)
		for name, (found, _, _, _) in got.items()]
	early = got["early"][1]
	one = len(early) == 1
	checks += [
		("early, the default: one delay", one),
		("late, the default: one delay, a field less", one and got["late"][1] == [early[0] - 1]),
		("control: varied, the default, has both delays", one and set(got["varied"][0]) == {early[0] - 1, early[0]}),
		("control: varied_30, the default: no one delay explains it", got["varied_30"][1] == []),
		("steady_early: early's delay", got["steady_early"][1] == early),
		("steady_late: early's delay", got["steady_late"][1] == early),
		("steady_varied: early's delay, every change", got["steady_varied"][1] == early),
		("steady_varied_30: early's delay explains every change", one and early[0] in got["steady_varied_30"][1]),
	]
	checks += [(f"{name}: a new reading every frame", got[name][3] == got[name][2])
		for name in got if name.startswith("steady_")]

	failed = [text for text, ok in checks if not ok]
	for text, ok in checks:
		print(f"{'ok  ' if ok else 'FAIL'} {text}")
	print("pad_frame: " + (f"{len(failed)} failed" if failed else "passed"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
