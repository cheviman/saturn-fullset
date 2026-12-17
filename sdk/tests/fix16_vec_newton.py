"""
Name:         fix16_vec_newton.py
Description:  gamemath's fast unit vector test (#588) on the native emulator: builds sdk/tests/fix16_vec_newton from a
              reference build of the sdk, runs the disc with --dump and --sci-out, checks every unit vector
              fix16_vec3_normalized_table_newton2 and fix16_vec2_normalized_table_newton2 gave against the exact
              one worked out with Python's integers, checks that both controls fail, and reports the cycles of one
              unit vector, exact against the option, pass by pass.
Version:      0.2.1
Created:      08-12-2026
Modified:     16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
Author:       Sebastian Toyos

The reference is external: the exact unit vector of the vector the disc was given, each component v * 2^16 / |v|
worked out with integers (|v| as the integer root of the squared length times 2^192), and the error of each
component and of the unit vector's length against it. The largest errors allowed are the ones fix16_vec3.h and
fix16_vec2.h state ("each component within ... steps", "length within ... steps of 1.0"): the script reads them from
the headers, so the statement and the check cannot drift apart.

The vectors (main.c's rules, made here again and checked to be the record's): both ends of every entry of the table's
range, a sweep across fix16's range (every component a word of the LCG shifted right by 0 to 31) and the named ends.
The option's components must also be the arithmetic fix16_vec-internal.h states exactly (gen_vec_newton.py's
reciprocal, the same rule that writes the table): a check that the C is the rule, beside the one against the exact
unit vector. normalize and normalized must agree. The exact functions' errors are reported, not checked here:
fix16_vec3.py and fix16_vec2.py judge them.

The controls, the same code with one thing wrong: one Newton step fewer, and every index reading its neighbour's
entry (8 with 9, 10 with 11...). Each must pass the stated error somewhere, or the test could not tell them from the
option; nm shows each is a function of its own in the ELF.

The cost is information, not a check: the FRT ticks of each pass (phi/8, 8 cycles a tick, from cpu_init) over the
calls of a pass, each call through a volatile pointer and its loop, the baseline's taken out. The passes of the
exact and the option are interleaved, each first in half the pairs (xnnx nxxn): the sign of the option minus the
exact is read pair by pair. Over the sweep (every scale of fix16) and over the edges (vectors already in [16.0,
32.0), whose scale moves nothing), for the 3-vector and the 2-vector.

    py sdk/tests/fix16_vec_newton.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
"""

import argparse
import importlib.util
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

# SDK discs reach their program near frame 855 with the US BIOS; the program's work and the cost line take well
# under a second more.
FRAMES = 1680
# main.c's last line, before it loops: the run stops at the end of the frame it went out in, FRAMES only the cap
# (#621). The dump is then that frame's: the VDP2 record is whole before it (main.c writes its header last, and
# nothing else writes VDP2 VRAM), and the frame's picture isn't read.
LAST_LINE = "done"

SDK = Path(__file__).resolve().parent.parent
GENERATOR = SDK / "janus" / "libjanus" / "gamemath" / "fix16" / "gen_vec_newton.py"
HEADERS = {
	3: SDK / "janus" / "libjanus" / "gamemath" / "gamemath" / "fix16" / "fix16_vec3.h",
	2: SDK / "janus" / "libjanus" / "gamemath" / "gamemath" / "fix16" / "fix16_vec2.h",
}

FIX16_ONE = 1 << 16
WORD = 1 << 32
# The exact root's fraction bits: |v| times 2^96, so the reference is off by under 2^-60 steps.
ROOT_BITS = 96

