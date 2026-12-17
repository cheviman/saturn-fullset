"""
Name:         fix16_vec_unit_bound.py
Description:  The bound gamemath's exact unit vectors meet (#628) on the native emulator: builds
              sdk/tests/fix16_vec_unit_bound from a reference build of the sdk, runs the disc with --dump and
              --sci-out, and checks fix16_vec3_normalized, fix16_vec3_normalize, fix16_vec3_normalize_start/_end,
              fix16_vec2_normalized and fix16_vec2_normalize against the exact unit vector, worked out with
              Python's integers, over a sweep across fix16's range: each unit vector is the headers' arithmetic
              exactly, and each component is within the bound fix16_vec3.h and fix16_vec2.h state, which must be
              at least the one this script derives from the arithmetic's three parts; the control (the components
              cut instead of rounded) must pass that bound. The same arithmetic, modelled here, is swept over many
              more vectors. And the variant rounded to the nearest step exactly (#628's rejected option, kept as
              the test's reference for its cost): within half a step, and its cycles against the library's.
Version:      0.1.1
Created:      10-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              10-12-2026
Author:       Sebastian Toyos

    py sdk/tests/fix16_vec_unit_bound.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
"""

import argparse
import math
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import buildlog
import buildtree
import framecheck
import sci_project
from sci_out import parse_sci_out, read_cache

# SDK discs reach their program near frame 855; the vectors and the cost line, about 1.1 KB at
# the SCI's 9600 bit/s, take about two seconds more.
FRAMES = 2180
# main.c's last line, before it loops: the run stops at the end of the frame it went out in (#621).
LAST_LINE = "done"

SDK = Path(__file__).resolve().parent.parent
HEADERS = {
	3: SDK / "janus" / "libjanus" / "gamemath" / "gamemath" / "fix16" / "fix16_vec3.h",
	2: SDK / "janus" / "libjanus" / "gamemath" / "gamemath" / "fix16" / "fix16_vec2.h",
}

WORD = 1 << 32
FIX16_ONE = 1 << 16
# The exact root's fraction bits: |v| times 2^96, so the reference is off by under 2^-60 steps.
ROOT_BITS = 96

# main.c's rules.
SWEEP_LCG_MUL = 1664525
SWEEP_LCG_ADD = 1013904223
SWEEP_SEED = 628
SWEEP_SCALES = 32
SWEEP_PER_SCALE = 32
RANGE_COUNT = 64
RANGE_MIN = 0x00100000
RANGE_FRACTION_MASK = 0x000FFFFF
RANGE_SIGN_BIT = 0x80000000
RANGE_OTHER_SHIFT = 12
FIX16_MAX = 0x7FFFFFFF
FIX16_MIN = -0x80000000
NAMED = {
	3: [(100616314, -57557076, 23909852), (FIX16_MAX, FIX16_MAX, FIX16_MAX), (FIX16_MIN, 0, 0),
		(FIX16_MIN, FIX16_MAX, 0), (1, 0, 0), (0, 0, -1), (3, -4, 0), (0, 0, 0)],
	2: [(-500, -404), (FIX16_MAX, FIX16_MAX), (FIX16_MIN, 0), (FIX16_MIN, FIX16_MIN), (1, 0), (0, -1), (3, -4),
		(0, 0)],
}
RECORD_OFFSET = 0
RECORD_MAGIC = 0x36323842
RECORD_HEADER_WORDS = 4
RECORD_FIELDS = {
	3: ("input", "normalized", "normalize", "start_end", "control", "variant"),
	2: ("input", "normalized", "normalize", "control", "variant"),
}
# The library's exact functions among the fields: each must be the header's arithmetic exactly.
EXACT_FIELDS = {3: ("normalized", "normalize", "start_end"), 2: ("normalized", "normalize")}
# 512 KB, the size of vdp2-vram.bin in the dump.
VDP2_VRAM_SIZE = 0x80000

# fix16_vec-internal.h's arithmetic: the scale into [16.0, 32.0), the reciprocal 2^48 / length, the rounding.
SCALED_MIN = 0x00100000
SCALED_LIMIT = 0x00200000
RECIPROCAL_ONE = 1 << 48
PRODUCT_HALF = 1 << 31
PRODUCT_SHIFT = 32
SQUARE_SHIFT = 16

