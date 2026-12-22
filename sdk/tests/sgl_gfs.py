#!/usr/bin/env python3
"""
Name:         sgl_gfs.py
Description:  GFS_Init, GFS_NameToId, GFS_Load, GFS_Open, GFS_Close and GFS_GetFileSize on libsgl give what
              spec/sgl/records/gfs.txt and gfs2.txt say, on a disc of the same files (#932)
Version:      0.1.0
Created:      21-12-2026
Modified:     21-12-2026
Author:       Sebastian Toyos

    py sdk/tests/sgl_gfs.py <build> [--keep FOLDER] [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH]
        [--bios-dir DIR]

<build> is the sdk's build tree: its toolchain and host tools build sdk/tests/sgl_gfs, a project outside sdk/, in a
temporary folder (or --keep's). The records are the reference, printed by Sega's GFS on the native: program 1 makes
gfs.txt's calls of these six functions and program 2 gfs2.txt's, each prints the records' own lines, and every one must
be equal. Lines of functions libsgl doesn't have yet (GFS_LoadDir, GFS_Fread and the rest) are left out by name below.

Six more discs are the controls: program 1 without one of the functions each, whose lines must differ.
"""

import argparse
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import framecheck
import sci_project

RECORDS = Path(__file__).resolve().parents[2] / "spec" / "sgl" / "records"

# gfs.txt's files: the name, the number n of its formula and the size. gfs2.txt's disc has the second table's too.
FILES = (("A5000.BIN", 1, 5000), ("B4096.BIN", 2, 4096), ("C0.BIN", 3, 0), ("D1.BIN", 4, 1), ("E204810.BIN", 5, 204810),
	("F2049.BIN", 6, 2049), ("DIR1/SUB1.BIN", 7, 3000), ("DIR1/SUB2.BIN", 8, 2048), ("DIR1/DEEP/X.BIN", 9, 100),
	("DIR2/Y.BIN", 10, 6144))
MORE = (("more/ABCDEFGH.BIN", 11, 300),) + tuple((f"more/DIRBIG/F{i:03}.BIN", 20 + i, 10 + i) for i in range(90))

CONTROLS = ("GFS_Init", "GFS_NameToId", "GFS_Load", "GFS_Open", "GFS_Close", "GFS_GetFileSize")
# E204810.BIN takes the 2x drive under a second, and every program ends well before this.
FRAMES = 2400
DISCS_AT_ONCE = 8


def write_files(folder):
	for name, n, size in FILES + MORE:
		path = folder / name
		path.parent.mkdir(parents=True, exist_ok=True)
		path.write_bytes(bytes((7 * i + 13 * (i >> 8) + n) & 0xFF for i in range(size)))


def sections(name):
	"""{title: its lines} of a record; what comes before its first title is under ""."""
	found = {"": []}
	title = ""
	for line in (RECORDS / name).read_text(encoding="utf-8").splitlines():
		if line.startswith("#"):
			continue
		if line.startswith("[") and line.endswith("]"):
			title = line[1:-1]
			found[title] = []
		else:
			found[title].append(line)
	return found


def between(lines, first, last):
	"""The lines from the one that starts with first to the one that starts with last, both in."""
	start = next(i for i, line in enumerate(lines) if line.startswith(first))
	end = next(i for i, line in enumerate(lines) if i >= start and line.startswith(last))
	return lines[start:end + 1]


def expected():
	"""{program: the records' lines it must print}."""
	one, two = sections("gfs.txt"), sections("gfs2.txt")
	# 0.BIN is the record's own program, which has another name on this disc.
	listing = [line for line in one[""] if not line.startswith((" ", "root", 'GFS_NameToId("0.BIN")'))]
	opened = [line for line in one["open"] if not line.startswith(("  GFS_GetFileInfo", "  tell", "  eof"))]
	ids = one["ids"]
	by_number = [line for line in ids if line.startswith("GFS_NameToId")] + between(ids, "GFS_Load(3)", "  right")
	again = between(ids, "GFS_Init again", "GFS_Init with ndir 3")
	again.append(ids[ids.index(again[-1]) + 1])
	errors = [line for line in one["errors of GFS_Init"] if line.startswith("GFS_Init")]
	init = [line for line in two[""] if line.startswith("GFS_Init")]
	sizes = [line for line in two["NULL pointers"] if line.startswith("GFS_GetFileSize")]
	return {
		1: listing + one["load"] + opened + by_number + again + errors,
		2: init + two["names"] + two["close twice"] + two["load"] + sizes,
	}


def main():
	parser = argparse.ArgumentParser(description="libsgl's GFS functions against spec/'s records (#932).")
	parser.add_argument("build", help="the sdk's build tree")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run there and leave it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_gfs: {e}")
		return 2

	discs = {"sgl_gfs_1": (1, "none"), "sgl_gfs_2": (2, "none")}
	discs.update({f"sgl_gfs_no_{name[4:].lower()}": (1, name) for name in CONTROLS})
	want = expected()
	base = None
	try:
		_sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-sgl-gfs-")
		write_files(base / "files")
		listed = ";".join(f"{disc}={program}={control}" for disc, (program, control) in discs.items())
		sci_project.build(entries, Path(__file__).resolve().parent / "sgl_gfs", base,
			[f"-DSGL_GFS_DISCS={listed}", f"-DSGL_GFS_FILES={(base / 'files').as_posix()}"])
		with ThreadPoolExecutor(max_workers=DISCS_AT_ONCE) as pool:
			printed = dict(zip(discs, pool.map(
				lambda disc: sci_project.run_disc(run, base, disc, FRAMES, until="end"), discs)))
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	failed = 0
	for disc, (program, control) in discs.items():
		lines = printed[disc]
		got = lines[lines.index("start") + 1:] if "start" in lines else []
		ended = "end" in got
		if ended:
			got = got[:got.index("end")]
		wrong = [(w, g) for w, g in zip(want[program], got) if w != g]
		equal = ended and len(got) == len(want[program]) and not wrong
		if control == "none":
			failed += not equal
			print(f"{'ok  ' if equal else 'FAIL'} {disc}: {len(want[program]) - len(wrong)} of {len(want[program])} lines")
			if not equal:
				print(f"     {len(got)} lines printed, {'' if ended else 'no '}end")
				for w, g in wrong[:12]:
					print(f"     the record: {w}\n     libsgl:     {g}")
		else:
			failed += equal
			print(f"{'FAIL' if equal else 'ok  '} {disc}: without {control} "
				f"{'the lines are the same' if equal else f'{len(wrong)} lines differ' + ('' if ended else ', no end')}")
	print("PASS" if failed == 0 else f"FAIL {failed} of {len(discs)}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
