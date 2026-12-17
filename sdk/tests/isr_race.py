#!/usr/bin/env python3
"""
Name:         isr_race.py
Description:  The test of the interrupt races (#761, #762, #781, #805): builds sdk/tests/isr_race's discs against
              a reference build of the SDK, runs them on the native emulator and reads their debug log.
Version:      0.3.1
Created:      14-12-2026
Modified:     16-12-2026 (0.3.1: frames counted from power on with the console drive's boot, #832),
              15-12-2026 (0.3.0: the callback disc's call cases, #805)
Author:       Sebastian Toyos

The discs:
    timer, callback and dual. Each runs the library's setter and its control, the setter as it was before its issue, copied
    in the disc.
    The timer disc (#761), for SCU timers 0 and 1: with the timer masked and a handler from before in, it waits for a
    fire, waits a little longer each attempt (512 attempts, every wait of a line's sweep twice) and calls the setter
    with a new handler. Before #761 the setter unmasked and then stored, so a fire between the two went to the handler
    from before; the library's must give every first call to the new one. A fire already waiting at the call proves
    nothing: the BIOS's unmask resets the IST bit of what it unmasks (BIOS 1.01a on the native, 14-12-2026), so the
    sweep is what puts a fire inside the window. The control must catch the old handler first at least once.
    The callback disc (#762): an FRT interrupt every few hundred cycles calls a callback_t slot while the program sets
    it in a loop, two pairs of handler and work in turn; each handler counts a "mixed" call when its work is not its
    own. The control (two plain stores) must catch mixed pairs; the library's callback_set, which stores the pair with
    the interrupts masked, must not. Then the call cases (#805), the other way round: the program calls the slot in a
    loop with SR's mask at 4, as a handler of a level-4 interrupt runs, while the FRT, at 8, sets the other pair at
    each fire. The control (callback_call before #805, two plain loads) must catch mixed pairs; the library's
    callback_call, which reads the pair with the interrupts masked, must not.
    The dual disc (#781): the slave sets a callback_t in a loop, two pairs in turn, each set with a work of its own
    whose index tells the set's generation, while the master's FRT interrupt calls it; a call is "mixed" when its
    handler and work are of two pairs, and "stale" when its pair is older than the slave's last finished set before
    the interrupt read the slot. Two controls: "before" (#762's setter and the plain cached read: the master's cache
    keeps the pair it read first, so it must catch stale calls) and "through" (the read through the cache-through
    address with no lock, which must catch mixed ones); the library's callback_set and callback_call must catch
    neither. Then the slave adds callbacks to a list while the master's interrupt takes them: the library's add and
    callback_list_process_clear must call every add once; the control, the add and the process and clear as they
    were, must lose some (or give up adds, when the slave's cache keeps a cleared slot taken).

    py sdk/tests/isr_race.py <reference> [--keep FOLDER] [emulator options]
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

HERE = Path(__file__).resolve().parent
PROJECT = HERE / "isr_race"

# The frames each disc runs: the SDK's discs reach main near frame 855 (sgl_system.py); both discs printed "done" by
# 1200 on the native (14-12-2026) with the ODE: the timer disc's timer 0 attempts wait up to a field each, the
# callback disc's loops some 40 fields
FRAMES = 1680
# The discs to run
DISCS = ("timer", "callback", "dual")
# The timer cases, in the order they are judged
TIMERS = ("t0", "t1")
# The interrupt must land in the loop many times for a mixed pair to have a chance
MIN_CALLS = 1000


def read_log(path):
	"""The debug log's lines."""
	return path.read_bytes().decode("ascii", errors="replace").splitlines()


def parse_fields(words):
	"""key=value words as a dict, the values that are numbers as ints."""
	fields = {}
	for word in words:
		key, _, value = word.partition("=")
		fields[key] = int(value) if value.isdigit() else value
	return fields


