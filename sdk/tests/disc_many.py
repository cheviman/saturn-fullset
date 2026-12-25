#!/usr/bin/env python3
"""
Name:         disc_many.py
Description:  A disc of 400 files in a folder whose path has 120 characters or more (#1053): saturn_add_disc builds it and
              its kit, and each of the files is in both, byte for byte. Copied in one command they go over the 32,767
              characters Windows gives a command line, and the build stops.
              The control is the change itself: with saturn.cmake as it was, the disc doesn't build on Windows.
Version:      0.1.0
Created:      25-12-2026
Modified:     25-12-2026
Author:       Sebastian Toyos

    py sdk/tests/disc_many.py --janus PREFIX [--toolchain DIR] [--cmake PATH] [--generator NAME] [--work DIR]
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog

HERE = Path(__file__).resolve().parent
FILES = 400
PATH = 120			# characters of the folder's path at the least: 400 of these are 48,000


def main():
	parser = argparse.ArgumentParser(description="Test a disc of many files (#1053)")
	parser.add_argument("--janus", required=True, help="Installed Janus folder")
	parser.add_argument("--toolchain", help="Toolchain folder (-DSATURN_TOOLCHAIN)")
	parser.add_argument("--cmake", default=os.environ.get("CMAKE", "cmake"))
	parser.add_argument("--generator", default="Ninja")
	parser.add_argument("--work", help="Work folder (kept)")
	args = parser.parse_args()

	janus = Path(args.janus).resolve() / "share" / "janus" / "cmake"
	work = Path(args.work).resolve() if args.work else Path(tempfile.mkdtemp(prefix="disc_many_"))
	data = work / "data"
	data = data.parent / ("data" + "_" * max(0, PATH - len(str(data))))
	data.mkdir(parents=True, exist_ok=True)
	files = {f"F{i:03}.BIN": f"file {i}\n".encode() * (i + 1) for i in range(FILES)}
	for name, content in files.items():
		(data / name).write_bytes(content)

	build = work / "build"
	steps = [[args.cmake, "-S", (HERE / "disc_many").as_posix(), "-B", build.as_posix(), "-G", args.generator, "--toolchain",
		(janus / "sh2eb-elf.cmake").as_posix(), f"-DJanus_DIR={janus.as_posix()}", f"-DDISC_MANY_DATA={data.as_posix()}",
		"-DCMAKE_BUILD_TYPE=Release"] + ([f"-DSATURN_TOOLCHAIN={args.toolchain}"] if args.toolchain else []),
		[args.cmake, "--build", build.as_posix(), "--target", "disc_many_disc", "disc_many_kit"]]
	failed = 0
	for step in steps:
		r = subprocess.run(step, capture_output=True, text=True, errors="replace")
		if r.returncode:
			print("FAIL the disc and its kit build\n" + buildlog.command_failure(step, r)[-2000:])
			failed = 1
			break
	if not failed:
		for what, folder, missing in (("the disc", build / "disc_many.cd", set()), ("the kit", build / "disc_many.kit" / "cd", {"F000.BIN"})):
			bad = [n for n, c in files.items() if n not in missing
				and not ((folder / n).is_file() and (folder / n).read_bytes() == c)]
			bad += [n for n in missing if (folder / n).exists()]
			failed += bool(bad)
			print(f"{'FAIL' if bad else 'ok  '} {what}: {FILES - len(missing)} files, {len(bad)} wrong {bad[:5]}")
		image = (build / "disc_many.iso").read_bytes()
		lost = [n for n in files if n.encode() + b";1" not in image]
		failed += bool(lost)
		print(f"{'FAIL' if lost else 'ok  '} the image: {FILES} files, {len(lost)} not in it {lost[:5]}")
	if not args.work:
		shutil.rmtree(work, ignore_errors=True)
	print("FAIL" if failed else "ok")
	return bool(failed)


if __name__ == "__main__":
	sys.exit(main())
