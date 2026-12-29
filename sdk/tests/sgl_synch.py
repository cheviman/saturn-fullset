#!/usr/bin/env python3
"""
Name:         sgl_synch.py
Description:  When a frame's list goes to the VDP1 with libsgl's slSynch: the programs of
              spec/sgl/records/synch_late.txt made again on libsgl, with table 3, SynchCount and the V-blanks compared
              at the record's lines (#550)
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

    py sdk/tests/sgl_synch.py --rule
    py sdk/tests/sgl_synch.py <build> [--keep FOLDER] [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH]
        [--bios-dir DIR]

<build> is the sdk's build tree: its toolchain and host tools build sdk/tests/sgl_synch, a project outside sdk/, in a
temporary folder (or --keep's). The record's runs, their SynchConst, how late each late frame is and the order of
their cases are read from the record's heads, and the lines from the record itself; nothing of it is copied here. A
line is compared by its frame and moment: SynchCount, the V-blank-ins and V-blank-outs counted, and table 3's CMDCTRL
and CMDCOLR. The line's VCNT isn't compared.

Two controls must fail, each a disc that links a copy of libsgl's system.c with one thing changed: "waits", where
only a slSynch that waits leaves its list waiting, and "any", where any V-blank-out sends the waiting list, whatever
SynchCount holds. Each control runs the runs where the model says it fails.

--rule needs no build and no emulator: a model of the frame (the V-blanks, SynchCount and the list that waits) plays
the record's programs and compares its own lines with the record's: the rule, the two controls, and libsgl before
#550, whose count stepped at the V-blank-in.
"""

import argparse
import re
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import framecheck
import sci_project

RECORD = Path(__file__).resolve().parents[2] / "spec" / "sgl" / "records" / "synch_late.txt"

# The record's program: its frames, the late ones (every 15 from frame 10, records/synch_late.txt's head) and table
# 3's CMDCOLR, 100H plus the frame whose list it is.
FRAME_LAST = 88
LATE_FIRST, LATE_EVERY = 10, 15
COLOR_BASE = 0x100
FRAMES = 4000		# the most a run lasts: it stops at its "end"
CONTROLS = ("waits", "any")
AT_ONCE_CASES = (1, 3, 4)	# the cases whose wait starts right after slSynch (records/synch_late.txt's head)
RUN_HEAD = re.compile(r"## run (\w+): c (\d+), (\d+) V-blank-ins( and line 60)?, cases ([0-5 ]+)$")
LINE = re.compile(r"(\d+) ([sch]) (-?\d+) (\d+) (\d+) (\d+) ([0-9A-F]{4}) ([0-9A-F]{4})$")


def record():
	"""{run: (synch_const, late_ins, line_60, cases, {(frame, moment): (count, ins, outs, ctrl, colr)})}."""
	runs = {}
	current = None
	for text in RECORD.read_text(encoding="utf-8").splitlines():
		head = RUN_HEAD.match(text)
		if head:
			current = {}
			runs[head.group(1)] = (int(head.group(2)), int(head.group(3)), bool(head.group(4)),
				[int(c) for c in head.group(5).split()], current)
			continue
		if not text or text.startswith("#"):
			continue
		m = LINE.match(text)
		if m is None or current is None:
			raise sci_project.ProjectError(f"FAIL: {RECORD.name}: a line not understood: {text}")
		frame, moment, count, ins, outs, _line, ctrl, colr = m.groups()
		current[(int(frame), moment)] = (int(count), int(ins), int(outs), int(ctrl, 16), int(colr, 16))
	if not runs or any(not run[4] for run in runs.values()):
		raise sci_project.ProjectError(f"FAIL: {RECORD.name} has no runs, or a run with no lines")
	return runs


def listed(frame):
	"""Whether the record has lines of this frame: the one before each late one, the late one and the three after."""
	return any(late - 1 <= frame <= late + 3 for late in range(LATE_FIRST, FRAME_LAST, LATE_EVERY))