def parse_lines(lines, kind):
	"""The lines that start with kind ("case", "race", "call", "dual" or "list"): name -> their key=value fields."""
	found = {}
	for line in lines:
		parts = line.split()
		if len(parts) >= 2 and parts[0] == kind:
			found[parts[1]] = parse_fields(parts[2:])
	return found


def judge_timer(cases):
	"""Problems with the timer disc's results, empty when right."""
	problems = []
	for name in (n for t in TIMERS for n in (f"{t}_before", t)):
		c = cases.get(name)
		if c is None:
			problems.append(f"{name}: missing")
			continue
		# Every attempt saw its fire and then a first call, or it judged nothing
		if c.get("timeouts") != 0 or c.get("none") != 0:
			problems.append(f"{name}: {c.get('timeouts')} attempts with no fire, {c.get('none')} with no call after "
				"the setter")
		if name.endswith("_before") and not c.get("old_first"):
			problems.append(f"{name}: the order before #761 gave the old handler no first call in {c.get('attempts')} "
				"attempts: no fire landed between its unmask and its store, so the disc can't see the race")
		elif not name.endswith("_before") and c.get("old_first") != 0:
			problems.append(f"{name}: the old handler had the first call in {c.get('old_first')} of "
				f"{c.get('attempts')} attempts (at {c.get('hits')}): the handler must be stored before the unmask")
	return problems


def judge_callback(races):
	"""Problems with the callback disc's results, empty when right."""
	problems = []
	if "before" not in races:
		problems.append("before: missing")
	else:
		r = races["before"]
		if r["mixed"] == 0:
			problems.append("before: the control caught no mixed pair, so the disc can't see one")
		if r["calls"] < MIN_CALLS:
			problems.append(f"before: calls {r['calls']} < {MIN_CALLS}, not enough for a race")
	if "callback_set" not in races:
		problems.append("callback_set: missing")
	else:
		r = races["callback_set"]
		if r["mixed"] != 0:
			problems.append(f"callback_set: mixed {r['mixed']}, the library's setter must not race")
		if r["calls"] < MIN_CALLS:
			problems.append(f"callback_set: calls {r['calls']} < {MIN_CALLS}, not enough for a race")
	return problems


def judge_call(calls):
	"""Problems with the callback disc's call cases (#805), empty when right."""
	problems = []
	for name in ("call_before", "call"):
		if name not in calls:
			problems.append(f"{name}: missing")
			continue
		r = calls[name]
		if r.get("sets", 0) < MIN_CALLS:
			problems.append(f"{name}: sets {r.get('sets')} < {MIN_CALLS}, not enough for a race")
		if name == "call_before" and r.get("mixed", 0) == 0:
			problems.append("call_before: the control caught no mixed pair, so the disc can't see one")
		elif name == "call" and r.get("mixed") != 0:
			problems.append(f"call: mixed {r.get('mixed')} in {r.get('calls')} calls: a set from a higher interrupt "
				"must not come between callback_call's loads")
	return problems


def judge_dual(duals, lists):
	"""Problems with the dual disc's results, empty when right."""
	problems = []
	for name in ("before", "through", "library"):
		d = duals.get(name)
		if d is None:
			problems.append(f"{name}: missing")
			continue
		if d.get("timeout") != 0:
			problems.append(f"{name}: the slave never said it was done")
		if d.get("calls", 0) < MIN_CALLS:
			problems.append(f"{name}: calls {d.get('calls')} < {MIN_CALLS}, not enough for a race")
		if name == "before" and d.get("stale", 0) + d.get("mixed", 0) == 0:
			problems.append("before: the control caught no stale or mixed call, so the disc can't see the race")
		elif name == "through" and d.get("mixed", 0) == 0:
			problems.append("through: the control caught no mixed pair, so the disc can't see the lock's race")
		elif name == "library" and (d.get("mixed") != 0 or d.get("stale") != 0):
			problems.append(f"library: mixed {d.get('mixed')} stale {d.get('stale')} in {d.get('calls')} calls: "
				"callback_set on the slave must not race the master's callback_call")
	for name in ("list_before", "list"):
		r = lists.get(name)
		if r is None:
			problems.append(f"{name}: missing")
			continue
		if r.get("timeout") != 0:
			problems.append(f"{name}: the slave never said it was done")
		lost = r.get("added", 0) != r.get("called", 0) or r.get("gave_up", 0) != 0 or r.get("mixed", 0) != 0
		if name == "list_before" and not lost:
			problems.append("list_before: the control called every add once, so the disc can't see the race")
		elif name == "list" and (lost or r.get("added") != r.get("adds")):
			problems.append(f"list: {r.get('adds')} adds, {r.get('added')} added, {r.get('called')} called, "
				f"{r.get('gave_up')} given up, {r.get('mixed')} mixed: every add must be called once")
	return problems


