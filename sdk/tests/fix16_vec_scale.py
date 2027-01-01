"""
Name:         fix16_vec_scale.py
Description:  gamemath's vector scale without libgcc's shifts by a count (#627) on the native emulator: builds
              sdk/tests/fix16_vec_scale from a reference build of the sdk, runs the disc with --dump and --sci-out,
              and checks that the library's unit vectors (exact and #588's option) and lengths give the same words
              as a copy of them with the scale as it was before #627, over a sweep that reaches every scale (a length
              scaled down, past 32.0, is #1270's and not compared: fix16_vec_length.py checks it); that the control (the
              copy with its down scale rounded instead of cut) differs; that no function of the
              library's scale reaches libgcc's shifts by a count in the ELF while the copy does; and reads the
              cycles of each, before against after, pair by pair.
Version:      0.2.0
Created:      10-12-2026
Modified:     01-01-2027 (0.2.0: a length past 32.0 isn't the copy's since #1270),
              16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              10-12-2026
Author:       Sebastian Toyos

Why the reference is the copy and not the hardware: #627 changes how the scale is worked out, not what it gives,
so what it must keep is the old words, bit for bit; the unit vectors' and lengths' own reference (Python's exact
integers and floats) is fix16_vec3.py's, fix16_vec2.py's, fix16_vec3_cxx.py's and fix16_vec_newton.py's, which
print the same before and after #627.

    py sdk/tests/fix16_vec_scale.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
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

# SDK discs reach their program near frame 855 with the US BIOS; the cost line, about 1.6 KB at the SCI's
# 9600 bit/s, takes about two seconds more.
FRAMES = 2180
# main.c's last line, before it loops: the run stops at the end of the frame it went out in (#621).
LAST_LINE = "done"

WORD = 1 << 32

# main.c's rules.
SWEEP_LCG_MUL = 1664525
SWEEP_LCG_ADD = 1013904223
SWEEP_SEED = 627
SWEEP_SCALES = 32
SWEEP_PER_SCALE = 8
SWEEP_COUNT = SWEEP_SCALES * SWEEP_PER_SCALE
RANGE_COUNT = 64
RANGE_MIN = 0x00100000
RANGE_FRACTION_MASK = 0x000FFFFF
RANGE_SIGN_BIT = 0x80000000
RANGE_OTHER_SHIFT = 12
FIX16_MAX = 0x7FFFFFFF
FIX16_MIN = -0x80000000
NAMED = {
	3: [(FIX16_MAX, FIX16_MAX, FIX16_MAX), (FIX16_MIN, 0, 0), (FIX16_MIN, FIX16_MAX, 0), (1, 0, 0), (0, 0, -1),
		(3, -4, 0), (0, 0, 0)],
	2: [(FIX16_MAX, FIX16_MAX), (FIX16_MIN, 0), (FIX16_MIN, FIX16_MIN), (1, 0), (0, -1), (3, -4), (0, 0)],
}
RECORD_OFFSET = 0
RECORD_MAGIC = 0x36323753
RECORD_HEADER_WORDS = 4
# Each vector's record after its input: (name, words) in order, the library's (after) before the copy's (before).
RECORD_FIELDS = {
	3: (("unit_after", 3), ("unit_before", 3), ("option_after", 3), ("option_before", 3), ("length_after", 1),
		("length_before", 1), ("unit_control", 3), ("length_control", 1)),
	2: (("unit_after", 2), ("unit_before", 2), ("option_after", 2), ("option_before", 2), ("length_after", 1),
		("length_before", 1)),
}
# 512 KB, the size of vdp2-vram.bin in the dump.
VDP2_VRAM_SIZE = 0x80000

# fix16_vec-internal.h's scale: the largest component's magnitude brought into [16.0, 32.0).
SCALED_MIN = 0x00100000
SCALED_LIMIT = 0x00200000
# Every scale a fix16 reaches: down by 2^1 to 2^11 (from 2^31), up by 2^1 to 2^20 (from one step), and none.
SHIFTS = range(-20, 12)

# The FRT's divisor by TCR's CKS1-0: phi/8, /32, /128 (SH7604 hardware manual, TCR, p.302).
FRT_DIVISORS = {0: 8, 1: 32, 2: 128}
# One FRC wrap, FRC being 16 bits (11.2.1, p.298): a pass must take fewer ticks.
FRC_WRAP_TICKS = 0x10000
FUNCTIONS = {"u": "vec3 exact unit vector", "n": "vec3 option (table, two Newton steps)", "l": "vec3 length",
	"v": "vec2 exact unit vector", "m": "vec2 option (table, two Newton steps)", "k": "vec2 length"}
SETS = {"s": "the sweep, every scale", "r": "in range, no scale"}

# The library's functions whose scale #627 changed, and the copy's (the disassembly's control): the SH's C names
# carry a leading underscore. A static name may carry an LTO or a cloning suffix.
# The library's that main.c calls (the linker drops the others: --gc-sections).
AFTER_FUNCTIONS = ("fix16_vec3_normalized", "fix16_vec3_normalized_table_newton2", "fix16_vec3_length",
	"fix16_vec2_normalized", "fix16_vec2_normalized_table_newton2", "fix16_vec2_length")
BEFORE_FUNCTIONS = ("_before_vec3_normalized", "_before_vec3_normalized_table_newton2", "_before_vec3_length",
	"_before_vec2_normalized", "_before_vec2_normalized_table_newton2", "_before_vec2_length")
# libgcc's shifts by a count on the SH (its lib1funcs.S): arithmetic right, left, logical right.
SHIFT_HELPERS = ("__ashrsi3", "__ashlsi3", "__lshrsi3", "__ashrsi3_r0", "__ashlsi3_r0", "__lshrsi3_r0")


def signed(word):
	word &= 0xFFFFFFFF
	return word - WORD if word & 0x80000000 else word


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
			v = (range_largest(),) + tuple(lcg.next() >> RANGE_OTHER_SHIFT for _ in range(dim - 1))
			out[dim].append(("range", v))
		out[dim] += [("named", v) for v in NAMED[dim]]
	return out


def scale_shift(v):
	"""fix16_vec-internal.h's scale of v: n > 0 scaled down by 2^n, n < 0 up, None for the zero vector."""
	largest = max(abs(c) for c in v)
	if largest == 0:
		return None
	shift = 0
	while largest >= SCALED_LIMIT:
		largest >>= 1
		shift += 1
	while largest < SCALED_MIN:
		largest <<= 1
		shift -= 1
	return shift


