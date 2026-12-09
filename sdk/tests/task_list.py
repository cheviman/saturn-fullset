"""
Name:         task_list.py
Description:  libtask's task list and work blocks (#570) on the native emulator: builds sdk/tests/task_list from a
              reference build of the sdk and runs its three discs, reading the lines main.c writes to Mednafen's
              debug port. Every line must be the one task_list.h's rules give (EXPECTED, each with the rule it
              follows): what each run called and in which order, each list's order, the counts, and which entry
              and block each take returned. task_list and task_list_copy (task_list.c built into the program) must
              give all of them; task_list_control, the copy with the run's step taken from the running task's own
              link, must not: a task that closes itself there skips the task after it. The control's program
              must differ from the copy's, or it changed nothing.
Version:      0.1.0
Created:      08-12-2026
Modified:     08-12-2026
Author:       Sebastian Toyos

    py sdk/tests/task_list.py reference [--keep FOLDER] [emulator options]

THE REFERENCE is external: the lines below were written from task_list.h's text, rule by rule, not taken from a run.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import framecheck
from sci_out import read_cache

# SDK discs reach their program around frame 664 with the US BIOS; the program's lines all come in its first frame.
FRAMES = 1200
DISCS = ("task_list", "task_list_copy", "task_list_control")
CONTROL = "task_list_control"
DONE = "task_list done"

# What main.c must write, in order, with TEST_TASKS 8 and TEST_BLOCKS 8. "Mark" is task_list.h's WHICH ENTRY OR
# BLOCK IS TAKEN: a take returns the first free one at or after the mark and puts the mark after it; a give puts the
# mark on what it gave back.
EXPECTED = [
	# _scenario_order. task_list_init: nothing in the list, all free, memory zeroed, marks at 0.
	"count init: list 0 free 8 blocks 8",
	"zero memory: 1",
	# Takes from init on: 0, 1, 2...
	"entry A: 0",
	"entry B: 1",
	"entry C: 2",
	# Added at the end: the list's order is the adds' order, and the run calls it in that order.
	"list abc: ABC",
	"run abc: ABC",
	"count abc: list 3 free 5 blocks 8",
	# D right after A; E after C, the last, so E is the new last.
	"entry D: 3",
	"entry E: 4",
	"list after: ADBCE",
	"run after: ADBCE",
	# Closed from outside a run: the middle (B), the first (A) and the last (E). The mark is on E's entry, 4.
	"list closed: DC",
	"run closed: DC",
	"count closed: list 2 free 6 blocks 8",
	# Free: 0, 1, 4, 5, 6, 7 with the mark on 4; past 7 back to 0; with none free, NULL and nothing changes.
	"entry F: 4",
	"entry G: 5",
	"entry H: 6",
	"entry I: 7",
	"entry J: 0",
	"entry K: 1",
	"entry L: none",
	"list full: DCFGHIJK",
	"count full: list 8 free 0 blocks 8",
	# _scenario_inside, after task_list_init: A closes itself, B adds X right after itself, C closes D (before its
	# turn), E closes C (already ran), F adds Y at the end.
	"entry A: 0",
	"entry B: 1",
	"entry C: 2",
	"entry D: 3",
	"entry E: 4",
	"entry F: 5",
	# X takes A's entry, given back by A's close (the mark on 0).
	"entry X: 0",
	# Y: D's close put the mark on 3, C's on 2.
	"entry Y: 2",
	# A closed itself: followed by B. X right after the running B: right after it. D closed before its turn: not
	# called. C closed after it ran: nothing changes. Y added at the end: called in this run, last.
	"run inside1: ABXCEFY",
	"list inside1: BXEFY",
	"count inside1: list 5 free 3 blocks 8",
	# The tasks stay: the next run calls the same ones in the list's order.
	"run inside2: BXEFY",
	# _scenario_edges, after task_list_init: P closes Q, the task after it and the last; the run ends at P.
	"entry P: 0",
	"entry Q: 1",
	"run closenext: P",
	"list closenext: P",
	# R, the last, adds S at the end while it runs: S is called in that run.
	"entry R: 1",
	"entry S: 2",
	"run lastadds: PRS",
	"list lastadds: PRS",
	# T, the last, closes itself and adds U at the end: U takes T's entry and is called in that run.
	"entry T: 3",
	"entry U: 3",
	"run lastcloses: PRSTU",
	"list lastcloses: PRSU",
	# V adds W after P, which already ran: W is called in the next run, not in this one.
	"entry V: 4",
	"entry W: 5",
	"run afterran1: PRSUV",
	"list afterran1: PWRSUV",
	"run afterran2: PWRSUV",
	"count edges: list 6 free 2 blocks 8",
	# _scenario_blocks, after task_list_init: the blocks are zero, taken 0 to 7 and then none.
	"entry P: 0",
	"zero blocks: 1",
	"take P: 0",
	"take P: 1",
	"take P: 2",
	"take P: 3",
	"take P: 4",
	"take P: 5",
	"take P: 6",
	"take P: 7",
	"take P: none",
	"count taken: list 1 free 7 blocks 0",
	# A give puts the mark on what it gave: the next take returns it, as its last holder left it.
	"give P 3: 1",
	"count gave3: list 1 free 7 blocks 1",
	"take P: 3",
	"kept 3: 1",
	# 5 then 2 given: the mark on 2; the take after 2 looks from 3 on and finds 5.
	"give P 5: 1",
	"give P 2: 1",
	"take P: 2",
	"take P: 5",
	# Q gives back a block that is P's: false, nothing changes; with every block P's, Q's take is NULL.
	"entry Q: 1",
	"give Q 0: 0",
	"take Q: none",
	"held P 8 Q 0",
	# P's close gives back its blocks the last one taken first: 5, 2, 3, 7, 6, 4, 1, 0. The mark ends on 0, the
	# first P took, so Q's takes go 0 to 7 (oldest first would have left it on 5).
	"count closedP: list 1 free 7 blocks 8",
	"take Q: 0",
	"take Q: 1",
	"take Q: 2",
	"take Q: 3",
	"take Q: 4",
	"take Q: 5",
	"take Q: 6",
	"take Q: 7",
	"count refilled: list 1 free 7 blocks 0",
	# R takes P's entry (the mark on 0) and closes Q from inside the run: Q's eight blocks come back.
	"entry R: 0",
	"run blocks: QR",
	"count closedQ: list 1 free 7 blocks 8",
]
PREFIX = "task_list "


def check(text):
	"""The faults of a disc's lines against EXPECTED: the first line that differs, or the count."""
	lines = [l[len(PREFIX):] for l in text.replace("\r", "").splitlines() if l.startswith(PREFIX)]
	if lines and lines[-1] == DONE[len(PREFIX):]:
		lines = lines[:-1]
	for i, (got, want) in enumerate(zip(lines, EXPECTED)):
		if got != want:
			return [f"line {i + 1}: {got!r}, not {want!r}"]
	if len(lines) != len(EXPECTED):
		return [f"{len(lines)} lines, not {len(EXPECTED)}"]
	return []