class Model:
	"""The frame as the V-blanks move it. blank: the next V-blank is a V-blank-out. variant: rule, waits, any or
	before (libsgl before #550)."""

	def __init__(self, synch_const, variant):
		self.fields = synch_const
		self.variant = variant
		self.count = synch_const - 1
		self.blank = False
		self.ins = self.outs = 0
		self.waiting = None
		self.table = None

	def _step(self):
		if self.count > 0:
			self.count -= 1
		elif self.fields > 1:		# SynchConst above 1 with a positive third argument: below 0 (system.md)
			self.count -= 1

	def vblank(self):
		"""The next V-blank; true for a V-blank-out."""
		out = self.blank
		self.blank = not out
		if not out:
			self.ins += 1
			if self.variant == "before":
				self._step()
			return False
		if self.waiting is not None and (self.variant == "before" or self.count <= 0):
			self.table, self.waiting = self.waiting, None
		if self.variant != "before":
			self._step()
			if self.variant == "any" and self.waiting is not None:
				self.table, self.waiting = self.waiting, None
		self.outs += 1
		return True

	def synch(self, frame):
		"""true when it waited: it returns at a V-blank-out, with TVSTAT's VBLANK still 1."""
		count = self.count
		if self.variant in ("rule", "any") or count >= 0:
			self.waiting = frame
		if count < 0:
			self.count = count + self.fields
			return False
		if self.variant == "before":
			# The count read at 0 inside the V blank, where it stays at 0, waits for no V-blank-in
			if not (count == 0 and self.fields == 1 and self.blank):
				target = self.ins + count + 1
				while self.ins < target:
					self.vblank()
			while not self.vblank():
				pass
		else:
			target = self.outs + count + 1
			while self.outs < target:
				self.vblank()
		self.count = self.fields - 1
		return True


