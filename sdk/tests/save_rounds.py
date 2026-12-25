"""
Name:         save_rounds.py
Description:  save_end on the native emulator (#1027): builds sdk/tests/save_rounds from a reference build of the sdk
              and runs its disc on a formatted backup memory. The program saves in three rounds, the BIOS's library in
              another memory in each, overwritten between them, and prints a line for each case; save_image.py, which
              reads the image with none of our code nor the BIOS's, must find the last round's data in it. The
              control is the same program without save_end, which must fail from the second round on.
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

    py sdk/tests/save_rounds.py <repository's build of the sdk> [--keep FOLDER] [emulator options]
"""

import argparse
import re
import sys
from pathlib import Path

import framecheck
import save_image
import sci_project

PROJECT = "save_rounds"
CONTROL = "save_rounds_no_end"
# SDK discs reach their program near frame 855 with the US BIOS; the rounds take a few dozen frames more.
FRAMES = 1300
LAST_LINE = "done"
ROUNDS = 3
# main.c's cases, by round.
EACH = ("the library is in this memory", "the device is there", "written", "every call refused after the end",
	"no date after the end")
LATER = ("the round before's file",)
FILE = "ROUNDS"
LINE = re.compile(r"(ok|FAIL) (\d+) (.+)$")
DATA_WORDS = 32


def expected():
	return [(r, case) for r in range(ROUNDS) for case in EACH + (LATER if r else ())]


def results(lines):
	"""main.c's lines as {(round, case): passed}. What the BIOS's init sends over the SCI comes before a round's first."""
	return {(int(m[2]), m[3]): m[1] == "ok" for m in map(LINE.search, lines) if m}


def last_data():
	"""main.c's _data_make of the last round."""
	return b"".join((((ROUNDS - 1) << 24) | (i * 0x010203)).to_bytes(4, "big") for i in range(DATA_WORDS))


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("reference", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"save_rounds.py: {e}")
		return 2
	if run.kind != "native":
		print("save_rounds.py: --backup and --sci-out are the native emulator's", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-save_rounds-")
	problems = []
	try:
		_sdk, entries = sci_project.sdk_folder(args.reference)
		sci_project.build(entries, Path(__file__).resolve().parent / PROJECT, base)

		image = Path(base) / "backup.bin"
		image.unlink(missing_ok=True)
		lines = sci_project.run_disc(run, base, PROJECT, FRAMES, extra=("--backup", str(image)), until=LAST_LINE)
		got = results(lines)
		problems += [f"round {r}, {case}: {'failed' if (r, case) in got else 'no line'}"
			for r, case in expected() if not got.get((r, case))]
		if LAST_LINE not in lines:
			problems.append("the program did not reach its end")
		files = {f["name"]: f for f in save_image.read_image(image.read_bytes(), save_image.INTERNAL_BLOCK)["files"]}
		if files.get(FILE, {}).get("data") != last_data():
			problems.append("the image doesn't hold the last round's data")

		# The control: with no save_end the second round's save_init leaves the library where the first put it.
		image = Path(base) / "control.bin"
		image.unlink(missing_ok=True)
		control = results(sci_project.run_disc(run, base, CONTROL, FRAMES, extra=("--backup", str(image)),
			until=LAST_LINE))
		if not control.get((0, "written")):
			problems.append("the control's first round didn't save")
		if control.get((1, EACH[0]), False) or control.get((1, "written"), False):
			problems.append("the control's second round passed without save_end")
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)

	for problem in problems:
		print(f"FAIL {problem}")
	if not problems:
		print(f"ok: {len(expected())} cases, the image, and the control fails from its second round on")
	return 1 if problems else 0


if __name__ == "__main__":
	sys.exit(main())
