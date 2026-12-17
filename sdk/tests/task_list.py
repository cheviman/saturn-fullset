"""
Name:         task_list.py
Description:  libtask's task list and work blocks (#570) on the native emulator: builds sdk/tests/task_list from a
              reference build of the sdk and runs its five discs, reading the lines main.c writes to Mednafen's
              debug port. Every line must be the one task_list.h's rules give (EXPECTED, each with the rule it
              follows): what each run called and in which order, each list's order, the counts, and which entry
              and block each take returned. task_list and task_list_copy (task_list.c built into the program) must
              give all of them; task_list_control, the copy with the run's step taken from the running task's own
              link, must not: a task that closes itself there skips the task after it. The control's program
              must differ from the copy's, or it changed nothing. task_list_over and task_list_over_control do
              the same for a list over the caller's memory (over.c, EXPECTED_OVER, #578): the control, over a copy
              of task_list.h whose free stack is taken as a queue, must fail, and its program differ.
Version:      0.2.3
Created:      08-12-2026
Modified:     16-12-2026 (0.2.3: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.2: the tree's Janus, buildtree.janus_args, #622)
              08-12-2026 (0.2.0: the list over the caller's memory, #578)
              09-12-2026 (0.2.1: task_list_over's refusals at the capacity, 46 lines, #578)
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
import buildtree
import framecheck
from sci_out import read_cache

# SDK discs reach their program near frame 855; the program's lines all come in its first frame.
FRAMES = 1380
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

# A list over the caller's memory (#578, task_list.h's A LIST OVER THE CALLER'S MEMORY): over.c's lines, with 8
# entries and 8 blocks, the entries' stack taken at the signed count and given at the unsigned one, functions with
# no argument; the second list (_kept) with functions given their entry. An entry or block is its index; "mark" is
# the value the program left where the list must write nothing.
OVER_DISCS = ("task_list_over", "task_list_over_control")
OVER_CONTROL = "task_list_over_control"
OVER_DONE = "task_list over done"
OVER_PREFIX = "task_list over "
EXPECTED_OVER = [
	# THE MEMORY: start writes first and last NULL, not running, no byte of the entries or blocks; THE FREE STACK:
	# slot i is the pool's entry i, the count the pool's count.
	"start: first - last - now mark free 8 8",
	"slots: 01234567 01234567",
	"bytes: 0",
	# THE FREE STACK: a take returns slots[count - 1] and writes nothing in the entry; the last given back is the
	# first taken. Given back 6 then 7, the slots are as start left them.
	"take: 7 6",
	"take bytes: 0",
	"give take: 7",
	"slots back: 01234567 free 8",
	# THE LINKS: C after A, D after B (the last, so D is the new last); each add writes func, blocks NULL and the
	# links, and nothing of the user bytes.
	"entry A: 7",
	"entry B: 6",
	"entry C: 5",
	"entry D: 4",
	"list abcd: first A last D order ACBD back -ACB",
	"fields: func 1 blocks ---- bytes 0",
	# THE RUN: running is each entry in turn and keeps the last; the function finds its entry there.
	"run plain: ACBD now D",
	# C unlinks itself and is given back (slot 4): its own next still holds B, so the run goes on with B.
	"run selfC: ACBD now D",
	"list selfC: first A last D order ABD back -AB",
	# A adds E at the end (C's entry, the last given back) and E runs in this run; B adds F after itself (slot 3),
	# which runs right after it.
	"entry E: 5",
	"entry F: 3",
	"run adds: ABFDE now E",
	"list adds: first A last E order ABFDE back -ABFD",
	# B unlinks F, the one after it, before its turn: B's next is then D, and F doesn't run.
	"run nextF: ABDE now E",
	"list nextF: first A last E order ABDE back -ABD",
	# E adds G after D, which already ran: G runs in the next run, not this one. G takes F's entry, 3.
	"entry G: 3",
	"run afterD: ABDE now E",
	"list afterD: first A last E order ABDGE back -ABDG",
	# G unlinks itself and then E: G's own next still holds E, so E runs, though it's out of the list.
	"run selfG: ABDGE now E",
	"list selfG: first A last D order ABD back -AB",
	# Given back so far: C, F, G, E against the takes: 5 entries free; no block taken.
	"free run: 5 8",
	# An empty run calls nothing and writes nothing: running keeps what the program left.
	"list empty: first - last - order none back none",
	"run empty: none now mark",
	# THE BLOCKS: a take is slots[count - 1] with its chain link NULL; H's chain 7, 6, 5 given back in its order
	# goes at slots 5, 6, 7; the next take is the last given back, and a give and a take return it again. H takes
	# the last entry given back by the empty scenario (D's, 4).
	"block take: 7 6 5 links ---",
	"entry H: 4",
	"chain: 01234765 free 8",
	"block again: 5 5",
	"free blocks: 8 8",
	# THE FREE STACK's capacity, 4: a take refuses 0 and a count above 4 (5, FFFF), the count left; at 3 it reads
	# slot 2, at 4 slot 3. A give at 3 writes slot 3 and returns true; at 4 or FFFF it returns false and writes
	# nothing. THE BLOCKS: a chain of 0, 1, 2 given from 0 goes whole into slots 0 to 2; from 2, 0 and 1 go into
	# slots 2 and 3 and the chain stops at 2, which it returns, the count at 4.
	"rule take 0000: - 0000",
	"rule take 0003: 2 0002",
	"rule take 0004: 3 0003",
	"rule take 0005: - 0005",
	"rule take ffff: - ffff",
	"rule give 0003: 1 3 0004",
	"rule give 0004: 0 - 0004",
	"rule give ffff: 0 - ffff",
	"rule chain 0000: 012 rest - 0003",
	"rule chain 0002: 01- rest 2 0004",
	# THE FUNCTION without TASK_LIST_FUNC_NO_ARGUMENT: each is given its entry, the one at running. K unlinks itself
	# and then L: K's own next still holds L, so L runs, then M; running keeps M.
	"arg run: KLM now M",
]


def check(text, expected=EXPECTED, prefix=PREFIX, done=DONE):
	"""The faults of a disc's lines against its expected lines: the first line that differs, or the count."""
	lines = [l[len(prefix):] for l in text.replace("\r", "").splitlines() if l.startswith(prefix)]
	if prefix == PREFIX:
		# over.c's lines are its own disc's; main.c writes none of them.
		lines = [l for l in lines if not l.startswith(OVER_PREFIX[len(PREFIX):])]
	if lines and lines[-1] == done[len(prefix):]:
		lines = lines[:-1]
	for i, (got, want) in enumerate(zip(lines, expected)):
		if got != want:
			return [f"line {i + 1}: {got!r}, not {want!r}"]
	if len(lines) != len(expected):
		return [f"{len(lines)} lines, not {len(expected)}"]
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
	over = disc in OVER_DISCS
	done = OVER_DONE if over else DONE
	expected = EXPECTED_OVER if over else EXPECTED
	faults = check(lines, expected, OVER_PREFIX, OVER_DONE) if over else check(lines)
	if done not in lines:
		# A control is judged by a line it printed that differs: over.c's queue, shifting a whole 16-bit count of
		# slots at the rules' FFFF, never gets to the end.
		if (disc in (CONTROL, OVER_CONTROL)) and faults and not faults[0].endswith(" lines, not " + str(len(expected))):
			print(f"ok   {disc}: the control fails, as it must, and doesn't end: {faults[0]}")
			return 0
		print(f"FAIL {disc}: the program didn't end in {FRAMES} frames: {lines[-400:]!r}")
		return 1
	if disc in (CONTROL, OVER_CONTROL):
		if faults:
			print(f"ok   {disc}: the control fails, as it must: {faults[0]}")
			return 0
		what = "a free stack taken as a queue" if over else "a run that skips the task after a close"
		print(f"FAIL {disc}: the control passes, so the test can't tell {what}")
		return 1
	for f in faults:
		print(f"FAIL {disc}: {f}")
	if faults:
		return 1
	print(f"ok   {disc}: {len(expected)} lines as task_list.h gives them")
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
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		r = subprocess.run(configure, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(configure, r))
			return 1
		build = [cmake, "--build", str(out), "--target"] + [f"{d}_disc" for d in DISCS + OVER_DISCS]
		r = subprocess.run(build, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(build, r))
			return 1

		failed = 0
		# Each control must have changed the program: the copy's and the control's differ by the step alone
		# (main.c); task_list_over's and its control's by the stack's take alone (over.c, task_list.h).
		for copy, control in (("task_list_copy", CONTROL), ("task_list_over", OVER_CONTROL)):
			programs = [out / f"{d}.bin" for d in (copy, control)]
			missing = [p for p in programs if not p.is_file()]
			if missing:
				print(f"FAIL: no program {missing[0]}")
				failed += 1
			elif programs[0].read_bytes() == programs[1].read_bytes():
				print(f"FAIL {control}: its program is the copy's: what it changes isn't in it")
				failed += 1
			else:
				print(f"ok   {control}: its program differs from {copy}'s")
		for disc in DISCS + OVER_DISCS:
			failed += run_disc(run, base, disc, out / f"{disc}.cue")
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)

	print(f"{'PASS' if not failed else 'FAIL'}: task_list, {failed} failed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
