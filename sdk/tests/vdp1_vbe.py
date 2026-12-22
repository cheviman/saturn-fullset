#!/usr/bin/env python3
"""
Name:         vdp1_vbe.py
Description:  The test of the place Janus writes the V blank's erase at (TVMR's VBE, vdp_sync.c, #977): builds
              sdk/tests/vdp1_vbe against a reference build of the SDK, runs it on the native emulator and reads its
              events, where each write of TVMR and FBCR has its cycle, and what it writes to its debug port.
Version:      0.1.0
Created:      22-12-2026
Modified:     22-12-2026
Author:       Sebastian Toyos

The console looks at VBE once in a V blank, about 0.75 of a line in (#977), and takes FBCR's FCM and FCT at its end
(#604). So for each V blank of a phase (vdp1_vbe_test.h) the script takes the level VBE has at that place, and asks:

- a blank whose end changes the frame buffers, in the variable mode with no cap: VBE at 1, or the change comes without
  its erase and every sprite leaves a trail. With a cap (-2), VBE at 1 or FCM written alone a blank before, which erased
  the buffer in the display; in the fixed mode, FCM alone and VBE at 0;
- a blank with no change: VBE at 0, or the V blank erases the buffer on the screen (#593).

And from the disc: each phase's fields, Janus's late count, and no frame whose change left the frame before in the
buffer. That last one says something on a native that takes VBE at its place (saturn-chevoz#329); on one before it, the
events are the test.

The place of a write is counted from the V-blank-in interrupt, whose own place is the earliest the interrupts of the
window have in the field: the held phases take theirs late, and a field is 263 lines of 1708 cycles (NTSC, 320 dots).

It prints where each phase's VBE goes to 1, in lines from V-blank-in: negative, in the display before it.

--control runs the disc on a build of the sdk/ that --sdk names, one before #977 (41d235146) with
vdp1_sync_change_set (#906): the phases of FAIL_BEFORE must fail, and those of PASS_BEFORE pass; the others are printed,
not judged, as VBE falls on both sides of the place there.

    py sdk/tests/vdp1_vbe.py <reference> [--sdk DIR] [--control] [--keep FOLDER] [emulator options]
"""

import argparse
import os
import re
import shutil
import statistics
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
from sci_out import read_cache
from sgl_handover import ADDRESS_BITS, EVENT, SCU_VER, VBLANK_IN_VECTOR

HERE = Path(__file__).resolve().parent
PROJECT = HERE / "vdp1_vbe"
HEADER = PROJECT / "vdp1_vbe_test.h"

# The SDK's discs reach main near frame 855 on the console's drive (#832); the ten phases and their mode changes take
# some 250 fields.
FRAMES = 1240
WINDOW = (840, FRAMES)

# VDP1's registers as the events print them (25D00000H's 27 bits): TVMR and FBCR (ST-013-R3 Table 4.1), and their bits.
TVMR, FBCR = 0x05D00000, 0x05D00002
VBE = 0x0008
FCM_FCT, FCM = 0x0003, 0x0002

LINE = 1708
FIELD_LINES = 263
FIELD = FIELD_LINES * LINE
BLANK_LINES = 39
# Where the console looks at VBE, in lines from V-blank-in: #977's best fit, to be corrected with vdp1_vbe_sweep's run.
LOOK = 0.75
# How near the earliest place a quarter of the window's interrupts must be, in lines, or the clock isn't what this
# counts with.
JITTER = 0.1

PHASE = re.compile(r"^\tPHASE\((\w+),\s*(-?\d+),\s*(\w+),\s*(\w+),\s*(\w+),\s*(\d+),\s*(\d+),\s*(\d+)\)", re.M)
RESULT = re.compile(r"^phase (\w+) fields (\d+) late (\d+) kept (\d+)$")

# Held over its blank's first lines, or asked for in the V-blank-in callback: Janus before #977 wrote VBE there and
# then.
FAIL_BEFORE = ("HELD", "CALLBACK", "DRAWNHELD")
PASS_BEFORE = ("CAP2", "FIXED")