# The model's own sweep: this many random vectors a thread, MODEL_THREADS threads, each its own seed.
MODEL_THREADS = 16
MODEL_PER_THREAD = 65536

# The FRT's divisor by TCR's CKS1-0: phi/8, /32, /128 (SH7604 hardware manual, TCR, p.302).
FRT_DIVISORS = {0: 8, 1: 32, 2: 128}
# One FRC wrap, FRC being 16 bits (11.2.1, p.298): a pass must take fewer ticks.
FRC_WRAP_TICKS = 0x10000
# main.c's pairs: the library (x) and the variant (h), each first as often.
TIMING_ORDER = "xhhxhxxh"


def signed(word):
	word &= 0xFFFFFFFF
	return word - WORD if word & 0x80000000 else word


def derived_bound(dim):
	"""The bound the exact unit vector's arithmetic gives, in steps, from its three parts (fix16_vec3.h):
	- the rounding, half a step;
	- the length: L = floor(sqrt(S * 2^16)), S = floor(|c|^2 / 2^16) for the scaled vector c, so |c| - L is under
	  1 + 2^-5 (S's floor costs under 2^16 / (2 * 2^20) of the root, |c| being 2^20 or more), and the component,
	  divided by L instead of |c|, is over by under |c_i / c| * (1 + 2^-5) * 2^16 / (2^20 - 1 - 2^-5) steps;
	- the scale's cut, when the vector is scaled down: c = v' - d, each d_i in [0, 1), so c's direction is within
	  |d| / 2^20 < sqrt(n) / 2^20 of v''s (Dunkl and Williams: |a/|a| - b/|b|| <= 2|a - b| / (|a| + |b|)), the
	  difference nearly at right angles to the direction, so a component i moves by under that times
	  sqrt(1 - u_i^2): sqrt(n) / 16 * sqrt(1 - u_i^2) steps.
	The last two together are at most sqrt(n / 256 + A^2), A the length's factor, over every u_i (Cauchy and
	Schwarz); and the reciprocal's own floor, R = floor(2^48 / L), takes under |c_i| / 2^32 < 2^-11 steps more."""
	length = (1 + 2.0 ** -5) * FIX16_ONE / (SCALED_MIN - 1 - 2.0 ** -5)
	cut = math.sqrt(dim) / 16
	return 0.5 + math.sqrt(cut * cut + length * length) + 2.0 ** -11


def stated_bound(dim):
	"""The bound fix16_vec{dim}.h states for fix16_vec{dim}_normalize, in steps."""
	text = HEADERS[dim].read_text(encoding="utf-8")
	m = re.search(r"Each component within ([0-9.]+) steps of the vector's own divided by its length", text)
	if not m:
		raise ValueError(f"{HEADERS[dim].name} does not state the exact unit vector's bound")
	return float(m.group(1))


class Lcg:
	def __init__(self, seed):
		self.state = seed

	def next(self):
		self.state = (self.state * SWEEP_LCG_MUL + SWEEP_LCG_ADD) % WORD
		return signed(self.state)


def all_vectors():
	"""main.c's vectors, {dim: [(kind, vector)]}, in its order."""
	lcg = Lcg(SWEEP_SEED)
	out = {3: [], 2: []}

	def range_largest():
		word = lcg.next() & 0xFFFFFFFF
		magnitude = RANGE_MIN | (word & RANGE_FRACTION_MASK)
		return -magnitude if word & RANGE_SIGN_BIT else magnitude

	for dim in (3, 2):
		for k in range(SWEEP_SCALES):
			for _ in range(SWEEP_PER_SCALE):
				out[dim].append(("sweep", tuple(lcg.next() >> k for _ in range(dim))))
		for _ in range(RANGE_COUNT):
			out[dim].append(("range", (range_largest(),) + tuple(lcg.next() >> RANGE_OTHER_SHIFT
				for _ in range(dim - 1))))
		out[dim] += [("named", v) for v in NAMED[dim]]
	return out