# main.c's rules.
EDGE_INDEX_END = {3: 96, 2: 64}
EDGE_SPREAD_INDEX = 32
EDGE_X_MIN = 0x00100000
EDGE_X_END = 0x00200000
EDGE_SQUARE_SHIFT = 16
SWEEP_LCG_MUL = 1664525
SWEEP_LCG_ADD = 1013904223
SWEEP_SEED = 588
SWEEP_SCALES = 32
SWEEP_PER_SCALE = 8
SWEEP_COUNT = SWEEP_SCALES * SWEEP_PER_SCALE
FIX16_MAX = 0x7FFFFFFF
FIX16_MIN = -0x80000000
NAMED = {
	3: [(FIX16_MAX, FIX16_MAX, FIX16_MAX), (FIX16_MIN, 0, 0), (FIX16_MIN, FIX16_MAX, 0), (1, 0, 0), (0, 0, -1),
		(3, -4, 0), (0, 0, 0)],
	2: [(FIX16_MAX, FIX16_MAX), (FIX16_MIN, 0), (FIX16_MIN, FIX16_MIN), (1, 0), (0, -1), (3, -4), (0, 0)],
}
RECORD_OFFSET = 0
RECORD_MAGIC = 0x3538384E
RECORD_HEADER_WORDS = 4
# Each vector's record: the input, the option, the option in place, the exact, the control with one step fewer and
# the control with the neighbour's entry.
RECORD_FIELDS = ("input", "option", "in_place", "exact", "one_step", "neighbour")
# 512 KB, the size of vdp2-vram.bin in the dump.
VDP2_VRAM_SIZE = 0x80000

# The FRT's divisor by TCR's CKS1-0: phi/8, /32, /128 (SH7604 hardware manual, TCR, p.302).
FRT_DIVISORS = {0: 8, 1: 32, 2: 128}
# One FRC wrap, FRC being 16 bits (11.2.1, p.298): a pass must take fewer ticks.
FRC_WRAP_TICKS = 0x10000

# The functions nm must find in the ELF as their own: the option's, and the controls' (a static name may carry an
# LTO or a cloning suffix).
NM_SYMBOLS = ("fix16_vec3_normalized_table_newton2", "fix16_vec2_normalized_table_newton2",
	"__fix16_vec_newton_table", "_control_vec3", "_control_vec2", "_neighbour_table", "_control_reciprocal")


def load_generator():
	spec = importlib.util.spec_from_file_location("gen_vec_newton", GENERATOR)
	module = importlib.util.module_from_spec(spec)
	spec.loader.exec_module(module)
	return module


def stated_bounds(dim):
	"""The header's largest errors: (each component, the length), in steps."""
	text = HEADERS[dim].read_text(encoding="utf-8")
	# The option's first documentation block, fix16_vec{dim}_normalize_table_newton2's.
	block = text[text.index("with a table's guess and two Newton steps"):]
	comp = re.search(r"each component within ([0-9.]+) steps", block)
	length = re.search(r"length within ([0-9.]+) steps of 1\.0", block)
	if not comp or not length:
		raise ValueError(f"{HEADERS[dim].name} does not state the option's errors")
	return float(comp.group(1)), float(length.group(1))


def signed(word):
	word &= 0xFFFFFFFF
	return word - WORD if word & 0x80000000 else word


def edge_sqr(n, x):
	return (n * x * x) >> EDGE_SQUARE_SHIFT