def run_disc(run, base, disc, image):
	"""Runs one disc and checks its lines. Returns 1 if it failed (the control: if it passed)."""
	text = base / f"{disc}.txt"
	png = base / f"{disc}.png"
	code, _, stderr = framecheck.run_emulator(run, image, FRAMES, png, extra_args=["--mednafen-debug", str(text)])
	if code != 0:
		print(f"FAIL {disc}: the emulator ended with {code}: {stderr.strip()[-400:]}")
		return 1
	lines = text.read_bytes().decode("latin-1")
	if DONE not in lines:
		print(f"FAIL {disc}: the program didn't end in {FRAMES} frames: {lines[-400:]!r}")
		return 1
	faults = check(lines)
	if disc == CONTROL:
		if faults:
			print(f"ok   {disc}: the control fails, as it must: {faults[0]}")
			return 0
		print(f"FAIL {disc}: the control passes, so the test can't tell a run that skips the task after a close")
		return 1
	for f in faults:
		print(f"FAIL {disc}: {f}")
	if faults:
		return 1
	print(f"ok   {disc}: {len(EXPECTED)} lines as task_list.h gives them")
	return 0


def main():
	parser = argparse.ArgumentParser(description="libtask's task list (#570) on the native emulator.")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"task_list.py: {e}")
		return 2
	if run.kind != "native":
		print("task_list.py: --mednafen-debug is the native emulator's (chevoz_headless)")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.reference).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"not found: {cache}")
		return 1
	entries = read_cache(cache)
	for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
		if not entries.get(name):
			print(f"FAIL: {name} not in CMakeCache.txt")
			return 1
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	print(f"sdk: {sdk}")

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-task_list-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		out = base / "build"
		configure = [cmake, "-S", str(Path(__file__).resolve().parent / "task_list"), "-B", str(out),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF",
			"-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN",
				"LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		r = subprocess.run(configure, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(configure, r))
			return 1
		build = [cmake, "--build", str(out), "--target"] + [f"{d}_disc" for d in DISCS]
		r = subprocess.run(build, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(build, r))
			return 1

		failed = 0
		# The control must have changed the program: the copy's and the control's differ by the step alone.
		programs = [out / f"{d}.bin" for d in ("task_list_copy", CONTROL)]
		missing = [p for p in programs if not p.is_file()]
		if missing:
			print(f"FAIL: no program {missing[0]}")
			failed += 1
		elif programs[0].read_bytes() == programs[1].read_bytes():
			print(f"FAIL {CONTROL}: its program is the copy's: the step it changes isn't in it")
			failed += 1
		else:
			print(f"ok   {CONTROL}: its program differs from task_list_copy's")
		for disc in DISCS:
			failed += run_disc(run, base, disc, out / f"{disc}.cue")
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)

	print(f"{'PASS' if not failed else 'FAIL'}: task_list, {failed} failed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
