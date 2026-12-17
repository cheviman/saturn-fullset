#!/usr/bin/env python3
"""
Name:         rotation_center_perf.py
Description:  The two centers a rotation table's translation counts from (#825): builds sdk/tests/rotation_center_perf
              from a reference build of the sdk, runs its disc on the native emulator with --sci-out and gives the
              cycles a call of Janus's vdp2_scrn_rotation_matrix_set (the table's Cx and Cy) and
              vdp2_scrn_rotation_matrix_center_set (a kept center, libsgl's), interleaved and counterbalanced, rep by
              rep, with two controls, and libsgl's slScrMatSet for scale.
Version:      0.1.1
Created:      15-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              15-12-2026
Author:       Sebastian Toyos

Each interval is many calls over the same eight matrices, so an FRT tick (8 cycles at phi/8) is a small fraction of a
cycle a call. The two centers take each position: the table's runs first in even reps, the kept one in odd ones, and
the difference is read rep by rep. The controls: the table's call in both slots, which must read about 0 (the floor),
and the table's call against itself with eight NOPs after it, which must read at least 8 cycles a call (a NOP is one
state at the least), the same in every rep (what the probe sees of a difference it knows). Every interval runs at
interrupt mask 15 and under one FRC wrap. The report says which center is faster and by how much; it fails only on the
controls, so it doesn't fossilize the number it measures.

    py sdk/tests/rotation_center_perf.py <reference build of the sdk> [--emulator ...]
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
import sci_project
from sci_out import parse_sci_out, read_cache

# The disc's intervals take a few seconds of the console's time at most; FRAMES is only the cap (#621).
FRAMES = 3180
# The program's last line on the SCI, its main's printf("done\n") before it loops: the runs stop at the end of the
# frame it went out in (#621).
LAST_LINE = "done"
# The NOPs main.c's _time_padded puts after each call: one state each at the least (SH7604 hardware manual's
# instruction table), so the pad control must read PAD_CYCLES or more in every rep, and the same in all of them within
# PAD_SPREAD. //? The native reads 12: the NOPs follow the call's last two stores, write-through to work RAM-H, and
# what the console takes there isn't measured; the floor is what the hardware fact gives.
PAD_CYCLES = 8
PAD_SPREAD = 0.25
# The floor control's bound: the same call in both slots, cycles a call.
SAME_TOLERANCE = 0.25
# Below this, two values a call are read as equal (a tick is 8 / 2048 of a cycle a call).
EQUAL = 0.001
REPS_MIN = 8
# One FRC wrap: the disc times each interval at interrupt mask 15, where cpu_perf sees the first wrap only
# (cpu/perf.h), so every interval must stay under it to be exact.
WRAP_TICKS = 65536
DISC = "rotation_center_perf"
FIELDS = ("table", "kept", "same_a", "same_b", "pad_a", "pad_b", "load", "set")

CCR_RE = re.compile(r"ccr ([0-9A-F]{2})")
# CCR's CE (SH7604 hardware manual, the cache's control register): the cache on.
CCR_CE = 0x01
CALLS_RE = re.compile(r"calls (\d+) sgl_calls (\d+) cks (\d+)")
REP_RE = re.compile(r"rep (\d+) first (table|kept) " + " ".join(f"{f} (\\d+)" for f in FIELDS))


def run_disc(run, out, base, disc):
	"""The master's text of one disc, or None and a reason."""
	cue = out / f"{disc}.cue"
	if not cue.is_file():
		return None, f"{cue} not found"
	out_file = base / f"{disc}-sci-out.txt"
	cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out_file),
		*sci_project.until_args(run, LAST_LINE)]
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode != 0:
		return None, f"exit {r.returncode}\n{r.stderr[-2000:]}"
	try:
		sci = parse_sci_out(out_file)
	except (ValueError, OSError) as e:
		return None, str(e)
	text = bytes(b for (_frame, cpu, _cycle, b) in sci if cpu == "master").decode("ascii", errors="replace")
	if LAST_LINE not in text.splitlines():
		return None, f"the program did not reach its end\n{text[-200:]}"
	return text, None


def parse(text):
	"""((calls, sgl_calls, cks, ccr), [rep dicts]) or (None, a reason)."""
	calls, reps, ccr = None, [], None
	for line in text.splitlines():
		m = CCR_RE.fullmatch(line.strip())
		if m:
			ccr = int(m.group(1), 16)
			continue
		m = CALLS_RE.fullmatch(line.strip())
		if m:
			calls = tuple(int(g) for g in m.groups())
			continue
		m = REP_RE.fullmatch(line.strip())
		if m:
			rep = {"rep": int(m.group(1)), "first": m.group(2)}
			rep.update({f: int(m.group(3 + k)) for k, f in enumerate(FIELDS)})
			reps.append(rep)
	if calls is None or ccr is None:
		return None, "no calls or ccr line"
	if not reps:
		return None, "no rep lines"
	return calls + (ccr,), reps


def mean(values):
	return sum(values) / len(values)