def model(v, cut=False):
	"""The exact unit vector as fix16_vec-internal.h states its arithmetic; cut: the control's, each component cut
	instead of rounded."""
	largest = max(abs(c) for c in v)
	if largest == 0:
		return tuple(0 for _ in v)
	shift = 0
	while largest >= SCALED_LIMIT:
		largest >>= 1
		shift += 1
	while largest < SCALED_MIN:
		largest <<= 1
		shift -= 1
	scaled = [c >> shift if shift >= 0 else c << -shift for c in v]
	sqr_length = (sum(c * c for c in scaled) >> SQUARE_SHIFT) & 0xFFFFFFFF
	length = math.isqrt(sqr_length << SQUARE_SHIFT)
	reciprocal = RECIPROCAL_ONE // length
	half = 0 if cut else PRODUCT_HALF
	return tuple((c * reciprocal + half) >> PRODUCT_SHIFT for c in scaled)


def error(v, u):
	"""The largest component error of u against v's exact unit vector, in steps; 0 for the zero vector, whose
	unit vector is the zero vector."""
	q = sum(c * c for c in v)
	if q == 0:
		return 0.0 if not any(u) else math.inf
	root = math.isqrt(q << (2 * ROOT_BITS))
	one = FIX16_ONE << ROOT_BITS
	return max(abs(ui * root - c * one) for c, ui in zip(v, u)) / root


def read_record(dump, counts):
	"""{dim: [{field: vector}]} from VDP2 VRAM, or raises ValueError."""
	if len(dump) != VDP2_VRAM_SIZE:
		raise ValueError(f"vdp2-vram.bin is {len(dump)} bytes, not {VDP2_VRAM_SIZE}")

	def word(i):
		at = RECORD_OFFSET + i * 4
		return int.from_bytes(dump[at:at + 4], "big")

	if word(0) != RECORD_MAGIC:
		raise ValueError(f"no record: its first word is {word(0):08X}, not {RECORD_MAGIC:08X}")
	got = {3: word(1), 2: word(2)}
	if got != counts:
		raise ValueError(f"the record holds {got[3]} 3-vectors and {got[2]} 2-vectors, not {counts[3]} and {counts[2]}")
	total = RECORD_HEADER_WORDS + sum(counts[d] * d * len(RECORD_FIELDS[d]) for d in (3, 2))
	if word(3) != total:
		raise ValueError(f"the record is {word(3)} words, not {total}")
	at = RECORD_HEADER_WORDS
	out = {}
	for dim in (3, 2):
		out[dim] = []
		for _ in range(counts[dim]):
			entry = {}
			for field in RECORD_FIELDS[dim]:
				entry[field] = tuple(signed(word(at + c)) for c in range(dim))
				at += dim
			out[dim].append(entry)
	return out


def check_dim(dim, expected, record, stated):
	"""Prints vec{dim}'s errors and returns its problems."""
	problems = []
	for i, ((kind, v), entry) in enumerate(zip(expected, record)):
		if entry["input"] != v:
			return [f"vec{dim} vector {i} ({kind}) is {entry['input']} in the record, not {v}"]
	worst = {name: (0.0, None) for name in ("normalized", "control", "variant")}
	past_half = 0
	for (kind, v), entry in zip(expected, record):
		want = model(v)
		for field in EXACT_FIELDS[dim]:
			if entry[field] != want:
				problems.append(f"vec{dim} {field} of {v}: {entry[field]}, the header's arithmetic gives {want}")
		if entry["control"] != model(v, cut=True):
			problems.append(f"vec{dim} control of {v}: {entry['control']}, not {model(v, cut=True)}")
		for name in worst:
			e = error(v, entry[name])
			if e > worst[name][0]:
				worst[name] = (e, v)
		if error(v, entry["normalized"]) > 0.5:
			past_half += 1
	e, at = worst["normalized"]
	print(f"vec{dim}: {len(expected)} vectors, every unit vector the header's arithmetic exactly "
		f"(normalized, normalize{', start and end' if dim == 3 else ''})")
	print(f"  largest component error {e:.4f} steps at {at}; stated {stated}; past half a step on {past_half}")
	if e > stated:
		problems.append(f"vec{dim}: {e:.4f} steps at {at}, past the stated {stated}")
	if past_half == 0:
		problems.append(f"vec{dim}: no vector past half a step: the sweep does not reach what #628 is about")
	e, at = worst["control"]
	print(f"  control (cut, not rounded): {e:.4f} steps at {at}")
	if e <= stated:
		problems.append(f"vec{dim} control: {e:.4f} steps, within the stated {stated}: the check tells nothing")
	e, at = worst["variant"]
	print(f"  variant (rounded exactly): {e:.4f} steps at {at}")
	if e > 0.5:
		problems.append(f"vec{dim} variant: {e:.4f} steps at {at}, past half a step")
	return problems