def read_record(dump, counts):
	"""{dim: [{field: tuple}]} from VDP2 VRAM, or raises ValueError."""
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
	total = RECORD_HEADER_WORDS + sum(counts[d] * (d + sum(n for _, n in RECORD_FIELDS[d])) for d in (3, 2))
	if word(3) != total:
		raise ValueError(f"the record is {word(3)} words, not {total}")

	at = RECORD_HEADER_WORDS
	out = {}
	for dim in (3, 2):
		out[dim] = []
		for _ in range(counts[dim]):
			entry = {"input": tuple(signed(word(at + c)) for c in range(dim))}
			at += dim
			for field, n in RECORD_FIELDS[dim]:
				entry[field] = tuple(signed(word(at + c)) for c in range(n))
				at += n
			out[dim].append(entry)
	return out


def check_dim(dim, expected, record):
	"""Prints vec{dim}'s comparison and returns its problems."""
	problems = []
	for i, ((kind, v), entry) in enumerate(zip(expected, record)):
		if entry["input"] != v:
			problems.append(f"vec{dim} vector {i} ({kind}) is {entry['input']} in the record, not {v}")
			return problems
	shifts = {}
	differ = {name: 0 for name in ("unit", "option", "length")}
	for (kind, v), entry in zip(expected, record):
		s = scale_shift(v)
		shifts[s] = shifts.get(s, 0) + 1
		for name in differ:
			# A length scaled down is no longer the scale's: #1270 takes it from the 64-bit sum of the squares
			# (fix16_vec_length.py checks it against the exact root).
			if name == "length" and s is not None and s > 0:
				continue
			if entry[f"{name}_after"] != entry[f"{name}_before"]:
				differ[name] += 1
				if differ[name] <= 3:
					problems.append(f"vec{dim} {name} of {v}: after {entry[f'{name}_after']}, before "
						f"{entry[f'{name}_before']}")
	missing = [s for s in SHIFTS if s not in shifts]
	print(f"vec{dim}: {len(expected)} vectors; scales reached (n: count, n > 0 down by 2^n, n < 0 up): "
		+ " ".join(f"{s}:{shifts[s]}" for s in sorted(k for k in shifts if k is not None))
		+ f", zero vector: {shifts.get(None, 0)}")
	if missing:
		problems.append(f"vec{dim}: scales not reached: {missing}")
	for name, count in differ.items():
		print(f"  {name}: after and before differ on {count} of {len(expected)} vectors")
		if count:
			problems.append(f"vec{dim} {name}: after and before differ on {count} vectors")
	if dim == 3:
		# The control: the copy's down scale rounded to the nearest. It must change some words, or the comparison
		# above could not tell a scale that differs.
		for name in ("unit",):
			count = sum(1 for e in record if e[f"{name}_control"] != e[f"{name}_after"])
			down = sum(1 for (_, v) in expected if (scale_shift(v) or 0) > 0)
			print(f"  control (down scale rounded) {name}: differs from after on {count} vectors "
				f"({down} are scaled down)")
			if count == 0:
				problems.append(f"control {name}: the rounded scale gives the same words; the comparison tells nothing")
	return problems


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
	for set_key, set_name in SETS.items():
		for fn, fn_name in FUNCTIONS.items():
			order = [(name[1], c, t) for name, c, t in passes if name[0] == fn and name[2] == set_key]
			pairs = [order[i:i + 2] for i in range(0, len(order), 2)]
			if len(pairs) != 4 or any(sorted(v for v, _, _ in pair) != ["a", "b"] for pair in pairs):
				problems.append(f"{fn_name}, {set_name}: the passes are not four pairs of before and after: {order}")
				continue
			firsts = [pair[0][0] for pair in pairs]
			if firsts.count("a") != firsts.count("b"):
				problems.append(f"{fn_name}, {set_name}: each version must come first as often: {firsts}")
				continue
			before = [t * divisor / c - base for pair in pairs for v, c, t in pair if v == "b"]
			after = [t * divisor / c - base for pair in pairs for v, c, t in pair if v == "a"]
			signs = ["-" if a < b else ("+" if a > b else "0") for b, a in zip(before, after)]
			print(f"  {fn_name}, {set_name} ({order[0][1]} calls a pass), pairs in order "
				f"{' '.join(''.join(v for v, _, _ in p) for p in pairs)}:")
			print(f"    before: {' '.join(f'{b:6.1f}' for b in before)} cycles a call")
			print(f"    after:  {' '.join(f'{a:6.1f}' for a in after)}")
			print(f"    after minus before: {' '.join(signs)}; the last pair {after[-1] - before[-1]:+.1f} cycles, "
				f"after {after[-1] / before[-1]:.2f} of before")
			if any(s != "-" for s in signs):
				problems.append(f"{fn_name}, {set_name}: after is not faster in every pair ({' '.join(signs)})")
	return problems


