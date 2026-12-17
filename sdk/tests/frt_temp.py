"""
Name:         frt_temp.py
Description:  The FRT's shared TEMP register (#837) on the native emulator: builds sdk/tests/frt_temp from a
              reference build of the sdk, runs its two discs with --sci-out and checks that Janus's FRT reads and
              writes give no wrong value while the watchdog's handler reads FRC, and that the control, the same byte
              accesses with no interrupt mask, gives wrong values in every case. And OCRA and OCRB behind TOCR's
              OCRS (#854): no count in the wrong register while the watchdog's handler sets OCRB and main code OCRA,
              and the control, the two functions as they were at 6365bf5c, some.
Version:      0.2.0
Created:      16-12-2026
Modified:     17-12-2026 (0.2.0: the frt_ocrs discs, #854)
Author:       Sebastian Toyos

The reference is the SH7604 hardware manual, 11.3, p. 304 (and figures 11.2 and 11.3): FRC, OCRA, OCRB and ICR are
reached as two bytes through one TEMP register, FRC and ICR on their reads and FRC, OCRA and OCRB on their writes.
The native models it (#313). The five cases are main.c's: FRC's read (lower than the one before), FRC's write, ICR's
read, OCRA's write and OCRB's write.
The frt_ocrs discs (ocrs.c): OCRA and OCRB share one address and TOCR's OCRS picks the one it reaches (11.2.7,
p. 303; 11.2, p. 297, note 2). frt_ocrs must give no pass with a count in the wrong register or a TOCR or TIER bit
lost; frt_ocrs_old, the control (old_cpu_frt.c), passes with a count in the wrong register.

    py sdk/tests/frt_temp.py [reference] [--discs DIR] [--keep FOLDER] [emulator options]
"""

import argparse
import sys
from pathlib import Path

import framecheck
import sci_project

PROJECT = "frt_temp"
# The disc under check and its control (CMakeLists.txt).
DISC = "frt_temp"
CONTROL = "frt_temp_unmasked"
# SDK discs reach their program around frame 664 with the US BIOS; the five cases of 32768 passes take a few fields.
FRAMES = 2400
# #854's disc and its control (CMakeLists.txt).
OCRS_DISC = "frt_ocrs"
OCRS_CONTROL = "frt_ocrs_old"
# The program's last line on the SCI: the runs stop at the end of the frame it went out in (#621).
LAST_LINE = "done"

# main.c's cases, by their number.
CASES = ("FRC read", "FRC write", "ICR read", "OCRA write", "OCRB write")


def check(lines, control):
	"""(what, problem or None) for each thing checked in one disc's lines."""
	capture = None
	cases = {}
	for line in lines:
		fields = line.split()
		if not fields:
			continue
		try:
			if fields[0] == "capture" and len(fields) == 2:
				capture = int(fields[1], 16)
			elif fields[0] == "case" and len(fields) == 5:
				c, wrong, ran, interrupts = [int(f, 16) for f in fields[1:]]
				cases[c] = (wrong, ran, interrupts)
		except ValueError:
			return [("output", f"not hex words: {line}")]

	disc = "control" if control else "library"
	results = [(f"{disc}: the input capture loaded ICR", None if capture == 1 else "no capture")]
	for i, name in enumerate(CASES):
		entry = cases.get(i)
		if entry is None:
			results.append((f"{disc}: {name}", "its line is missing from the program's output"))
			continue
		wrong, ran, interrupts = entry
		counts = f"{wrong} wrong of {ran}, {interrupts} interrupts"
		if interrupts == 0:
			problem = f"the handler never ran ({counts})"
		elif control:
			problem = None if wrong != 0 else f"the control saw nothing to mask ({counts})"
		else:
			problem = None if wrong == 0 else counts
		results.append((f"{disc}: {name}: {counts}", problem))
	return results


def check_ocrs(lines, control):
	"""(what, problem or None) for each thing checked in one of the frt_ocrs discs' lines."""
	entry = None
	for line in lines:
		fields = line.split()
		if fields and fields[0] == "ocrs" and len(fields) == 5:
			try:
				entry = [int(f, 16) for f in fields[1:]]
			except ValueError:
				return [("output", f"not hex words: {line}")]
	disc = "control" if control else "library"
	if entry is None:
		return [(f"{disc}: OCRS", "its line is missing from the program's output")]
	wrong, lost, ran, interrupts = entry
	counts = f"{wrong} passes with a count in the wrong register, {lost} with a bit lost, of {ran}, {interrupts} interrupts"
	if interrupts == 0:
		problem = f"the handler never ran ({counts})"
	elif control:
		problem = None if wrong != 0 else f"the control saw nothing to mask ({counts})"
	else:
		problem = None if (wrong == 0 and lost == 0) else counts
	return [(f"{disc}: OCRS: {counts}", problem)]


def main():
	parser = argparse.ArgumentParser(
		description="The FRT's shared TEMP register (#837) on the native emulator.")
	parser.add_argument("reference", nargs="?", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--discs", metavar="DIR", help="take the discs from DIR and build nothing")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	if not args.reference and not args.discs:
		parser.print_usage(sys.stderr)
		print("frt_temp.py: error: one of reference or --discs is required", file=sys.stderr)
		return 2

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"frt_temp.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("frt_temp.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-frt_temp-")
	try:
		if args.discs:
			disc_base = Path(args.discs).resolve().parent
			if Path(args.discs).resolve() != disc_base / "build":
				print("frt_temp.py: --discs is the build folder of a kept run (<keep>/build)", file=sys.stderr)
				return 2
		else:
			disc_base = base
			_sdk, entries = sci_project.sdk_folder(args.reference)
			sci_project.build(entries, Path(__file__).resolve().parent / PROJECT, base)

		failed = 0
		discs = ((DISC, False, check), (CONTROL, True, check), (OCRS_DISC, False, check_ocrs),
			(OCRS_CONTROL, True, check_ocrs))
		for disc, control, checker in discs:
			lines = sci_project.run_disc(run, disc_base, disc, FRAMES, until=LAST_LINE)
			if LAST_LINE not in lines:
				print(f"FAIL {disc} did not reach its end\n" + "\n".join(lines[-10:]))
				return 1
			for what, problem in checker(lines, control):
				if problem:
					failed += 1
					print(f"FAIL {what}: {problem}")
				else:
					print(f"ok   {what}")
		if failed:
			print(f"FAIL {failed} checks")
			return 1
		print("ok")
		return 0
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)


if __name__ == "__main__":
	sys.exit(main())