def model_sweep(dim, stated):
	"""The modelled arithmetic over MODEL_THREADS * MODEL_PER_THREAD random vectors across fix16's range; the
	largest error and where, and the problems."""

	def run(seed):
		rng = random.Random(seed)
		best = (0.0, None)
		for _ in range(MODEL_PER_THREAD):
			k = rng.randrange(SWEEP_SCALES)
			v = tuple(signed(rng.getrandbits(32)) >> k for _ in range(dim))
			e = error(v, model(v))
			if e > best[0]:
				best = (e, v)
		return best

	t0 = time.time()
	with ThreadPoolExecutor(MODEL_THREADS) as pool:
		results = list(pool.map(run, [dim * 1000 + i for i in range(MODEL_THREADS)]))
	e, at = max(results, key=lambda r: r[0])
	print(f"  the model over {MODEL_THREADS * MODEL_PER_THREAD} more vectors: {e:.4f} steps at {at} "
		f"({time.time() - t0:.1f} s)")
	return [f"vec{dim} model: {e:.4f} steps at {at}, past the stated {stated}"] if e > stated else []


def report_cost(cost):
	"""Prints the cost pair by pair and returns a list of problems."""
	if cost is None or len(cost) < 2:
		return [f"no cost line: {cost}"]
	try:
		cks = int(cost[0])
		passes = []
		for field in cost[1:]:
			name, calls, ticks = field.split(":")
			passes.append((name, int(calls), int(ticks)))
	except ValueError:
		return [f"the cost line is not numbers: {cost}"]
	if cks not in FRT_DIVISORS:
		return [f"the FRT counted with CKS1-0 {cks}, not phi/8, /32 or /128"]
	if any(t >= FRC_WRAP_TICKS for _, _, t in passes):
		return [f"a pass took {max(t for _, _, t in passes)} ticks, one FRC wrap or more"]
	divisor = FRT_DIVISORS[cks]
	empty = [t * divisor / c for name, c, t in passes if name[0] == "e"]
	if len(empty) != 2:
		return ["the cost line has not its two baseline passes"]
	base = min(empty)
	print(f"cost: ticks at phi/{divisor}; the baseline, a call through the pointer and its loop, "
		f"{' '.join(f'{e:.1f}' for e in empty)} cycles a call")
	problems = []
	# main.c's loops: for each set, function and variant, eight passes in TIMING_ORDER, the variant for h.
	runs = passes[1:-1]
	keys = [(set_key, fn, variant) for set_key in "sr" for fn in "uv" for variant in "hw"]
	if len(runs) != 8 * len(keys):
		return [f"{len(runs)} timed passes, not {8 * len(keys)}"]
	names = {"s": "the sweep, every scale", "r": "in range, no scale", "u": "vec3", "v": "vec2",
		"h": "rounded exactly", "w": "every component checked"}
	for n, (set_key, fn, variant) in enumerate(keys):
		group = runs[8 * n:8 * n + 8]
		want = [f"{fn}{'x' if k == 'x' else variant}{set_key}" for k in TIMING_ORDER]
		if [name for name, _, _ in group] != want:
			problems.append(f"passes {[name for name, _, _ in group]}, not {want}")
			continue
		pairs = [group[i:i + 2] for i in range(0, 8, 2)]
		exact = [t * divisor / c - base for pair in pairs for name, c, t in pair if name[1] == "x"]
		other = [t * divisor / c - base for pair in pairs for name, c, t in pair if name[1] != "x"]
		print(f"  {names[fn]}, {names[set_key]}, {names[variant]} ({group[0][1]} calls a pass), pairs "
			f"{' '.join(''.join(name[1] for name, _, _ in p) for p in pairs)}:")
		print(f"    library: {' '.join(f'{e:6.1f}' for e in exact)} cycles a unit vector")
		print(f"    variant: {' '.join(f'{o:6.1f}' for o in other)}; the last pair "
			f"{other[-1] - exact[-1]:+.1f} cycles, {other[-1] / exact[-1]:.2f} of the library's")
	return problems


