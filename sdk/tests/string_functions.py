"""
Name:         string_functions.py
Description:  The test of Janus's memcpy, memmove, memcmp and memchr (#926) on the native emulator: builds
              sdk/tests/string_functions from a reference build of the sdk, checks in the program's map that the
              four come from libjanus.a and none from picolibc's libc.a, runs the disc with --sci-out and reads the
              counts of its judges, its controls and the user break controller's
Version:      0.1.0
Created:      21-12-2026
Modified:     21-12-2026
Author:       Sebastian Toyos

The disc works out by itself, byte by byte, what C17 asks of each function (main.c says how), over every pair of
alignments, 0 to 99 bytes, the overlaps of memmove in both directions, a difference at each place for memcmp and a
match at each place for memchr. This script holds it to having judged every case: a judge that stops early says 0
wrong too.

The controls are in the disc: the same judges over a memcpy that writes nothing, a memmove that always goes up, a
memcmp that finds everything equal and a memchr that finds nothing must each count some wrong. The map's control is
an sdk before #926: a reference built from it links picolibc's four, and this check must fail.

The cost lines are printed as cycles a call, with the loop that calls; nothing is judged by them.

    py sdk/tests/string_functions.py <reference> [--keep FOLDER] [emulator options]
"""

import argparse
import re
import sys
from pathlib import Path

import framecheck
import sci_project

DISC = "string_functions"
FUNCTIONS = ("memcpy", "memmove", "memcmp", "memchr")
# SDK discs reach their program near frame 855 with the US BIOS; the judges take about 600 frames more.
FRAMES = 3000
LAST_LINE = "done"

# The FRT's divisor by TCR's CKS1-0: phi/8, /32, /128 (SH7604 hardware manual, TCR, p.302).
FRT_DIVISORS = {0: 8, 1: 32, 2: 128}

# main.c's cases, counted from its loops.
OFFSETS = 4
COPY_SIZES = 100
COMPARE_SIZES = 40
MOVE_SIZES = 24
# -33 to 33 without 10 to 14 and 18 to 30 on both sides
MOVE_DISTANCES = 67 - 2 * (5 + 13)
COPY_CALLS = OFFSETS * OFFSETS * COPY_SIZES
MOVE_CALLS = OFFSETS * MOVE_DISTANCES * MOVE_SIZES
# A difference at each of the size + 1 places, three values of it
COMPARE_CALLS = OFFSETS * OFFSETS * 3 * (COMPARE_SIZES * (COMPARE_SIZES + 1) // 2)
# Two values at each of COMPARE_SIZES + 8 places, each size and three past the object
FIND_CALLS = OFFSETS * (COMPARE_SIZES + 8) * 2 * (COMPARE_SIZES + 3)
CALLS = {
	"memcpy": COPY_CALLS,
	"memmove_apart": COPY_CALLS,
	"memmove": MOVE_CALLS,
	"memcmp": COMPARE_CALLS,
	"memchr": FIND_CALLS,
	"control_memcpy": COPY_CALLS,
	"control_memmove": MOVE_CALLS,
	"control_memcmp": COMPARE_CALLS,
	"control_memchr": FIND_CALLS,
}
# Both even: two addresses each, the even sizes; and the odd ones
BYTE_COPIES = 2 * 2 * (COPY_SIZES // 2)


def check_map(text):
	"""(name, passed, detail) for each function: the archive member ld took it from."""
	results = []
	for name in FUNCTIONS:
		ours = re.search(rf"libjanus\.a\({name}\.sx\.\w+\)", text) is not None
		theirs = re.search(rf"libc\.a\(([^)]*_{name}\.\w+\.\w+)\)", text)
		results.append((f"map: {name} is libjanus's", ours and theirs is None,
			f"libjanus.a's {'taken' if ours else 'not taken'}, picolibc's {theirs.group(1) if theirs else 'not taken'}"))
	return results


def check_lines(lines):
	"""(name, passed, detail) for each judge, each control and the byte stores."""
	fields = {line.split(" ")[0]: line.split(" ")[1:] for line in lines if line and not line.startswith("cost ")}
	results = []
	for name, calls in CALLS.items():
		try:
			got_calls, wrong = (int(value) for value in fields.get(name, []))
		except ValueError:
			results.append((name, False, f"no counts: {fields.get(name)}"))
			continue
		if got_calls != calls:
			results.append((name, False, f"{got_calls} calls judged, main.c's loops give {calls}"))
		elif name.startswith("control_"):
			results.append((name, wrong > 0, f"{wrong} wrong of {calls}: the judge must catch some"))
		else:
			results.append((name, wrong == 0, f"{wrong} wrong of {calls}"))
	try:
		even, even_bytes, odd, odd_bytes = (int(value) for value in fields.get("bytes", []))
	except ValueError:
		results.append(("bytes", False, f"no counts: {fields.get('bytes')}"))
		return results
	results.append(("memcpy, all even, stores no byte", even == BYTE_COPIES and even_bytes == 0,
		f"{even_bytes} of {even} copies stored one, {BYTE_COPIES} expected copies"))
	results.append(("control: an odd copy stores one", odd == BYTE_COPIES and odd_bytes == odd,
		f"{odd_bytes} of {odd} copies seen storing one, {BYTE_COPIES} expected"))
	return results


def print_costs(lines):
	for line in lines:
		if not line.startswith("cost "):
			continue
		name, offset, cks, calls, *sizes = line.split(" ")[1:]
		divisor = FRT_DIVISORS[int(cks)]
		cycles = " ".join(f"{size}:{int(ticks) * divisor / int(calls):.0f}" for size, ticks in
			(entry.split(":") for entry in sizes))
		print(f"cost: {name}, source {offset} off, cycles a call by size: {cycles}")


def main():
	parser = argparse.ArgumentParser(description="The test of Janus's memcpy, memmove, memcmp and memchr (#926).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"string_functions: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("string_functions: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-string_functions-")
	try:
		_sdk, entries = sci_project.sdk_folder(args.reference)
		sci_project.build(entries, Path(__file__).resolve().parent / DISC, base)
		results = check_map((base / "build" / f"{DISC}.map").read_text(encoding="utf-8", errors="replace"))
		lines = sci_project.run_disc(run, base, DISC, FRAMES, until=LAST_LINE)
	except (sci_project.ProjectError, OSError) as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)

	results += check_lines(lines)
	results.append(("the program reached its end", LAST_LINE in lines, f"last lines: {lines[-3:]}"))
	for name, passed, detail in results:
		print(f"{'ok  ' if passed else 'FAIL'} {name}: {detail}")
	print_costs(lines)
	failed = sum(1 for (_, passed, _) in results if not passed)
	print(f"string_functions: {failed} of {len(results)} checks failed" if failed
		else f"string_functions: {len(results)} checks passed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
