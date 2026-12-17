#!/usr/bin/env python3
"""
Name:         vdp_sync.py
Description:  The test of Janus's V-blank handlers (vdp_sync.c, #617, #553, #667): builds sdk/tests/vdp_sync's discs
              against a reference build of the SDK, runs them on the native emulator and reads their events, their
              VDP2 registers and what they write to the debug port.
Version:      0.1.1
Created:      13-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              13-12-2026
Author:       Sebastian Toyos

The discs:
    callback  the V-blank-in callback marks (a read of the SCU's VER) and asks for vdp2_sync() with a new SCXIN0 at
              every field (#617). In every frame of the window the commit must send the block after the callback's
              mark, in the same V-blank-in, with SCXIN0 one more than the frame before's, and the dump's SCXIN0 must
              be the last one sent. Janus before #617 wrote its copy of the flags back after the callback and lost
              the request: no block at all.
    program   the program asks for it at every field, the same way: the known answer of the callback disc's check,
              the block in every frame. Its V-blank-in handler is measured, not judged: from the interrupt to the
              handler's second IMS write, which puts the mask back (sgl_handover.handler_cycles), and from the
              interrupt to the block's first write (#667: the commit's cache purge before the transfer).
    late_f1, late_f2, late_m1
              lists started at line 200 of a 240-line display, which end in a later field: in the field before the
              V-blank-in that writes their field change (the field after their start in 1 and -1, the second after
              it in 2, main.c's LATE_POLYGONS), so that the render callback and the change's write come in the same
              handler (#553). The callback takes 8 lines. Every list must be drawn whole (the sprite draw end
              interrupt, which the native raises for a list whose drawing ends and never for one cut by a frame
              buffer change or stopped), with one callback a list; and each must end in that field, or the disc
              doesn't test what it says. Janus's fixed mode before #553 wrote the change after the callback, past
              the native's change one line after VBLANK-IN: the change came a field late, under the next list, and
              cut it. The variable mode (-1) has had the order since #527: the known answer.

--control runs the same discs on a build of the sdk/ that --sdk names, one before #553 and #617 (67e6fa8a): the
callback disc must find no block, late_f1 and late_f2 a list not drawn whole; program and late_m1 must pass as
before, the controls' own control. The handler's times are printed for that build too: #667's before.

    py sdk/tests/vdp_sync.py <reference> [--sdk DIR] [--control] [--keep FOLDER] [emulator options]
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
import sgl_handover
from sci_out import read_cache

HERE = Path(__file__).resolve().parent
PROJECT = HERE / "vdp_sync"
MAP_H = HERE.parent / "janus" / "libjanus" / "scu" / "bus" / "b" / "vdp" / "vdp2" / "map.h"

# The frames each disc runs: the SDK's discs reach main near frame 855 (sgl_system.py), the late lists end some 50 later
FRAMES = 1380
# The window of the callback and program discs' events: the last frames before the dump, as sgl_handover.py's
WINDOW_FROM = 1372
# The register the requests write (main.c's ASK_REGISTER)
ASK_REGISTER = "SCXIN0"
# main.c's PASSES
PASSES = 12
# The late discs: (tag, interval, the V-blank-ins after a list's start that its end must come after: the field
# before the change's V-blank-in)
LATE = (("late_f1", 1, 1), ("late_f2", 2, 2), ("late_m1", -1, 1))
# The discs a build before #553 and #617 fails
FAIL_BEFORE = ("callback", "late_f1", "late_f2")

LATE_LINE = re.compile(r"^interval (-?\d+) passes (\d+) callbacks (\d+) ends (\d+)$")
END_LINE = re.compile(r"^end (\d+) fields (\d+) line (\d+)$")


def register_offset(name):
	m = re.search(rf"#define {name} 0x([0-9A-Fa-f]+)UL", MAP_H.read_text(encoding="utf-8"))
	if not m:
		raise ValueError(f"{name} isn't in {MAP_H}")
	return int(m.group(1), 16)


def asked(frames, stream, offset, after_mark):
	"""The value each frame's block writes into the register, None for a frame without it; with after_mark, only a
	write that follows a mark taken in the same V-blank-in."""
	values = []
	marked = False
	index = -1
	for event in stream:
		if event[0] == "irq":
			index += 1
			marked = False
			values.append(None)
		elif event[0] == "mark":
			marked = True
		elif event[0] == "vdp2" and index >= 0 and event[1] == offset and (marked or not after_mark):
			values[index] = event[2]
	return values[:len(frames)]


def check_ask(name, frames, stream, regs, offset):
	"""Every frame's block holds the register's next value, and the dump the last one. Returns the problems."""
	values = asked(frames, stream, offset, name == "callback")
	problems = []
	if not values or any(v is None for v in values):
		missing = sum(1 for v in values if v is None)
		problems.append(f"{missing} of {len(values)} frames send no block with {ASK_REGISTER}" +
			(" after the callback's mark" if name == "callback" else ""))
	else:
		steps = [(b - a) & 0xFFFF for a, b in zip(values, values[1:])]
		if any(s != 1 for s in steps):
			problems.append(f"{ASK_REGISTER} goes {' '.join(f'{v:04X}' for v in values)}: not one request a frame")
		if regs[offset >> 1] != values[-1]:
			problems.append(f"the dump's {ASK_REGISTER} is {regs[offset >> 1]:04X}, the last block's {values[-1]:04X}")
	return problems


def parse_late(data):
	text = data.decode("ascii", errors="replace")
	counts, ends, done = None, [], False
	for line in text.splitlines():
		if line == "done":
			done = True
		elif LATE_LINE.match(line):
			counts = tuple(int(g) for g in LATE_LINE.match(line).groups())
		elif END_LINE.match(line):
			ends.append(tuple(int(g) for g in END_LINE.match(line).groups()[1:]))
	if not done or counts is None:
		raise ValueError("the log has no counts or no 'done'")
	return counts, ends


def check_late(run, base, tag, interval, fields):
	"""Runs a late disc. Returns (problems, what it said)."""
	folder = base / ("run-" + tag)
	folder.mkdir(parents=True, exist_ok=True)
	log = folder / "debug.log"
	log.unlink(missing_ok=True)
	code, lines, _ = framecheck.run_emulator(run, base / "build" / f"vdp_sync_{tag}.cue", FRAMES,
		folder / "frame.png", extra_args=["--mednafen-debug", str(log)])
	if code != 0:
		return [f"emulator exit {code}: {lines[-1] if lines else 'no frame'}"], ""
	if not log.is_file():
		return ["no debug log"], ""
	try:
		(got, passes, callbacks, drawn), ends = parse_late(log.read_bytes())
	except ValueError as e:
		return [f"bad log: {e}"], ""
	said = (f"{drawn} of {passes} lists drawn whole, {callbacks} callbacks; ends after " +
		", ".join(f"{f} V-blank-ins at line {line}" for f, line in ends[:3]) + (", ..." if len(ends) > 3 else ""))
	problems = []
	if got != interval:
		problems.append(f"the disc counted interval {got}")
	if passes != PASSES:
		problems.append(f"{passes} of {PASSES} lists finished")
	if drawn != passes:
		problems.append(f"{passes - drawn} lists not drawn whole")
	if callbacks != passes:
		problems.append(f"{callbacks} callbacks for {passes} lists")
	early = [f for f, _ in ends if f != fields]
	if early:
		problems.append(f"{len(early)} lists end after {sorted(set(early))} V-blank-ins, not {fields}: the disc doesn't"
			" put the callback and the change in one handler")
	return problems, said


def main():
	parser = argparse.ArgumentParser(description="The test of Janus's V-blank handlers (#617, #553, #667).")
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--sdk", metavar="DIR", help="the sdk/ the discs link (default: the reference's), e.g. an "
		"older tree's")
	parser.add_argument("--control", action="store_true", help="--sdk is before #553 and #617: those discs must fail")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	if args.control and not args.sdk:
		print("vdp_sync: --control takes --sdk, a tree before #553 and #617")
		return 2

	try:
		run = framecheck.resolve_run(args)
		offset = register_offset(ASK_REGISTER)
	except ValueError as e:
		print(f"vdp_sync: {e}")
		return 2
	if run.kind != "native":
		print("vdp_sync: the native emulator is required (--events, --dump, --mednafen-debug)")
		return 2
	print(f"emulator: {run}")

	cache = Path(args.reference).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		print(f"FAIL: {cache} not found")
		return 1
	entries = read_cache(cache)
	sdk = Path(args.sdk or entries["CMAKE_HOME_DIRECTORY"]).resolve()
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
	keep = Path(args.keep).resolve() if args.keep else None
	base = keep or Path(tempfile.mkdtemp(prefix="janus-vdp-sync-"))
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
		# The reference tree's Janus, built once per tree, unless these options change it (--sdk does, #622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
		for cmd in (configure, [cmake, "--build", base / "build"]):
			r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
			if r.returncode:
				print(f"FAIL: {buildlog.command_failure([str(c) for c in cmd], r)}")
				return 1

		results = {}
		times = {}
		for name in ("callback", "program"):
			out = base / ("run-" + name)
			frames, stream = sgl_handover.run_disc(run, base / "build" / f"vdp_sync_{name}.cue", out, FRAMES,
				(WINDOW_FROM, FRAMES), dump=True)
			results[name] = (check_ask(name, frames, stream, sgl_handover.dump_regs(out), offset),
				f"{len(frames)} frames")
			# The window's last frame may end before its handler does: timed without it
			times[name] = ([sgl_handover.handler_cycles(f) for f in frames[:-1]],
				[f["vdp2"][0][2] - f["irq"] for f in frames[:-1] if f["vdp2"]])
		for tag, interval, fields in LATE:
			results[tag] = check_late(run, base, tag, interval, fields)
	except (RuntimeError, OSError, ValueError, buildtree.JanusError) as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)

	for name, (problems, said) in results.items():
		must_fail = args.control and name in FAIL_BEFORE
		if bool(problems) == must_fail:
			print(f"{'control' if args.control else 'ok  '} {name}: {said}" +
				(f"; {'; '.join(problems)}, as before #553 and #617" if must_fail else ""))
		else:
			failures.append(f"{name}: {said}; " + ("; ".join(problems) if problems else
				"passes, where the build before #553 and #617 must fail"))
	for name, (handler, block) in times.items():
		print(f"{name}: V-blank-in handler, interrupt to its mask put back, {sgl_handover.span(handler)} cycles; "
			f"the block's first write {sgl_handover.span(block)} cycles after the interrupt")

	for f in failures:
		print(f"FAIL: {f}")
	print("ok" if not failures else f"FAIL {len(failures)}")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