def main():
	parser = argparse.ArgumentParser(description="The bound gamemath's exact unit vectors meet (#628), on the "
		"native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the disc from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("fix16_vec_unit_bound.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	problems = []
	stated = {}
	for dim in (3, 2):
		try:
			stated[dim] = stated_bound(dim)
		except (ValueError, OSError) as e:
			print(f"FAIL {e}")
			return 1
		derived = derived_bound(dim)
		print(f"vec{dim}: the arithmetic's bound {derived:.4f} steps, the header states {stated[dim]}")
		if stated[dim] < derived:
			problems.append(f"vec{dim}: the header states {stated[dim]}, under the arithmetic's {derived:.4f}")
	expected = all_vectors()

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"fix16_vec_unit_bound.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("fix16_vec_unit_bound.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-fix16_vec_unit_bound-"))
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
			cache_entries = read_cache(cache)
			for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
				if not cache_entries.get(name):
					print(f"FAIL: {name} not in CMakeCache.txt")
					return 1
			sdk = Path(cache_entries["CMAKE_HOME_DIRECTORY"])
			project = Path(__file__).resolve().parent / "fix16_vec_unit_bound"
			print(f"sdk: {sdk}")
			cmake = os.environ.get("CMAKE") or cache_entries.get("CMAKE_COMMAND") or "cmake"
			configure = [cmake, "-S", str(project), "-B", str(base / "build"),
				"-G", cache_entries["CMAKE_GENERATOR"],
				"--toolchain", cache_entries["CMAKE_TOOLCHAIN_FILE"],
				f"-DSATURN_SDK={sdk.as_posix()}",
				"-DSATURN_BUILD_SAMPLES=OFF", "-DSATURN_BUILD_TESTS=OFF"]
			for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
				if cache_entries.get(name):
					configure.append(f"-D{name}={cache_entries[name]}")
			# The reference tree's Janus, built once per tree, unless these options change it (#622).
			configure += buildtree.janus_args(cache_entries["CMAKE_CACHEFILE_DIR"], configure)
			for cmd in (configure, [cmake, "--build", str(base / "build")]):
				r = subprocess.run(cmd, capture_output=True, text=True)
				if r.returncode:
					print(buildlog.command_failure(cmd, r))
					return 1
			dirs = base / "build"

		cue = dirs / "fix16_vec_unit_bound.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} not found")
			return 1

		sci = base / "fix16_vec_unit_bound-sci-out.txt"
		code, lines, stderr = framecheck.run_emulator(run, cue, FRAMES, base / "frame.png", None, base / "dump",
			extra_args=["--sci-out", sci, *sci_project.until_args(run, LAST_LINE)])
		if code != 0:
			print(f"FAIL: exit {code}\n" + "\n".join(lines[-10:]) + f"\n{stderr[-2000:]}")
			return 1
		try:
			text = bytes(b for (_f, cpu, _c, b) in parse_sci_out(sci) if cpu == "master").decode("ascii", errors="replace")
		except (ValueError, OSError) as e:
			print(f"FAIL: {e}")
			return 1
		if LAST_LINE not in text.splitlines():
			print(f"FAIL the program did not reach its end\n{text[-200:]}")
			return 1
		cost = next((line.split(" ")[1:] for line in text.splitlines() if line.startswith("cost ")), None)

		try:
			record = read_record((base / "dump" / "vdp2-vram.bin").read_bytes(),
				{dim: len(expected[dim]) for dim in (3, 2)})
		except (ValueError, OSError) as e:
			print(f"FAIL: {e}")
			return 1
		for dim in (3, 2):
			problems += check_dim(dim, expected[dim], record[dim], stated[dim])
			problems += model_sweep(dim, stated[dim])

		problems += [f"cost: {p}" for p in report_cost(cost)]

		for problem in problems:
			print(f"FAIL {problem}")
		if problems:
			print(f"FAIL {len(problems)} problems")
			return 1
		print("ok")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
