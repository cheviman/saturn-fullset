"""
Name:         sgl_rotation_copy.py
Description:  When libsgl copies the rotation parameter tables to VDP2 VRAM (#1041), on the native emulator: builds
              sdk/tests/sgl_rotation_copy from a reference build of the sdk with the BGON and RAMCTL of each line of
              spec/sgl/records/rotation_copy.txt, runs it and compares every line it prints with the record's.
Version:      0.1.0
Created:      25-12-2026
Modified:     25-12-2026
Author:       Sebastian Toyos

    py sdk/tests/sgl_rotation_copy.py reference [--keep FOLDER] [emulator options]

The lines are read from spec/ at run time, never copied here (docs/cleanroom.md). The control, a disc that copies the
tables at every V-blank-in as libsgl did, must miss the record's lines with no copy and no other. The exit code is 0
when both come out so.
"""

import argparse
import re
import sys
from pathlib import Path

import framecheck
import sci_project

ROOT = Path(__file__).resolve().parents[2]
RECORD = ROOT / "spec" / "sgl" / "records" / "rotation_copy.txt"
PROJECT = "sgl_rotation_copy"
DISC = "sgl_rotation_copy"
CONTROL = "sgl_rotation_copy_each"
LAST_LINE = "done"
# The program starts near frame 860 with the US BIOS; each line lasts four frames.
FRAMES = 1400


def main():
	parser = argparse.ArgumentParser(description="When libsgl copies the rotation parameter tables (#1041).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_rotation_copy.py: {e}")
		return 2
	print(f"emulator: {run}")

	want = [line for line in RECORD.read_text(encoding="utf-8").splitlines() if line and not line.startswith("#")]
	read = [re.fullmatch(r"BGON ([0-9A-F]{4}) RAMCTL ([0-9A-F]{4}): A (\d+) B (\d+)", line) for line in want]
	if not want or not all(read):
		print(f"FAIL {RECORD.name}: a line can't be read, or there is none")
		return 1
	idle = [k for k, m in enumerate(read) if m.group(3) == m.group(4) == "0"]

	base = sci_project.folder(args.keep, "janus-sgl_rotation_copy-")
	try:
		rows = "\n".join(f"\t{{ 0x{m.group(1)}, 0x{m.group(2)} }}," for m in read)
		(base / "rotation_copy_lines.h").write_bytes(("/* Written by sgl_rotation_copy.py. */\n"
			f"static const struct {{ uint16_t bgon, ramctl; }} lines[] = {{\n{rows}\n}};\n").encode())
		_sdk, entries = sci_project.sdk_folder(args.reference)
		sci_project.build(entries, Path(__file__).resolve().parent / PROJECT, base, [f"-DLINES_DIR={base.as_posix()}"])
		bad = 0
		for disc, missed in ((DISC, []), (CONTROL, idle)):
			got = sci_project.run_disc(run, base, disc, FRAMES, until=LAST_LINE)
			got = got[:got.index(LAST_LINE)] if LAST_LINE in got else got
			wrong = [k for k in range(len(want)) if k >= len(got) or got[k] != want[k]]
			ok = len(got) == len(want) and wrong == missed
			if disc == DISC:
				print(f"{'ok  ' if ok else 'FAIL'} {disc}: {len(want) - len(wrong)} of the record's {len(want)} lines")
			else:
				print(f"{'ok  ' if ok else 'FAIL'} control {disc}: it misses {len(wrong)} lines, the {len(missed)} in "
					"which SGL copies nothing" + ("" if ok else ": not those"))
			if not ok:
				bad += 1
				print("\n".join(f"     {want[k]} | {got[k] if k < len(got) else '(nothing)'}" for k in wrong[:10]))
		print("ok" if not bad else f"FAIL {bad}")
		return 1 if bad else 0
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)


if __name__ == "__main__":
	sys.exit(main())
