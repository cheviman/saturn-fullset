"""
Name:         sgl_math.py
Description:  libsgl's math test (#18) on the native emulator: builds sdk/tests/sgl_math from a reference build
              of the sdk, runs the disc with --sci-out, and compares each case's line with the record
              spec/sgl/math.md gives for it. The disc also runs every record of slInversMatrix, slLookAt and
              slScrMatConv (spec/sgl/records/, through records.h) and counts the exact ones itself (#1254).
Version:      0.3.0
Created:      28-11-2026
Modified:     31-12-2026 (0.3.0: the records of spec/sgl/records/ on the SH-2, their cycles, #1254)
              16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
              08-12-2026 (0.1.2: the cost of slRotY, slTranslate and slCalcPoint, #569)
Author:       Sebastian Toyos

The expected values are read from spec/sgl/math.md at run time, never copied into this script, because the
spec is the reference (the clean room, docs/cleanroom.md).

The program also times passes of slRotY, slTranslate and slCalcPoint (main.c's _cost, #569) and prints the
matrix and point the last pass left ("costsum"): the cycles are information, not a check, and the sum is what two
builds of libsgl that give the same products must both print. So are the cycles of slInversMatrix and slLookAt
("heavy"), a call of each over a slLoadMatrix.

    py sdk/tests/sgl_math.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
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
import sgl_math_records
from sci_out import parse_sci_out, read_cache

# SDK discs reach their program near frame 855 with the US BIOS and math.md's probe took its dump at 1380;
# the cases print right after main starts, and the records take some frames more. The run stops at LAST_LINE.
FRAMES = 2400
# The program's last line on the SCI, its main's printf("done\n") before it loops: the runs stop at the end of
# the frame it went out in, FRAMES only the cap (#621).
LAST_LINE = "done"

CASES = (
	"slPopMatrix",
	"slPushMatrix",
	"slPushUnitMatrix",
	"slGetMatrix",
	"slUnitMatrix",
	"slUnitAngle",
	"slLoadMatrix",
	"slTransposeMatrix",
	"slTranslate",
	"slScale",
	"slRotX",
	"slRotY",
	"slRotZ",
	"slRotAX",
	"slInversMatrix",
	"slUnitTranslate",
	"slCalcPoint1",
	"slCalcPoint2",
	"slCalcPoint3",
) + tuple(f"slLookAt#{k}" for k in range(6)) + tuple(f"slInversMatrix#{k}" for k in range(1, 6))

RET_CASES = {"slPopMatrix", "slPushMatrix", "slPushUnitMatrix"}
POINTER_CASES = {"slGetMatrix", "slUnitMatrix", "slUnitAngle"}
MATRIX_CASES = {
	"slLoadMatrix",
	"slTransposeMatrix",
	"slTranslate",
	"slScale",
	"slRotX",
	"slRotY",
	"slRotZ",
	"slRotAX",
	"slInversMatrix",
	"slUnitTranslate",
}


# records.h's sets: (file, main.c's kind).
RECORD_SETS = (
	("slInversMatrix", "TEST_RECORD_INVERSE"),
	("slInversMatrix_general", "TEST_RECORD_INVERSE"),
	("slLookAt", "TEST_RECORD_LOOKAT_UNIT"),
	("slLookAt_general", "TEST_RECORD_LOOKAT"),
	("slScrMatSet", "TEST_RECORD_CONVERT"),
)


def write_records(path):
	"""Writes records.h; returns {set: how many cases}."""
	lines = ["/* Written by sgl_math.py from spec/sgl/records/ (#1254). */", ""]
	counts = {}
	table = []
	for name, kind in RECORD_SETS:
		cases = sgl_math_records.read(name)
		counts[name] = len(cases)
		lines.append(f"static const test_record_t _records_{name}[] = {{")
		for ins, outs in cases:
			outs = list(outs)
			if kind == "TEST_RECORD_CONVERT":
				# read() gives the inverse; slScrMatConv leaves it with the third row's signs changed.
				outs[6:9] = [-w & 0xFFFFFFFF for w in outs[6:9]]
			lines.append("\t{ { " + ", ".join(f"0x{v:08X}U" for v in ins) + " }, { "
				+ ", ".join(f"0x{v:08X}U" for v in outs) + " } },")
		lines += ["};", ""]
		table.append(f'\t{{ "{name}", {kind}, _records_{name}, {len(cases)} }},')
	lines += ["static const test_record_set_t _record_sets[] = {", *table, "};", ""]
	Path(path).write_text("\n".join(lines), encoding="utf-8", newline="\n")
	return counts


def check_records(text, counts):
	"""Prints each set's line and its misses and the heavy functions' cycles; returns the sets that failed."""
	seen = {}
	heavy = {}
	for line in text.splitlines():
		fields = line.split(" ")
		if fields[0] == "records" and len(fields) == 4:
			seen[fields[1]] = (int(fields[2]), int(fields[3]))
		elif fields[0] == "recordmiss":
			print(f"     {line}")
		elif fields[0] == "heavy" and len(fields) == 5:
			heavy[fields[1]] = (int(fields[2]), int(fields[3]), int(fields[4]))
	failed = []
	for name, count in counts.items():
		cases, exact = seen.get(name, (0, 0))
		good = cases == count and exact == count
		print(f"{'ok  ' if good else 'DIFF'} records {name}: {exact} of {count} exact")
		if not good:
			failed.append(name)
	for name in ("inverse", "lookat"):
		if name not in heavy or "load" not in heavy or heavy[name][2] not in FRT_DIVISORS:
			print(f"FAIL no cycles of {name}")
			failed.append(f"cycles of {name}")
			continue
		loops, ticks, cks = heavy[name]
		print(f"cost: {name} {(ticks - heavy['load'][1]) * FRT_DIVISORS[cks] / loops:.1f} cycles a call")
	return failed


def expected_records(math_md_path):
	"""case name -> expected text from spec/sgl/math.md's first Measured block per section."""
	text = Path(math_md_path).read_text(encoding="utf-8")
	sections = {}
	current = None
	for line in text.splitlines():
		m = re.match(r"^## `(\w+)`", line)
		if m:
			current = m.group(1)
			sections[current] = []
			continue
		if current is not None:
			sections[current].append(line)

	records = {}
	for func, lines in sections.items():
		# The first Measured block: from the first "Measured:" line to before "Measured: round 2".
		block = []
		in_block = False
		for line in lines:
			if line.startswith("Measured: round 2"):
				break
			if line.startswith("Measured:"):
				in_block = True
			if in_block:
				block.append(line)
		block_text = "\n".join(block)

		if func in ("slPopMatrix", "slPushMatrix", "slPushUnitMatrix"):
			vals = []
			for i in (1, 2, 3):
				m = re.search(rf"- returned \(ret{i}\):\s+([0-9A-Fa-f]+)", block_text)
				if m:
					vals.append(str(int(m.group(1), 16)))
			if len(vals) == 3:
				records[func] = "ret " + " ".join(vals)

		elif func in POINTER_CASES:
			m = re.search(r"- wrote through its pointer \(out1\):\s+([0-9A-Fa-f]+)", block_text)
			if m:
				records[func] = m.group(1)

		elif func in MATRIX_CASES:
			m = re.search(r"\(hex\s+([0-9A-Fa-f]+)\)", block_text)
			if m:
				records[func] = m.group(1)

		elif func == "slCalcPoint":
			# The "returned" lines are an address of SGL's own binary: not compared.
			for i in (1, 2, 3):
				m = re.search(rf"- wrote through its pointer \(out{i}\):\s+([0-9A-Fa-f]+)", block_text)
				if m:
					records[f"slCalcPoint{i}"] = m.group(1)

	# The #256 blocks ("Measured (#256)"): slLookAt's lines after its setup give the 12 words read back, in
	# order (slLookAt#0 to #5); slInversMatrix's numbered lines give the words "after" (slInversMatrix#1 to #5).
	for func, lines in sections.items():
		text256 = "\n".join(lines)
		if "Measured (#256)" not in text256:
			continue
		text256 = text256[text256.index("Measured (#256)"):]
		if func == "slLookAt":
			k = 0
			for line in text256.splitlines():
				m = re.match(r"- slUnitMatrix\(CURRENT\).*angle [0-9A-Fx]+: ([0-9A-F ;]+)$", line)
				if m:
					records[f"slLookAt#{k}"] = "".join(re.findall(r"[0-9A-F]{8}", m.group(1)))
					k += 1
		elif func == "slInversMatrix":
			for line in text256.splitlines():
				m = re.match(r"- (\d+), .*; after ([0-9A-F ;]+)$", line)
				if m:
					records[f"slInversMatrix#{m.group(1)}"] = "".join(re.findall(r"[0-9A-F]{8}", m.group(2)))

	return records


