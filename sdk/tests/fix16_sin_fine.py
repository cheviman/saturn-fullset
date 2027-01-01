#!/usr/bin/env python3
"""
Name:         fix16_sin_fine.py
Description:  gamemath's fine sine and cosine test (#1272) on the native emulator: builds
              sdk/tests/fix16_sin_fine from a reference build of the sdk, runs the disc with --sci-out, compares the
              hashes it printed, every one of the 65536 angles through each function, with the hashes of the rule's
              values, and states the largest error of those values against the true sine and cosine.
Version:      0.1.0
Created:      01-01-2027
Modified:     01-01-2027
Author:       Sebastian Toyos

The rule (fix16_trig.h): the table T has 1024 entries, entry i being sin(2 pi i / 1024) * 65536 cut toward zero
(checked here against the entries of fix16_sin.inc). For the angle a, 0 to 65535, i is the entry nearest to it,
(a + 32) >> 6, and k = (a - 64 i) * 411775 what is left, in radians with 32 bits of fraction; the sine is
T[i] + floor(T[i + 256] * k / 2^32), and the cosine the sine at a + 16384. The error is the distance of that word from
the true sin or cos of 2 pi a / 65536 times 65536, worked out in double, whose own error is 10^6 times under the two
decimals printed. Where the sine rises it may step back from an angle to the next, by 1/65536 at most.

The controls, on the same disc and the same figures: fix16_sin, fix16_cos and fix16_sincos (the entry below) must
give the entry's hashes, miss the rule's and be 396.05 from the true values; the product rounded to the nearest
instead of down must miss the disc's hashes too, or the test could not tell the two apart.

The cost lines are information: a call's cycles of fix16_sincos, fix16_sincos_fine and fix16_sincos_trunc on the same
angles, one apart and scattered, less the same pass with no call; with the cache warm, shared with other data (8 lines
read before each call, 8 KB in turn) and purged, code and table, before each call. The purged ones move with where the
linker puts the code.

    py sdk/tests/fix16_sin_fine.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
"""

import argparse
import math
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

# SDK discs reach their program near frame 855; the hashes take under a million calls and their lines about three
# seconds at the SCI's 9600 bit/s. The run stops on the program's last line (#621): FRAMES is only the cap.
FRAMES = 2580
LAST_LINE = "done"

TURN = 65536
ONE = 0x10000
WORD = 0xFFFFFFFF
BLOCK_ANGLES = 4096
BLOCK_COUNT = TURN // BLOCK_ANGLES
ENTRIES = 1024
STEP = TURN // ENTRIES
# 2 pi / 65536 * 2^32, an angle_t unit in radians with 32 bits of fraction, as fix16_trig.h rounds it.
UNIT = 411775
FNV_OFFSET = 0x811C9DC5
FNV_PRIME = 0x01000193
FUNCTIONS = ("sin", "cos", "sincos")

# The largest errors, in steps of 1/65536, as fix16_trig.h states them.
ERROR_FINE = "1.96"
ERROR_BELOW = "396.05"

# The FRT's divisor by TCR's CKS1-0: phi/8, /32, /128 (SH7604 hardware manual, TCR, p.302); one FRC wrap, FRC
# being 16 bits (11.2.1, p.298).
FRT_DIVISORS = {0: 8, 1: 32, 2: 128}
FRC_WRAP_TICKS = 0x10000
COSTS = ("none", "sincos", "sincos_fine", "sincos_trunc")
ANGLES = ("slow", "scattered")
CACHES = ("warm", "shared", "purged")

TABLE_FILE = Path(__file__).resolve().parents[1] / "janus" / "libjanus" / "gamemath" / "fix16" / "fix16_sin.inc"


def table():
	"""The 1024 entries as signed words, each checked to be the true sine cut toward zero."""
	words = [int(w, 16) for w in re.findall(r"0x([0-9A-F]{8})", TABLE_FILE.read_text())]
	words = [w - (1 << 32) if w & 0x80000000 else w for w in words]
	if words != [math.trunc(math.sin(2 * math.pi * i / ENTRIES) * ONE) for i in range(ENTRIES)]:
		raise SystemExit(f"FAIL: {TABLE_FILE.name} is not the {ENTRIES} entries cut toward zero")
	return words


