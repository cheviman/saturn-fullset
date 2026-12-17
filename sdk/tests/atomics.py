#!/usr/bin/env python3
"""
Name:         atomics.py
Description:  The test of C11's atomics on Janus (#497) on the native emulator: builds sdk/tests/atomics, runs its
              disc with --sci-out and checks each case of libjanus's __atomic and __sync functions and the two
              races of atomic_fetch_add, against an interrupt and against the other CPU
Version:      0.2.1
Created:      08-12-2026
Modified:     16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.0: the runs stop on the program's last line, --sci-until, #621)
Author:       Sebastian Toyos

Why it is built this way (#497): the build is the first check, since a C11 program's atomics on the SH-2 are calls
that nothing defined before. Each case prints what the operation gave and what C11 (7.17.7, 7.17.8) says it gives,
worked out by hand in main.c; this script checks that they agree and that every case in main.c printed. The races
need no reference value: each side counts its own adds, so the shared counter must end at their sum, and the side
that raced must really have run (interrupts taken; the slave's progress moving while the master added). The
control, --control plain, runs atomics_control, whose __atomic_fetch_add_4 is a plain read, add and write: both
sums must come out short, each race must still have run, and nothing else may fail.

    py sdk/tests/atomics.py <repository's build of the sdk> [--control plain] [--keep <folder>]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]
"""

import argparse
import re
import sys

import framecheck
import sci_project


# Two races of 200,000 adds a side take well under a second each once the BIOS hands over, near frame 855.
FRAMES = 2580

CASE = re.compile(r'^case (.+) 0x([0-9a-f]{16}) 0x([0-9a-f]{16})$')
CASES = re.compile(r'^cases (\d+)$')
IRQ = re.compile(r'^irq (\d+) (\d+) (\d+)$')
CPUS = re.compile(r'^cpus (\d+) (\d+) (\d+) (\d+) (\d+)$')
DONE = "atomics: done"
# The runs stop at the end of the frame DONE went out in, FRAMES only the cap (#621).


def count_cases(main_c):
	"""The CASE( calls in main.c, each of SIZE_CASES's counted once for each of its four sizes. Raises ValueError."""
	text = main_c.read_text(encoding="utf-8", errors="replace")
	start = text.index("#define SIZE_CASES")
	end = text.index("} while (false)", start)
	per_size = text[start:end].count("CASE(")
	sizes = len(re.findall(r'^\s*SIZE_CASES\(', text, re.MULTILINE))
	body = text[text.index("_values(void)"):text.index("#else", text.index("_values(void)"))]
	others = body.count("CASE(")
	if per_size == 0 or sizes == 0:
		raise ValueError(f"{main_c}: no SIZE_CASES")
	return per_size * sizes + others


def check(lines, control):
	"""The checks: a list of (name, passed, detail)."""
	results = []
	cases = [m for m in (CASE.match(line) for line in lines) if m]
	for m in cases:
		results.append((f"case {m.group(1)}", m.group(2) == m.group(3), f"got 0x{m.group(2)}, want 0x{m.group(3)}"))
	if not control:
		counted = [m for m in (CASES.match(line) for line in lines) if m]
		results.append(("every case printed", bool(counted) and int(counted[0].group(1)) == len(cases),
			f"{len(cases)} case lines, the program counted {counted[0].group(1) if counted else None}"))

	irq = next((m for m in (IRQ.match(line) for line in lines) if m), None)
	if irq is None:
		results.append(("irq line", False, "no irq line"))
	else:
		main_adds, irq_adds, counter = (int(g) for g in irq.groups())
		results.append(("interrupts taken", irq_adds > 0, "the FRT's handler never ran"))
		results.append(("irq counter is the sum", counter == main_adds + irq_adds,
			f"{counter}, want {main_adds} + {irq_adds} = {main_adds + irq_adds}"))

	cpus = next((m for m in (CPUS.match(line) for line in lines) if m), None)
	if cpus is None:
		results.append(("cpus line", False, "no cpus line"))
	else:
		master_adds, slave_adds, counter, before, after = (int(g) for g in cpus.groups())
		results.append(("the slave finished", slave_adds == master_adds, f"slave {slave_adds} of {master_adds}"))
		results.append(("the CPUs ran at once", after > before and before < slave_adds,
			f"slave's progress {before} when the master started, {after} when it ended"))
		results.append(("cpus counter is the sum", counter == master_adds + slave_adds,
			f"{counter}, want {master_adds} + {slave_adds} = {master_adds + slave_adds}"))

	results.append(("done", DONE in lines, "no done line"))
	return results


def main():
	parser = argparse.ArgumentParser(description="The test of C11's atomics on Janus (#497) on the native emulator.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--control", choices=["plain"],
		help="plain: the control, an __atomic_fetch_add_4 that protects nothing; both sums must FAIL")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"atomics: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("atomics: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = None
	disc = "atomics_control" if args.control else "atomics"
	try:
		sdk, entries = sci_project.sdk_folder(args.build)
		project = sdk / "tests" / "atomics"
		want_cases = count_cases(project / "main.c")
		base = sci_project.folder(args.keep, "janus-atomics-")
		sci_project.build(entries, project, base)
		lines = sci_project.run_disc(run, base, disc, FRAMES, until=DONE)
	except (sci_project.ProjectError, OSError, ValueError) as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	results = check(lines, args.control)
	for name, passed, detail in results:
		print(f"{'ok  ' if passed else 'FAIL'} {disc}: {name}" + ("" if passed else f": {detail}"))
	failed = {name for (name, passed, _) in results if not passed}

	if args.control:
		want = {"irq counter is the sum", "cpus counter is the sum"}
		if failed != want:
			print(f"FAIL control: failed {sorted(failed)}, want exactly {sorted(want)}")
			return 1
		print("atomics: control: both sums came out short with a plain read, add and write, and both races ran")
		return 0
	case_count = sum(1 for (name, _, _) in results if name.startswith("case "))
	if case_count != want_cases:
		print(f"FAIL: {case_count} cases printed, main.c has {want_cases}")
		return 1
	if failed:
		print(f"atomics: {len(failed)} of {len(results)} checks failed")
		return 1
	print(f"atomics: {len(results)} checks passed ({case_count} cases)")
	return 0


if __name__ == "__main__":
	sys.exit(main())