def compare(text, expected):
	"""One (case, verdict, detail) per case in CASES order."""
	lines = {}
	for line in text.splitlines():
		if " " in line:
			case, _, value = line.partition(" ")
			lines[case] = value

	results = []
	for case in CASES:
		if case not in expected:
			results.append((case, "NO RECORD", ""))
			continue
		if case not in lines:
			results.append((case, "MISSING", ""))
			continue

		exp = expected[case]
		got = lines[case]

		if case in RET_CASES:
			if got == exp:
				results.append((case, "ok", ""))
			else:
				results.append((case, "DIFF", f"{got} where the record has {exp}"))
		else:
			# The records of slGetMatrix, slUnitMatrix and slUnitAngle hold 36 bytes (9 words); the
			# program prints 48 bytes (12 words), so the program's hex must start with the record's.
			if got.startswith(exp):
				results.append((case, "ok", ""))
			else:
				details = []
				exp_words = [exp[i:i + 8] for i in range(0, len(exp), 8)]
				got_words = [got[i:i + 8] for i in range(0, len(got), 8)]
				for i in range(min(len(exp_words), len(got_words))):
					if exp_words[i] != got_words[i]:
						details.append(f"word {i}: {got_words[i]} where the record has {exp_words[i]}")
						if len(details) >= 6:
							details.append("...")
							break
				results.append((case, "DIFF", "; ".join(details)))

	return results