def below(t, a):
	return t[(a % TURN) // STEP]


def fine(t, a, half):
	i = (a % TURN + STEP // 2) // STEP
	k = (a % TURN - i * STEP) * UNIT
	return t[i % ENTRIES] + ((t[(i + ENTRIES // 4) % ENTRIES] * k + half) >> 32)


def sines(rule):
	return [rule(a) for a in range(TURN)]


def largest_error(sine):
	"""The largest distance, in steps of 1/65536, of sine and of the cosine read from it from the true values."""
	worst = 0.0
	for a in range(TURN):
		x = 2 * math.pi * a / TURN
		worst = max(worst, abs(sine[a] - math.sin(x) * ONE), abs(sine[(a + TURN // 4) % TURN] - math.cos(x) * ONE))
	return worst


def hashes(sine):
	result = {}
	for name in FUNCTIONS:
		blocks = []
		for b in range(BLOCK_COUNT):
			h = FNV_OFFSET
			for a in range(b * BLOCK_ANGLES, (b + 1) * BLOCK_ANGLES):
				s, c = sine[a] & WORD, sine[(a + TURN // 4) % TURN] & WORD
				for w in {"sin": (s,), "cos": (c,), "sincos": (s, c)}[name]:
					h = ((h ^ w) * FNV_PRIME) & WORD
			blocks.append(h)
		result[name] = blocks
	return result


def check(text):
	"""Prints each result and returns the number of failures."""
	t = table()
	rule = sines(lambda a: fine(t, a, 0))
	entry = sines(lambda a: below(t, a))
	want = {"ours": hashes(rule), "control": hashes(entry)}
	rounded = hashes(sines(lambda a: fine(t, a, 1 << 31)))

	got = {"ours": {}, "control": {}}
	on_table = None
	costs = {}
	for line in text.splitlines():
		f = line.split(" ")
		if len(f) == 4 and f[0] in got and f[1] in FUNCTIONS:
			got[f[0]].setdefault(f[1], {})[int(f[2])] = int(f[3], 16)
		elif len(f) == 3 and f[0] == "table":
			on_table = (int(f[1]), int(f[2]))
		elif len(f) == 7 and f[0] == "cost":
			costs[tuple(f[1:4])] = tuple(int(n) for n in f[4:])

	failed = 0
	for name in FUNCTIONS:
		ours, control = got["ours"].get(name, {}), got["control"].get(name, {})
		if sorted(ours) != list(range(BLOCK_COUNT)) or sorted(control) != list(range(BLOCK_COUNT)):
			print(f"FAIL {name}: the disc printed {len(ours)} and {len(control)} of the {BLOCK_COUNT} blocks")
			failed += 1
			continue
		ours_miss = [b for b in range(BLOCK_COUNT) if ours[b] != want["ours"][name][b]]
		control_miss = [b for b in range(BLOCK_COUNT) if control[b] != want["control"][name][b]]
		same_as_control = sum(ours[b] == control[b] for b in range(BLOCK_COUNT))
		same_as_rounded = sum(ours[b] == rounded[name][b] for b in range(BLOCK_COUNT))
		if ours_miss:
			print(f"FAIL {name}: blocks {ours_miss} differ from the rule's values")
			failed += 1
		elif control_miss:
			print(f"FAIL {name}: the control's blocks {control_miss} are not the entry below")
			failed += 1
		elif same_as_control or same_as_rounded:
			print(f"FAIL {name}: {same_as_control} blocks equal the control's and {same_as_rounded} the rounded product's")
			failed += 1
		else:
			print(f"ok   {name}: all {BLOCK_COUNT} blocks of {BLOCK_ANGLES} angles are the rule's; the control, the "
				f"entry below, and the rounded product differ in every block")

	# The errors are of the values the disc's hashes were just compared with.
	for label, sine, stated in (("fine", rule, ERROR_FINE), ("control, the entry below", entry, ERROR_BELOW)):
		error = f"{largest_error(sine):.2f}"
		ok = error == stated
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} largest error {label}: {error} steps of 1/65536 (stated: {stated})")

	if on_table is None or on_table[0] != 0 or on_table[1] == 0:
		print(f"FAIL table: {on_table}, wanted no difference at the multiples of {STEP} and some between them")
		failed += 1
	else:
		print(f"ok   table: the table's own words at the {ENTRIES} multiples of {STEP}; halfway between, "
			f"{on_table[1]} of {3 * ENTRIES} differ")

	# From -90 to 90 degrees, where the true sine never falls.
	back = max(rule[a % TURN] - rule[(a + 1) % TURN] for a in range(-TURN // 4, TURN // 4))
	failed += back > 1
	print(f"{'FAIL' if back > 1 else 'ok  '} largest step back where the sine rises: {back} (stated: 1)")

	cycles = {}
	for key in ((name, angles, cache) for name in COSTS for angles in ANGLES for cache in CACHES):
		calls, cks, ticks = costs.get(key, (0, None, 0))
		if not calls or cks not in FRT_DIVISORS or ticks >= FRC_WRAP_TICKS:
			print(f"FAIL cost {key}: {calls} calls, CKS1-0 {cks}, {ticks} ticks (missing, or one FRC wrap or more)")
			failed += 1
			continue
		cycles[key] = ticks * FRT_DIVISORS[cks] / calls
	for (name, angles, cache), c in cycles.items():
		loop = cycles.get(("none", angles, cache), 0.0)
		print(f"cost {name}, {angles} angles, cache {cache}: " +
			(f"{c:.1f} cycles the loop" if name == "none" else f"{c - loop:.1f} cycles a call less the loop"))
	return failed


def main():
	parser = argparse.ArgumentParser(description="gamemath's fine sine and cosine test (#1272).")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the disc from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("fix16_sin_fine.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"fix16_sin_fine.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("fix16_sin_fine.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-fix16_sin_fine-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		if args.discs:
			dirs = Path(args.discs).resolve()
		else:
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
			project = Path(__file__).resolve().parent / "fix16_sin_fine"
			print(f"sdk: {sdk}")
			cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
			configure = [cmake, "-S", str(project), "-B", str(base / "build"),
				"-G", entries["CMAKE_GENERATOR"],
				"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
				f"-DSATURN_SDK={sdk.as_posix()}",
				"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
			for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
				if entries.get(name):
					configure.append(f"-D{name}={entries[name]}")
			# The reference tree's Janus, built once per tree, unless these options change it (#622).
			configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)
			for cmd in (configure, [cmake, "--build", str(base / "build")]):
				r = subprocess.run(cmd, capture_output=True, text=True)
				if r.returncode:
					print(buildlog.command_failure(cmd, r))
					return 1
			dirs = base / "build"

		cue = dirs / "fix16_sin_fine.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} not found")
			return 1

		out_file = base / "fix16_sin_fine-sci-out.txt"
		cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out_file),
			*sci_project.until_args(run, LAST_LINE)]
		r = subprocess.run(cmd, capture_output=True, text=True)
		if r.returncode != 0:
			print(f"FAIL: exit {r.returncode}\n{r.stderr[-2000:]}")
			return 1
		if not out_file.is_file():
			print(f"FAIL: {out_file} was not written")
			return 1
		try:
			lines = parse_sci_out(out_file)
		except ValueError as e:
			print(f"FAIL: {e}")
			return 1

		text = bytes(byte for (_frame, cpu, _cycle, byte) in lines if cpu == "master").decode("ascii", errors="replace")
		if LAST_LINE not in text.splitlines():
			print(f"FAIL the program did not reach its end\n{text[-200:]}")
			return 1

		failed = check(text)
		if failed:
			print(f"FAIL {failed}")
			return 1
		print("ok")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