def check_disc(run, base, disc):
	"""Runs a disc. Returns (problems, lines)."""
	folder = base / ("run-" + disc)
	folder.mkdir(parents=True, exist_ok=True)
	log = folder / "debug.log"
	log.unlink(missing_ok=True)
	code, lines, _ = framecheck.run_emulator(run, base / "build" / f"isr_race_{disc}.cue", FRAMES,
		folder / "frame.png", extra_args=["--mednafen-debug", str(log)])
	if code != 0:
		return [f"emulator exit {code}: {lines[-1] if lines else 'no frame'}"], lines
	if not log.is_file():
		return ["no debug log"], lines
	text = read_log(log)
	problems = []
	if "done" not in text:
		problems.append("the disc never finished (no 'done' in the log)")
	return problems, text


def main():
	parser = argparse.ArgumentParser(description="The test of the interrupt races (#761, #762, #781).")
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"isr_race: {e}")
		return 2
	if run.kind != "native":
		print("isr_race: the native emulator is required (--mednafen-debug)")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.reference).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"FAIL: {cache} not found")
		return 1
	entries = read_cache(cache)
	sdk = Path(entries["CMAKE_HOME_DIRECTORY"]).resolve()
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	keep = Path(args.keep).resolve() if args.keep else None
	base = keep or Path(tempfile.mkdtemp(prefix="janus-isr-race-"))
	base.mkdir(parents=True, exist_ok=True)
	failures = []

	try:
		configure = [cmake, "-S", PROJECT, "-B", base / "build", "-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"], f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN",
				"LIBYAUL_IP_DIR", "SATURN_M68K_TOOLCHAIN"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		for cmd in (configure, [cmake, "--build", base / "build"]):
			r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
			if r.returncode:
				print(f"FAIL: {buildlog.command_failure([str(c) for c in cmd], r)}")
				return 1

		for disc in DISCS:
			problems, lines = check_disc(run, base, disc)
			failures.extend(f"{disc}: {p}" for p in problems)
			if disc == "timer":
				cases = parse_lines(lines, "case")
				for name, c in cases.items():
					print(f"{name}: " + " ".join(f"{k}={v}" for k, v in c.items()))
				failures.extend(f"timer: {p}" for p in judge_timer(cases))
			elif disc == "callback":
				races = parse_lines(lines, "race")
				for name, r in races.items():
					print(f"{name}: " + " ".join(f"{k}={v}" for k, v in r.items()))
				failures.extend(f"callback: {p}" for p in judge_callback(races))
				calls = parse_lines(lines, "call")
				for name, r in calls.items():
					print(f"{name}: " + " ".join(f"{k}={v}" for k, v in r.items()))
				failures.extend(f"callback: {p}" for p in judge_call(calls))
			elif disc == "dual":
				duals = parse_lines(lines, "dual")
				lists = parse_lines(lines, "list")
				for name, r in list(duals.items()) + list(lists.items()):
					print(f"{name}: " + " ".join(f"{k}={v}" for k, v in r.items()))
				failures.extend(f"dual: {p}" for p in judge_dual(duals, lists))
	except (RuntimeError, OSError, ValueError, buildtree.JanusError) as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)

	for f in failures:
		print(f"FAIL: {f}")
	print("ok" if not failures else f"FAIL {len(failures)}")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