def report(calls, reps):
	"""Prints the cycles a call rep by rep and the controls' checks; returns how many checks failed."""
	janus_calls, sgl_calls, cks, ccr = calls
	tick = 8 << (2 * cks)
	print(f"CKS1-0 {cks}: {tick} cycles a tick; {janus_calls} calls an interval, {sgl_calls} for libsgl; CCR {ccr:02X},"
		f" the cache {'on' if ccr & CCR_CE else 'off'}")
	rows = []
	for rep in reps:
		c = {f: rep[f] * tick / (sgl_calls if f in ("load", "set") else janus_calls) for f in FIELDS}
		row = {"rep": rep["rep"], "first": rep["first"], "table": c["table"], "kept": c["kept"],
			"diff": c["kept"] - c["table"], "same": c["same_b"] - c["same_a"], "pad": c["pad_b"] - c["pad_a"],
			"load": c["load"], "set": c["set"] - c["load"]}
		rows.append(row)
		print(f"rep {row['rep']:2} {row['first']:5} first: table {row['table']:8.3f} kept {row['kept']:8.3f}"
			f" kept-table {row['diff']:+7.3f}  same {row['same']:+7.3f}  pad {row['pad']:+7.3f}"
			f"  slScrMatSet {row['set']:8.3f}")
	print(f"means over {len(rows)} reps, cycles a call: table {mean([r['table'] for r in rows]):.3f}, kept"
		f" {mean([r['kept'] for r in rows]):.3f}, kept-table {mean([r['diff'] for r in rows]):+.3f}; slScrMatSet"
		f" {mean([r['set'] for r in rows]):.3f} (slLoadMatrix alone {mean([r['load'] for r in rows]):.3f})")
	for first in ("table", "kept"):
		group = [r["diff"] for r in rows if r["first"] == first]
		print(f"kept-table with {first} first: {len(group)} reps, {sum(d > EQUAL for d in group)} above 0,"
			f" {sum(abs(d) <= EQUAL for d in group)} equal, {sum(d < -EQUAL for d in group)} below")

	failed = 0
	longest = max(rep[f] for rep in reps for f in FIELDS)
	if longest < WRAP_TICKS:
		print(f"ok   every interval under one FRC wrap: the longest {longest} ticks of {WRAP_TICKS}")
	else:
		print(f"FAIL an interval of {longest} ticks, past one FRC wrap ({WRAP_TICKS}): wraps lost at mask 15")
		failed += 1
	order = all(r["first"] == ("table" if r["rep"] % 2 == 0 else "kept") for r in rows)
	if len(rows) >= REPS_MIN and order:
		print(f"ok   {len(rows)} reps, the table's first in even reps and the kept one in odd ones")
	else:
		print(f"FAIL {len(rows)} reps (at least {REPS_MIN}), alternating: {order}")
		failed += 1
	same = mean([r["same"] for r in rows])
	if abs(same) <= SAME_TOLERANCE:
		print(f"ok   control, the same call in both slots: {same:+.3f} cycles a call (the floor, within"
			f" {SAME_TOLERANCE})")
	else:
		print(f"FAIL control, the same call in both slots: {same:+.3f} cycles a call, past {SAME_TOLERANCE}")
		failed += 1
	pads = [r["pad"] for r in rows]
	if min(pads) >= PAD_CYCLES - EQUAL and max(pads) - min(pads) <= PAD_SPREAD:
		print(f"ok   control, {PAD_CYCLES} NOPs after the call: {mean(pads):+.3f} cycles a call, every rep from"
			f" {min(pads):+.3f} to {max(pads):+.3f} (at least {PAD_CYCLES}, within {PAD_SPREAD})")
	else:
		print(f"FAIL control, {PAD_CYCLES} NOPs after the call: from {min(pads):+.3f} to {max(pads):+.3f} cycles a call,"
			f" not at least {PAD_CYCLES} within {PAD_SPREAD}")
		failed += 1
	return failed


def main():
	parser = argparse.ArgumentParser(description="The two centers a rotation table's translation counts from (#825).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"rotation_center_perf.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("rotation_center_perf.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-rotation_center_perf-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		build = Path(args.reference).resolve()
		cache = build / "CMakeCache.txt"
		if not cache.is_file():
			print(f"not found: {cache}")
			return 1
		entries = read_cache(cache)

		for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
			if not entries.get(name):
				print(f"FAIL: {name} not in CMakeCache.txt")
				return 1
		sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
		project = Path(__file__).resolve().parent / "rotation_center_perf"
		print(f"sdk: {sdk}")

		cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
		out = base / "build"

		# The project builds only its disc: not the sdk's samples nor its tests.
		configure = [cmake, "-S", str(project), "-B", str(out),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF",
			"-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)

		r = subprocess.run(configure, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(configure, r))
			return 1

		cmd = [cmake, "--build", str(out), "--target", f"{DISC}_disc"]
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(cmd, r))
			return 1

		text, reason = run_disc(run, out, base, DISC)
		if text is None:
			print(f"FAIL {DISC}: {reason}")
			return 1
		calls, reps = parse(text)
		if calls is None:
			print(f"FAIL {DISC}: {reps}")
			return 1
		failed = report(calls, reps)
		if failed:
			print(f"FAIL {failed} checks")
			return 1
		print("ok")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