def disassembly_check(objdump, elf):
	"""The functions each of AFTER_FUNCTIONS and BEFORE_FUNCTIONS reaches, through the calls and literal pool
	references the disassembly shows, and the libgcc shifts among them: none from the library's, some from the
	copy's (the control). A list of problems."""
	r = subprocess.run([objdump, "-d", str(elf)], capture_output=True, text=True)
	if r.returncode:
		return [f"objdump failed: {r.stderr.strip()}"]
	refs = {}
	current = None
	for line in r.stdout.splitlines():
		head = re.match(r"^[0-9a-f]+ <(.+)>:$", line)
		if head:
			current = head.group(1)
			refs[current] = set()
			continue
		if current is None:
			continue
		for target in re.findall(r"<([^>+]+)>", line):
			if target != current:
				refs[current].add(target)

	def base(name):
		return (name[1:] if name.startswith("_") else name).split(".")[0]

	by_base = {}
	for name in refs:
		by_base.setdefault(base(name), []).append(name)
	helpers = {h for h in SHIFT_HELPERS}

	def reached(root):
		seen, todo = set(), list(by_base.get(root, []))
		while todo:
			name = todo.pop()
			if name in seen:
				continue
			seen.add(name)
			for target in refs.get(name, ()):
				if target in refs and base(target) not in helpers:
					todo.append(target)
		return seen

	problems = []
	for group, functions, want in (("after", AFTER_FUNCTIONS, False), ("before", BEFORE_FUNCTIONS, True)):
		for fn in functions:
			if fn not in by_base:
				problems.append(f"disassembly: {fn} is not in {elf.name}")
				continue
			names = reached(fn)
			found = sorted({base(t) for n in names for t in refs[n] if base(t) in helpers})
			print(f"disassembly: {fn} ({group}) reaches {len(names)} functions, libgcc shifts: "
				f"{', '.join(found) if found else 'none'}")
			if bool(found) != want:
				problems.append(f"disassembly: {fn} ({group}) " + ("reaches " + ", ".join(found) if found
					else "reaches no libgcc shift, so the check tells nothing"))
	return problems


def main():
	parser = argparse.ArgumentParser(description="gamemath's vector scale without libgcc's shifts (#627) on the "
		"native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the disc from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("fix16_vec_scale.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	expected = {dim: v for dim, v in all_vectors().items()}

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"fix16_vec_scale.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("fix16_vec_scale.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-fix16_vec_scale-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		objdump = None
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
			project = Path(__file__).resolve().parent / "fix16_vec_scale"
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
			objdump = read_cache(base / "build" / "CMakeCache.txt").get("CMAKE_OBJDUMP")

		cue = dirs / "fix16_vec_scale.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} not found")
			return 1

		sci = base / "fix16_vec_scale-sci-out.txt"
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
			problems += check_dim(dim, expected[dim], record[dim])

		if objdump:
			elf = next((p for p in dirs.glob("*.elf") if p.stem.startswith("fix16_vec_scale")), None)
			if elf is None:
				problems.append(f"no ELF in {dirs} for objdump")
			else:
				problems += disassembly_check(objdump, elf)
		else:
			print("disassembly: not checked (--discs: no build here to take objdump from)")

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