def play(run, variant):
	"""The record's program on the model: {(frame, moment): values}."""
	synch_const, late_ins, line_60, cases, _lines = run
	model = Model(synch_const, variant)
	marks = {}

	def table():
		return 0 if model.table is None else COLOR_BASE + model.table

	def mark(frame, moment, outs):
		marks[(frame, moment)] = (model.count, model.ins, outs, 0, table())

	def wait(frame, until_in, outs_wanted, waited):
		# A slSynch that waited returns inside the V blank it returned at, and the record's program counts that
		# V-blank-out too when it waits at once (the V-blank-ins of its h lines in run f1); in cases 2 and 5, which
		# draw the next frame's sprite first, the blank has ended by then
		seen, start_ins, shown = int(waited), model.ins, table()
		while (model.ins == start_ins) if until_in else (seen < outs_wanted):
			if model.vblank():
				if table() != shown:
					shown = table()
					mark(frame, "c", seen)
				seen += 1
		return seen

	for frame in range(FRAME_LAST + 1):
		late = frame >= LATE_FIRST and (frame - LATE_FIRST) % LATE_EVERY == 0
		if late:
			target = model.ins + late_ins
			while model.ins < target:
				model.vblank()
			if line_60:
				while model.blank:
					model.vblank()
		waited = model.synch(frame)
		if listed(frame):
			mark(frame, "s", 0)
		if late:
			case = cases[(frame - LATE_FIRST) // LATE_EVERY]
			if case == 0:
				continue
			# Cases 2 and 5 draw the next frame's sprite before the wait, which changes nothing the model holds
			seen = wait(frame, case == 3, 2 if case in (4, 5) else 1, waited and case in AT_ONCE_CASES)
			mark(frame, "h", seen)
	return marks


def differences(want, got):
	"""The lines that differ, one a string: missing, extra or with other values."""
	wrong = []
	for key in sorted(set(want) | set(got)):
		if want.get(key) != got.get(key):
			wrong.append(f"frame {key[0]} {key[1]}: {got.get(key)}, the record has {want.get(key)}")
	return wrong


def table_differences(want, got):
	"""How many of the record's lines have another table 3 than got's."""
	return sum(1 for key, value in want.items() if key not in got or got[key][4] != value[4])


def rule(runs):
	"""--rule: the model against the record. Returns {variant: lines that differ, per run}."""
	results = {variant: {} for variant in ("rule", *CONTROLS, "before")}
	lines = sum(len(run[4]) for run in runs.values())
	for variant, per_run in results.items():
		tables = 0
		for name, run in runs.items():
			got = play(run, variant)
			per_run[name] = len(differences(run[4], got))
			tables += table_differences(run[4], got)
		print(f"model {variant}: {sum(per_run.values())} of {lines} lines differ, table 3 at {tables}; by run "
			+ " ".join(f"{name}:{n}" for name, n in per_run.items()))
	return results


def read_marks(lines):
	marks = {}
	for line in lines:
		m = re.fullmatch(r"M (\d+) ([sch]) (-?\d+) (\d+) (\d+) ([0-9A-F]{4}) ([0-9A-F]{4})", line.strip())
		if m:
			frame, moment, count, ins, outs, ctrl, colr = m.groups()
			marks[(int(frame), moment)] = (int(count), int(ins), int(outs), int(ctrl, 16), int(colr, 16))
	if "end" not in (line.strip() for line in lines):
		raise sci_project.ProjectError(f"FAIL: the program printed {len(marks)} lines and no end")
	return marks


def main():
	parser = argparse.ArgumentParser(description="libsgl's slSynch against spec/'s record of a late frame (#550).")
	parser.add_argument("build", nargs="?", help="the sdk's build tree")
	parser.add_argument("--rule", action="store_true", help="only the model against the record, on the PC")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run there and leave it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		runs = record()
		results = rule(runs)
	except sci_project.ProjectError as e:
		print(e)
		return 1
	if sum(results["rule"].values()) or any(sum(results[control].values()) == 0 for control in CONTROLS):
		print("FAIL: the model of the rule must give the record, and each broken one must not")
		return 1
	if args.rule:
		print("PASS")
		return 0
	if args.build is None:
		print("sgl_synch: the sdk's build tree is needed without --rule")
		return 2
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_synch: {e}")
		return 2

	discs = {}		# disc: (run's name, control or "none")
	for name in runs:
		discs[f"sgl_synch_{name}"] = (name, "none")
		for control in CONTROLS:
			if results[control][name]:
				discs[f"sgl_synch_{name}_{control}"] = (name, control)

	def definition(disc):
		synch_const, late_ins, line_60, cases, _lines = runs[discs[disc][0]]
		return f"{disc}:{synch_const}:{late_ins}:{int(line_60)}:{','.join(str(c) for c in cases)}:{discs[disc][1]}"

	base = None
	try:
		_sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-sgl-synch-")
		sci_project.build(entries, Path(__file__).resolve().parent / "sgl_synch", base,
			["-DSGL_SYNCH_DISCS=" + ";".join(definition(disc) for disc in discs)])
		with ThreadPoolExecutor(max_workers=8) as pool:
			got = dict(zip(discs, pool.map(
				lambda disc: read_marks(sci_project.run_disc(run, base, disc, FRAMES, until="end")), discs)))
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	failed = 0
	for disc, (name, control) in discs.items():
		wrong = differences(runs[name][4], got[disc])
		if control == "none":
			failed += bool(wrong)
			print(f"{'FAIL' if wrong else 'ok  '} {disc}: {len(runs[name][4])} lines, {len(wrong)} differ")
			for line in wrong[:12]:
				print(f"     {line}")
		else:
			failed += not wrong
			print(f"{'ok  ' if wrong else 'FAIL'} {disc}: {len(wrong)} lines differ (the model: {results[control][name]})")
	print("PASS" if failed == 0 else f"FAIL {failed}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
