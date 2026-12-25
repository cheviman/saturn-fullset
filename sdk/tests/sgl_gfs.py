#!/usr/bin/env python3
"""
Name:         sgl_gfs.py
Description:  The GFS functions on libsgl give what spec/sgl/records/gfs.txt, gfs2.txt and gfs3.txt say, on a disc of
              the same files (#932, #933, #948)
Version:      0.3.0
Created:      21-12-2026
Modified:     25-12-2026 (0.3.0: gfs3.txt, how many files can be open and the drive's door, #948),
              24-12-2026 (0.2.0: the folders, GFS_Fread, GFS_Seek and what they need: the records whole, #933)
Author:       Sebastian Toyos

    py sdk/tests/sgl_gfs.py <build> [--keep FOLDER] [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH]
        [--bios-dir DIR]

<build> is the sdk's build tree: its toolchain and host tools build sdk/tests/sgl_gfs, a project outside sdk/, in a
temporary folder (or --keep's). The records are the reference, printed by Sega's GFS on the native: program 1 makes
gfs.txt's calls and program 2 gfs2.txt's, each prints the records' own lines, and every one must be equal. Three things
aren't the records': the part "a read going on", whose GFS_Nw functions aren't in spec/sgl/interface.json; the entries of
the record's own program, 0.BIN, and of its empty CPY.TXT, other files here; and the frame addresses, the discs being
two: what a file's address is worth is told by its bytes, which are read from it.

gfs3.txt's are program 3 (GFS_Init's number of files) and 4 to 6 (the drive's door open, a disc each: nothing shuts it).
Its last part isn't here: a read past the end of the disc, from which SGL's GFS_Load didn't return.

The other discs are the controls: program 1 without one of the functions each, and 3 to 6 without one, whose lines must
differ.
"""

import argparse
import re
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

CONTROLS = ("GFS_Init", "GFS_NameToId", "GFS_Load", "GFS_Open", "GFS_Close", "GFS_GetFileSize", "GFS_GetFileInfo",
	"GFS_ByteToSct", "GFS_Fread", "GFS_Seek", "GFS_Tell", "GFS_IsEof", "GFS_LoadDir", "GFS_SetDir", "GFS_GetDirInfo")
CONTROLS_3 = ((3, "GFS_Load"), (4, "GFS_Load"), (5, "GFS_Tell"), (6, "GFS_NameToId"))
# gfs3.txt's parts, by the start of their titles, and the programs that make their calls.
PARTS_3 = (("GFS_Init with 1 to 25", 3), ("GFS_Init(4), one call", 3), ("the tray open: GFS_Load", 4),
	("the tray open: a file", 5), ("the tray open: GFS_Init", 6))
# E204810.BIN takes the 2x drive under a second, and every program ends well before this.
FRAMES = 2400
DISCS_AT_ONCE = 2
# What isn't the record's file here: the program, at the root's place 2 (the one line of a table by number that shows it
# has no name), and CPY.TXT, empty on the record's disc.
OTHER_ENTRIES = ("0.BIN", "A.BIN", "CPY.TXT")
PROGRAM_BY_NUMBER = re.compile(r"  \[2\] 0 .* name $")
# A line's frame address, and the first sector in a folder's own record (its third byte, ECMA-119 9.1.3).
PLACES = ((re.compile(r" fad \d+ "), " fad "), (re.compile(r"^(  first bytes \d+ \d+) \d+ "), r"\1 "))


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


def compared(lines):
	"""The lines without what this disc has of its own: two files' entries and where on the disc everything is."""
	kept = []
	for line in lines:
		if line.startswith("  [") and (line.rpartition(" name ")[2] in OTHER_ENTRIES or
				PROGRAM_BY_NUMBER.match(line)):
			continue
		for pattern, blank in PLACES:
			line = pattern.sub(blank, line)
		kept.append(line)
	return kept


def expected():
	"""{program: the records' lines it must print}."""
	one, two = sections("gfs.txt"), sections("gfs2.txt")
	del two["a read going on"]
	lines = {1: [line for part in one.values() for line in part if not line.startswith('GFS_NameToId("0.BIN")')],
		2: [line for part in two.values() for line in part]}
	start, end = lines[2].index("start"), lines[2].index("end")
	lines[2] = lines[2][start + 1:end]
	lines = {program: compared(kept) for program, kept in lines.items()}
	program = None
	for line in (RECORDS / "gfs3.txt").read_text(encoding="utf-8").splitlines():
		if line.startswith("## "):
			program = next((p for title, p in PARTS_3 if line[3:].startswith(title)), None)
		elif program is not None:
			lines.setdefault(program, []).append(line)
	return lines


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

	discs = {f"sgl_gfs_{program}": (program, "none") for program in range(1, 7)}
	discs.update({f"sgl_gfs_no_{name[4:].lower()}": (1, name) for name in CONTROLS})
	discs.update({f"sgl_gfs_{program}_no_{name[4:].lower()}": (program, name) for program, name in CONTROLS_3})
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
		got = compared(got)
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