def edge_x(n, lo, hi):
	"""The least x in [2^20, 2^21) whose S = (n * x^2) >> 16 is lo or more, and the largest whose S is under hi."""
	x_lo = next(x for x in range(max(EDGE_X_MIN, math.isqrt(((lo << EDGE_SQUARE_SHIFT) + n - 1) // n) - 2),
		EDGE_X_END) if edge_sqr(n, x) >= lo)
	x_hi = math.isqrt(((hi << EDGE_SQUARE_SHIFT) - 1) // n) + 2
	x_hi = min(x_hi, EDGE_X_END - 1)
	while edge_sqr(n, x_hi) >= hi:
		x_hi -= 1
	return x_lo, x_hi


def vectors(dim, g):
	"""main.c's vectors for a 3-vector or a 2-vector, in its order, with each one's kind (edge index or not)."""
	out = []
	for index in range(g.INDEX_FIRST, EDGE_INDEX_END[dim]):
		lo, hi = index << g.INDEX_SHIFT, (index + 1) << g.INDEX_SHIFT
		spread = index >= EDGE_SPREAD_INDEX
		for x in edge_x(dim if spread else 1, lo, hi):
			v = (x,) + tuple(x if spread else 0 for _ in range(dim - 1))
			out.append((("edge", index), v))
	return out


def all_vectors(g):
	lists = {3: vectors(3, g), 2: vectors(2, g)}
	lcg = SWEEP_SEED
	for dim in (3, 2):
		for k in range(SWEEP_SCALES):
			for _ in range(SWEEP_PER_SCALE):
				comps = []
				for _ in range(dim):
					lcg = (lcg * SWEEP_LCG_MUL + SWEEP_LCG_ADD) & 0xFFFFFFFF
					comps.append(signed(lcg) >> k)
				lists[dim].append((("sweep", k), tuple(comps)))
		lists[dim] += [(("named", i), v) for i, v in enumerate(NAMED[dim])]
	return lists


def model_unit(v, g, entries):
	"""The option's unit vector as fix16_vec-internal.h states its arithmetic."""
	largest = max(abs(c) for c in v)
	if largest == 0:
		return tuple(0 for _ in v)
	shift = 0
	while largest >= EDGE_X_END:
		largest >>= 1
		shift += 1
	while largest < EDGE_X_MIN:
		largest <<= 1
		shift -= 1
	scaled = [c >> shift if shift >= 0 else signed(c << -shift) for c in v]
	sqr_length = (sum(c * c for c in scaled) >> 16) & 0xFFFFFFFF
	reciprocal = g.reciprocal(sqr_length, entries)
	return tuple((c * reciprocal + (1 << 31)) >> 32 for c in scaled)


def errors(v, u):
	"""The largest component error and the length error of u against v's exact unit vector, in steps."""
	q = sum(c * c for c in v)
	root = math.isqrt(q << (2 * ROOT_BITS))
	one = FIX16_ONE << ROOT_BITS
	comp = max(abs(ui * root - c * one) for c, ui in zip(v, u)) / root
	length = math.isqrt(sum(ui * ui for ui in u) << (2 * ROOT_BITS)) / (1 << ROOT_BITS) - FIX16_ONE
	return comp, length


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
	total = RECORD_HEADER_WORDS + sum(counts[d] * d * len(RECORD_FIELDS) for d in (3, 2))
	if word(3) != total:
		raise ValueError(f"the record is {word(3)} words, not {total}")

	at = RECORD_HEADER_WORDS
	out = {}
	for dim in (3, 2):
		out[dim] = []
		for _ in range(counts[dim]):
			entry = {}
			for field in RECORD_FIELDS:
				entry[field] = tuple(signed(word(at + c)) for c in range(dim))
				at += dim
			out[dim].append(entry)
	return out


def check_dim(dim, expected, record, g, entries, bounds):
	"""Prints the dimension's results and returns its problems."""
	problems = []
	comp_max, length_max = bounds
	worst = {name: [0.0, 0.0, None] for name in ("option", "exact", "one_step", "neighbour")}
	model_misses = 0
	for (kind, v), got in zip(expected, record):
		if got["input"] != v:
			problems.append(f"vec{dim} {kind}: the disc took {got['input']}, not {v}")
			continue
		if got["option"] != got["in_place"]:
			problems.append(f"vec{dim} {kind} {v}: normalized gave {got['option']}, normalize {got['in_place']}")
		if not any(v):
			for name in ("option", "exact"):
				if any(got[name]):
					problems.append(f"vec{dim} zero vector: {name} gave {got[name]}, not zero")
			continue
		model = model_unit(v, g, entries)
		if got["option"] != model:
			model_misses += 1
			if model_misses <= 5:
				problems.append(f"vec{dim} {kind} {v}: the option gave {got['option']}, the stated arithmetic {model}")
		for name in worst:
			comp, length = errors(v, got[name])
			w = worst[name]
			if comp > w[0]:
				w[0], w[2] = comp, (kind, v)
			w[1] = max(w[1], abs(length))

	option = worst["option"]
	print(f"vec{dim} option: largest component error {option[0]:.4f} steps (stated {comp_max}) at {option[2]}, "
		f"length {option[1]:.4f} (stated {length_max})")
	print(f"vec{dim} exact (information): largest component error {worst['exact'][0]:.4f} steps at "
		f"{worst['exact'][2]}, length {worst['exact'][1]:.4f}")
	if model_misses:
		problems.append(f"vec{dim}: {model_misses} unit vectors differ from the stated arithmetic")
	if option[0] > comp_max:
		problems.append(f"vec{dim}: a component {option[0]:.4f} steps off, past the stated {comp_max}")
	if option[1] > length_max:
		problems.append(f"vec{dim}: a length {option[1]:.4f} steps off 1.0, past the stated {length_max}")

	for name in ("one_step", "neighbour"):
		w = worst[name]
		passes = w[0] > comp_max or w[1] > length_max
		print(f"vec{dim} control {name}: largest component error {w[0]:.1f} steps at {w[2]}, length {w[1]:.1f}"
			f" ({'fails, as it must' if passes else 'PASSES'})")
		if not passes:
			problems.append(f"vec{dim}: the control {name} stays inside the stated error: the test cannot tell it")

	# Every entry of the table's range is reached at both ends.
	edges = [(kind[1], v) for (kind, v) in expected if kind[0] == "edge"]
	reached = {}
	gap = 0
	for index, v in edges:
		sqr = (sum(c * c for c in v) >> 16)
		got_index = sqr >> g.INDEX_SHIFT
		if got_index != index:
			problems.append(f"vec{dim}: the edge vector {v} has S {sqr:08X}, index {got_index}, not {index}")
			continue
		lo, hi = index << g.INDEX_SHIFT, (index + 1) << g.INDEX_SHIFT
		gap = max(gap, min(sqr - lo, hi - 1 - sqr))
		reached.setdefault(index, []).append(sqr)
	missing = [i for i in range(g.INDEX_FIRST, EDGE_INDEX_END[dim]) if len(reached.get(i, [])) != 2]
	if missing:
		problems.append(f"vec{dim}: entries not reached at both ends: {missing}")
	print(f"vec{dim} edges: {len(reached)} entries, each at both ends, the farthest {gap} units of S from its end "
		f"({gap / (1 << g.INDEX_SHIFT):.2e} of a range)")
	return problems


def report_cost(cost):
	"""Prints the cost and returns a problem or None."""
	if cost is None or len(cost) < 2:
		return f"no cost line: {cost}"
	try:
		cks = int(cost[0])
		passes = []
		for field in cost[1:]:
			calls, ticks = field[1:].split(":")
			passes.append((field[0], int(calls), int(ticks)))
	except ValueError:
		return f"the cost line is not numbers: {cost}"
	if cks not in FRT_DIVISORS:
		return f"the FRT counted with CKS1-0 {cks}, not phi/8, /32 or /128"
	if any(t >= FRC_WRAP_TICKS for _, _, t in passes):
		return f"a pass took {max(t for _, _, t in passes)} ticks, one FRC wrap or more"
	divisor = FRT_DIVISORS[cks]
	empty = [t * divisor / c for kind, c, t in passes if kind == "e"]
	if not empty:
		return "the cost line has no baseline pass"
	base = min(empty)

	def cycles(calls, ticks):
		"""Cycles a unit vector, the call and the loop (the baseline) taken out."""
		return ticks * divisor / calls - base

	print(f"cost: ticks at phi/{divisor}; the baseline, a call through the pointer and its loop, "
		f"{' '.join(f'{e:.1f}' for e in empty)} cycles a call")
	for label, dim, exact_kind, option_kind in (("sweep", 3, "x", "n"), ("sweep", 2, "y", "m"),
			("edges", 3, "X", "N"), ("edges", 2, "Y", "M")):
		order = [(kind, c, t) for kind, c, t in passes if kind in (exact_kind, option_kind)]
		pairs = [order[i:i + 2] for i in range(0, len(order), 2)]
		if not pairs or any(sorted(k for k, _, _ in pair) != sorted((exact_kind, option_kind)) for pair in pairs):
			return f"vec{dim} {label}'s passes do not come in pairs of exact and option: {order}"
		firsts = [pair[0][0] for pair in pairs]
		if firsts.count(exact_kind) != firsts.count(option_kind):
			return f"vec{dim} {label}: each must come first in as many pairs: {firsts}"
		exact = [cycles(c, t) for pair in pairs for kind, c, t in pair if kind == exact_kind]
		option = [cycles(c, t) for pair in pairs for kind, c, t in pair if kind == option_kind]
		signs = ["-" if o < e else ("+" if o > e else "0") for e, o in zip(exact, option)]
		calls = order[0][1]
		print(f"  vec{dim} {label} ({calls} unit vectors a pass), pair by pair in order "
			f"{' '.join(''.join(k for k, _, _ in p) for p in pairs)}:")
		print(f"    exact:  {' '.join(f'{e:6.1f}' for e in exact)} cycles a unit vector")
		print(f"    option: {' '.join(f'{o:6.1f}' for o in option)}")
		print(f"    option minus exact: {' '.join(signs)}; the last pair {option[-1] - exact[-1]:+.1f} cycles, "
			f"the option {option[-1] / exact[-1]:.2f} of the exact")
	return None


def nm_check(nm, elf):
	"""The symbols NM_SYMBOLS names, each found as its own in the ELF; a list of problems."""
	r = subprocess.run([nm, "-S", str(elf)], capture_output=True, text=True)
	if r.returncode:
		return [f"nm failed: {r.stderr.strip()}"]
	names = {}
	for line in r.stdout.splitlines():
		fields = line.split()
		if len(fields) == 4:
			# The SH's C names carry a leading underscore (_main for main).
			name = fields[3][1:] if fields[3].startswith("_") else fields[3]
			names.setdefault(name.split(".")[0], []).append((fields[3], int(fields[1], 16)))
	problems = []
	for symbol in NM_SYMBOLS:
		found = names.get(symbol)
		if not found:
			problems.append(f"nm: {symbol} is not in {elf.name}")
		else:
			print(f"nm: {', '.join(f'{name} ({size} bytes)' for name, size in found)}")
	return problems


def main():
	parser = argparse.ArgumentParser(description="gamemath's fast unit vector test (#588) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the disc from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("fix16_vec_newton.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	g = load_generator()
	entries = g.table()
	inc = Path(g.OUT).read_text(encoding="utf-8")
	if inc.replace("\r\n", "\n") != g.write(entries):
		print(f"FAIL {Path(g.OUT).name} is not what gen_vec_newton.py's rule writes")
		return 1
	try:
		bounds = {dim: stated_bounds(dim) for dim in (3, 2)}
	except (ValueError, OSError) as e:
		print(f"FAIL {e}")
		return 1
	expected = all_vectors(g)

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"fix16_vec_newton.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("fix16_vec_newton.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-fix16_vec_newton-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		nm = None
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
			project = Path(__file__).resolve().parent / "fix16_vec_newton"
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
			nm = read_cache(base / "build" / "CMakeCache.txt").get("CMAKE_NM")

		cue = dirs / "fix16_vec_newton.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} not found")
			return 1

		sci = base / "fix16_vec_newton-sci-out.txt"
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

		problems = []
		try:
			record = read_record((base / "dump" / "vdp2-vram.bin").read_bytes(),
				{dim: len(expected[dim]) for dim in (3, 2)})
		except (ValueError, OSError) as e:
			print(f"FAIL: {e}")
			return 1
		for dim in (3, 2):
			problems += check_dim(dim, expected[dim], record[dim], g, entries, bounds[dim])

		if nm:
			elf = next((p for p in (dirs.glob("*.elf")) if p.stem.startswith("fix16_vec_newton")), None)
			if elf is None:
				problems.append(f"no ELF in {dirs} for nm")
			else:
				problems += nm_check(nm, elf)
		else:
			print("nm: not run (--discs: no build here to take nm from)")

		cost_problem = report_cost(cost)
		if cost_problem:
			problems.append(f"cost: {cost_problem}")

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