def read_header():
	text = HEADER.read_text(encoding="utf-8")
	frames = int(re.search(r"^#define VB_FRAMES\s+(\d+)", text, re.M).group(1))
	count = int(re.search(r"^#define VB_PHASE_COUNT\s+(\d+)", text, re.M).group(1))
	phases = [dict(name=m[0], interval=int(m[1]), change=m[2], held=int(m[5]), fields=int(m[6]), late=int(m[7]))
		for m in PHASE.findall(text)]
	if len(phases) != count:
		raise ValueError(f"{HEADER.name}: {len(phases)} phases read, VB_PHASE_COUNT {count}")
	return phases, frames


def read_events(lines):
	"""The V-blank-in interrupts' cycles, the marks' and the writes of TVMR and FBCR as (cycle, value)."""
	irqs, marks, tvmr, fbcr = [], [], [], []
	for line in lines:
		m = EVENT.match(line)
		if not m:
			continue
		kind, vector, address, value, _pc, mc = m.groups()
		mc = int(mc)
		if kind == "irq" and vector is not None and int(vector, 16) == VBLANK_IN_VECTOR:
			irqs.append(mc)
		elif address is not None:
			address = int(address, 16) & ADDRESS_BITS
			if kind.startswith("r") and address == SCU_VER:
				marks.append(mc)
			elif kind.startswith("w") and address == TVMR:
				tvmr.append((mc, int(value, 16) & 0xFFFF))
			elif kind.startswith("w") and address == FBCR:
				fbcr.append((mc, int(value, 16) & 0xFFFF))
	return irqs, marks, tvmr, fbcr