# The FRT's divisor by TCR's CKS1-0: phi/8, /32, /128 (SH7604 hardware manual, TCR, p.302).
FRT_DIVISORS = {0: 8, 1: 32, 2: 128}
# One FRC wrap, FRC being 16 bits (11.2.1, p.298): a pass must take fewer ticks (main.c's _cost note).
FRC_WRAP_TICKS = 0x10000


def report_cost(text):
	"""Prints the cost line's cycles and the costsum; returns a problem or None."""
	cost = None
	costsum = None
	for line in text.splitlines():
		fields = line.split(" ")
		if fields[0] == "cost":
			cost = fields[1:]
		elif fields[0] == "costsum" and len(fields) == 2:
			costsum = fields[1]
	if cost is None or len(cost) < 3:
		return f"no cost line: {cost}"
	try:
		iterations, cks = int(cost[0]), int(cost[1])
		passes = [(field[0], int(field[1:])) for field in cost[2:]]
	except (ValueError, IndexError):
		return f"the cost line is not numbers: {cost}"
	if cks not in FRT_DIVISORS:
		return f"the FRT counted with CKS1-0 {cks}, not phi/8, /32 or /128"
	if any(t >= FRC_WRAP_TICKS for _, t in passes):
		return f"a pass took {max(t for _, t in passes)} ticks, one FRC wrap or more"
	calls = [t for kind, t in passes if kind == "s"]
	empty = [t for kind, t in passes if kind == "e"]
	if not calls or not empty:
		return f"the cost line lacks the calls' or the baseline's passes: {cost}"
	divisor = FRT_DIVISORS[cks]
	print(f"cost: {iterations} loops a pass, ticks at phi/{divisor} in pass order {' '.join(cost[2:])}")
	print(f"  slRotY + slTranslate + slCalcPoint: {calls[-1] * divisor / iterations:.1f} cycles a loop, "
		f"{(calls[-1] - empty[-1]) * divisor / iterations:.1f} without the loop's own (last passes)")
	print(f"costsum {costsum}")
	return None


def main():
	parser = argparse.ArgumentParser(description="libsgl's math test (#18) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the disc from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("sgl_math.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_math.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("sgl_math.py: --sci-out is the native emulator's (chevoz_headless, #149); htmlsaturn stays as it is", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-sgl_math-"))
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
			project = Path(__file__).resolve().parent / "sgl_math"

			cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"

			write_records(base / "records.h")
			configure = [cmake, "-S", str(project), "-B", str(base / "build"),
				f"-DTEST_RECORDS_DIR={base.as_posix()}",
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

		cue = dirs / "sgl_math.cue"
		if not cue.is_file():
			print(f"FAIL: {cue} not found")
			return 1

		math_md = Path(__file__).resolve().parent.parent.parent / "spec" / "sgl" / "math.md"
		if not math_md.is_file():
			print(f"FAIL: {math_md} not found")
			return 1
		expected = expected_records(math_md)

		out_file = base / "sgl_math-sci-out.txt"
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

		results = compare(text, expected)
		cost_problem = report_cost(text)
		if cost_problem:
			print(f"FAIL {cost_problem}")
		failed = 1 if cost_problem else 0
		counts = {name: len(sgl_math_records.read(name)) for name, _kind in RECORD_SETS}
		bad_sets = check_records(text, counts)
		failed += len(bad_sets)
		for case, verdict, detail in results:
			if verdict == "ok":
				print(f"ok   {case}")
			else:
				failed += 1
				print(f"{verdict} {case}: {detail}")

		if failed:
			print(f"FAIL {failed} of {len(results) + len(counts)}")
			return 1
		print("ok")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
