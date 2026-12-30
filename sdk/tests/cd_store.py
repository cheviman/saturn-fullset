"""
Name:         cd_store.py
Description:  A store of a file's chunks read while the program runs (cd-block/store.h, #1222), on the native emulator:
              writes CHUNKS.BIN, builds sdk/tests/cd_store from a reference build of the sdk, runs its discs with
              --sci-out and checks that with the places in low work RAM (no cartridge), in a 4 MB RAM cartridge and in
              both every case is good and the pictures of 30 a second are few late, and that the two controls, the store
              that drops the newest and the one that gives a place still being read, fail.
Version:      0.1.0
Created:      29-12-2026
Modified:     29-12-2026
Author:       Sebastian Toyos

    py sdk/tests/cd_store.py reference [--keep FOLDER] [emulator options]
"""

import argparse
import struct
import sys
from pathlib import Path

import framecheck
import sci_project

PROJECT = "cd_store"
# cd_store's chunks: CHUNKS of CHUNK bytes, each longword its chunk and its place in it (main.c).
CHUNKS = 128
CHUNK = 0x2000
# SDK discs reach their program around frame 855 with the US BIOS; the cases take about 3,000 fields after that.
FRAMES = 9000
# The program's last line on the SCI: the runs stop at the end of the frame it went out in (#621).
LAST_LINE = "done"
CASES = ("set", "walk", "ahead", "wait", "files", "refused", "rest")
DISCS = (("cd_store_low", "none"), ("cd_store_cart", "ram-4m"), ("cd_store_both", "ram-4m"))
CONTROLS = (("cd_store_newest", "none"), ("cd_store_coming", "none"))
# Of the walk's 600 pictures of 30 a second, how many may take more than their two fields.
LATE_MOST = 6


def chunks_make(folder):
	folder.mkdir(parents=True, exist_ok=True)
	longs = CHUNK // 4
	data = b"".join(struct.pack(f">{longs}I", *((c << 16) | i for i in range(longs))) for c in range(CHUNKS))
	(folder / "CHUNKS.BIN").write_bytes(data)


def read_lines(lines):
	"""({case: (good, bad)}, (late, pictures) or None)."""
	cases, late = {}, None
	for fields in (line.split() for line in lines):
		if len(fields) == 4 and fields[0] == "case":
			cases[fields[1]] = (int(fields[2]), int(fields[3]))
		elif len(fields) == 3 and fields[0] == "late":
			late = (int(fields[1]), int(fields[2]))
	return cases, late


def check(disc, lines):
	"""(what, problem or None) for each thing checked in a disc's lines."""
	cases, late = read_lines(lines)
	results = []
	for name in CASES:
		if name not in cases:
			results.append((f"{disc} {name}", "its line is missing"))
			continue
		good, bad = cases[name]
		results.append((f"{disc} {name}: {good} good, {bad} bad", None if good and not bad else "bad checks"))
	if late is None:
		results.append((f"{disc} late pictures", "its line is missing"))
	else:
		results.append((f"{disc} {late[0]} of {late[1]} pictures late", None if late[0] <= LATE_MOST else "too many"))
	if LAST_LINE not in lines:
		results.append((disc, "it did not reach its end"))
	return results


def check_control(disc, lines):
	"""A control must be seen: a case with bad checks."""
	cases, _ = read_lines(lines)
	bad = {name: count for name, (_, count) in cases.items() if count}
	return [(f"{disc}: bad checks {bad}", None if bad else "the control saw nothing")]


def main():
	parser = argparse.ArgumentParser(description="A store of a file's chunks (#1222).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"cd_store.py: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("cd_store.py: --sci-out is the native emulator's (chevoz_headless, #149)", file=sys.stderr)
		return 2

	base = sci_project.folder(args.keep, "janus-cd_store-")
	try:
		_sdk, entries = sci_project.sdk_folder(args.reference)
		chunks_make(base / "files")
		sci_project.build(entries, Path(__file__).resolve().parent / PROJECT, base,
			(f"-DCDST_FILES={(base / 'files').as_posix()}",))

		results = []
		for disc, cart in DISCS + CONTROLS:
			control = (disc, cart) in CONTROLS
			lines = sci_project.run_disc(run, base, disc, FRAMES, extra=("--cart", cart), until=LAST_LINE)
			print(f"info {disc}: " + " | ".join(line for line in lines if line))
			results += check_control(disc, lines) if control else check(disc, lines)

		failed = 0
		for what, problem in results:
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