class Clock:
	"""Cycles into V blanks: blank k starts at start + k fields."""

	def __init__(self, irqs):
		if len(irqs) < 2:
			raise ValueError("no V-blank-in interrupts in the window")
		places = [((t - irqs[0] + FIELD // 2) % FIELD) - FIELD // 2 for t in irqs]
		self.start = irqs[0] + min(places)
		near = sum(1 for p in places if p - min(places) < JITTER * LINE)
		if 4 * near < len(irqs):
			raise ValueError(f"{near} of {len(irqs)} V-blank-ins fall within {JITTER} lines of the earliest: the field"
				f" isn't {FIELD} cycles")

	def blank(self, mc):
		"""The last blank that started by mc, and the lines since."""
		k, rest = divmod(mc - self.start, FIELD)
		return k, rest / LINE

	def taken(self, mc):
		"""The blank whose end takes a write of FBCR at mc (#604)."""
		k, lines = self.blank(mc)
		return k if lines < BLANK_LINES else k + 1

	def look(self, k):
		return self.start + k * FIELD + LOOK * LINE


def level_at(writes, mc):
	value = 0
	for at, v in writes:
		if at >= mc:
			break
		value = v
	return value


def check_phase(phase, frames, clock, begin, end, tvmr, fbcr):
	"""Returns (problems, the places VBE went to 1 at)."""
	problems = []
	first, last = clock.blank(begin)[0] + 1, clock.blank(end)[0]
	if last - first + 1 != frames * phase["fields"]:
		problems.append(f"{last - first + 1} fields for {frames} frames, not {frames * phase['fields']}")
	inside = [(mc, v) for mc, v in fbcr if begin < mc < end]
	changes = {clock.taken(mc) for mc, v in inside if v & FCM_FCT == FCM_FCT}
	alone = {clock.taken(mc) for mc, v in inside if v & FCM_FCT == FCM}
	if len(changes) != frames:
		problems.append(f"{len(changes)} changes for {frames} frames")
	missing, stray = [], []
	erased = False
	for k in range(first, last + 1):
		vbe = bool(level_at(tvmr, clock.look(k)) & VBE)
		if k not in changes:
			erased = erased or k in alone
			if vbe:
				stray.append(k - first)
			continue
		if phase["interval"] > 0:
			ok = erased and not vbe
		elif phase["interval"] < -1:
			ok = erased or vbe
		else:
			ok = vbe
		if not ok:
			missing.append(k - first)
		erased = False
	if missing:
		problems.append(f"{len(missing)} changes without their erase (blanks {', '.join(map(str, missing[:6]))}"
			f"{', ...' if len(missing) > 6 else ''} of the phase)")
	if stray:
		problems.append(f"{len(stray)} blanks with VBE and no change")
	places, level = [], level_at(tvmr, begin)
	for mc, v in tvmr:
		if not begin < mc < end:
			continue
		if v & VBE and not level & VBE:
			lines = clock.blank(mc)[1]
			places.append(lines if lines < BLANK_LINES else lines - FIELD_LINES)
		level = v
	return problems, places


def read_log(path):
	text = path.read_bytes().decode("ascii", errors="replace").splitlines()
	results = {}
	for line in text:
		m = RESULT.match(line)
		if m:
			results[m.group(1)] = tuple(int(g) for g in m.groups()[1:])
	if "done" not in text:
		raise ValueError("the disc's log has no 'done': " + (f"a sync never ended, after {len(results)} phases"
			if "stuck" in text else "it did not finish"))
	return results


def build_disc(args, base):
	cache = Path(args.reference).resolve() / "CMakeCache.txt"
	if not cache.is_file():
		raise ValueError(f"{cache} not found")
	entries = read_cache(cache)
	sdk = Path(args.sdk or entries["CMAKE_HOME_DIRECTORY"]).resolve()
	cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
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
			raise RuntimeError(buildlog.command_failure([str(c) for c in cmd], r))
	return base / "build" / "vdp1_vbe.cue"


def main():
	parser = argparse.ArgumentParser(description="The test of the place Janus writes the V blank's erase at (#977).")
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--sdk", metavar="DIR", help="the sdk/ the disc links (default: the reference's), e.g. an "
		"older tree's")
	parser.add_argument("--control", action="store_true", help="--sdk is before #977: its phases must fail")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	if args.control and not args.sdk:
		print("vdp1_vbe: --control takes --sdk, a tree before #977")
		return 2

	try:
		run = framecheck.resolve_run(args)
		phases, frames = read_header()
	except ValueError as e:
		print(f"vdp1_vbe: {e}")
		return 2
	if run.kind != "native":
		print("vdp1_vbe: the native emulator is required (--events, --mednafen-debug)")
		return 2
	print(f"emulator: {run}")

	keep = Path(args.keep).resolve() if args.keep else None
	base = keep or Path(tempfile.mkdtemp(prefix="janus-vdp1-vbe-"))
	base.mkdir(parents=True, exist_ok=True)

	try:
		cue = build_disc(args, base)
		log = base / "debug.log"
		log.unlink(missing_ok=True)
		code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, base / "frame.png",
			extra_args=[f"--events={WINDOW[0]}-{WINDOW[1]}", "--mednafen-debug", str(log)])
		if code != 0:
			raise RuntimeError(f"the emulator exited {code}: {stderr.strip()[-300:]}")
		if not log.is_file():
			raise RuntimeError("the disc wrote nothing to its debug port")
		results = read_log(log)
		irqs, marks, tvmr, fbcr = read_events(lines)
		if len(marks) != 2 * len(phases):
			raise RuntimeError(f"{len(marks)} marks in frames {WINDOW[0]} to {WINDOW[1]}, not {2 * len(phases)}: the "
				"disc runs outside them")
		clock = Clock(irqs)
	except (RuntimeError, OSError, ValueError, buildtree.JanusError) as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)

	failures = 0
	for k, phase in enumerate(phases):
		name = phase["name"]
		problems, places = check_phase(phase, frames, clock, marks[2 * k], marks[2 * k + 1], tvmr, fbcr)
		if name not in results:
			problems.append("no line in the disc's log")
		else:
			fields, late, kept = results[name]
			if late != frames * phase["late"]:
				problems.append(f"Janus counts {late} late changes, not {frames * phase['late']}")
			if kept:
				problems.append(f"{kept} frames left the frame before in the buffer")
			if fields != frames * phase["fields"]:
				problems.append(f"the disc counts {fields} fields, not {frames * phase['fields']}")
		where = (f"VBE at {min(places):+.2f} to {max(places):+.2f} lines, median {statistics.median(places):+.2f}"
			if places else "no VBE")
		said = f"{name}: {where}" + ("; " + "; ".join(problems) if problems else "")
		if args.control and name not in FAIL_BEFORE + PASS_BEFORE:
			print(f"      {said}")
		elif bool(problems) == (args.control and name in FAIL_BEFORE):
			print(f"{'control' if args.control else 'ok   '} {said}")
		else:
			failures += 1
			print(f"FAIL  {said}" + ("" if problems else ": passes, where Janus before #977 must fail"))

	print("vdp1_vbe: " + (f"FAIL {failures}" if failures else "the control caught" if args.control else "ok"))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
