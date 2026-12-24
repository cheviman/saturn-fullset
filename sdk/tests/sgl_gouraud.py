#!/usr/bin/env python3
"""
Name:         sgl_gouraud.py
Description:  slPutPolygonX's Gouraud shading on libsgl gives what spec/sgl/records/gouraud.txt says, and slDec2Hex what
              spec/sgl/print.md does (#933)
Version:      0.1.0
Created:      24-12-2026
Modified:     24-12-2026
Author:       Sebastian Toyos

    py sdk/tests/sgl_gouraud.py <build> [--keep FOLDER] [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH]
        [--bios-dir DIR]

<build> is the sdk's build tree: its toolchain and host tools build sdk/tests/sgl_gouraud, a project outside sdk/, in a
temporary folder (or --keep's). This script writes the record's drawings in a header, the disc draws them on the native
and prints the colors each one left in the program's table, or in VDP1 VRAM after slGouraudTblCopy, and every line must
be the record's: 240 "vertex" lines, 8 "color" and 12 "shot" ones, and print.md's slDec2Hex values.

The record's "shot" lines are described in words ("turned 30 about Y"): SHOTS below are those drawings, in order.

The other discs are the controls: the same program without one of the functions each, whose lines must differ.
"""

import argparse
import math
import re
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import framecheck
import sci_project

SPEC = Path(__file__).resolve().parents[2] / "spec" / "sgl"

CONTROLS = ("slInitGouraud", "slSetGouraudTbl", "slSetGouraudColor", "slGouraudTblCopy", "slPutPolygonX", "slDec2Hex")
# The program starts at about frame 855 and draws 261 frames.
FRAMES = 1800
DISCS_AT_ONCE = 4

ONE = 0x10000
E000, E001, E002 = 0xE000, 0xE001, 0xE002
AWAY = (0, 0, -ONE)


def fixed(v):
	return int(math.floor(v * ONE + 0.5))


C30, S30 = fixed(math.cos(math.radians(30))), fixed(math.sin(math.radians(30)))
UNIT = (ONE, 0, 0, 0, ONE, 0, 0, 0, ONE)
# slRotX's, slRotY's and slRotZ's matrices, as SGL lays them out (math.md; the record's vertex lines have them too).
ABOUT = {"X": (ONE, 0, 0, 0, C30, S30, 0, -S30, C30), "Y": (C30, 0, -S30, 0, ONE, 0, S30, 0, C30),
	"Z": (C30, S30, 0, -S30, C30, 0, 0, 0, ONE)}
# (the record's words, the matrix, the light, the second quad's gstb, which quads have UseGouraud)
SHOTS = (
	("no turn", UNIT, AWAY, E001, (1, 1)),
	("turned 30 about Y", ABOUT["Y"], AWAY, E001, (1, 1)),
	("turned 30 about X", ABOUT["X"], AWAY, E001, (1, 1)),
	("turned 30 about Z", ABOUT["Z"], AWAY, E001, (1, 1)),
	("light 0 0 -2", UNIT, (0, 0, -2 * ONE), E001, (1, 1)),
	("light 0 0 2", UNIT, (0, 0, 2 * ONE), E001, (1, 1)),
	("light -0.7071 0.0625 -0.7071", UNIT, (fixed(-0.7071), fixed(0.0625), fixed(-0.7071)), E001, (1, 1)),
	("light 0 0 0", UNIT, (0, 0, 0), E001, (1, 1)),
	("both polygons with gstb E000", UNIT, AWAY, E000, (1, 1)),
	("the second one with gstb E002", UNIT, AWAY, E002, (1, 1)),
	("the second one without UseGouraud", UNIT, AWAY, E001, (1, 0)),
	("neither with UseGouraud", UNIT, AWAY, E001, (0, 0)),
)
# Eight normals, 12 degrees apart from -z towards +x. The record doesn't give their words: z is rounded down here, as only
# that gives its 8007 at 60 degrees, whose cosine as a double is the bit over 0.5 that puts it under level 8.
SHOT_NORMALS = [c for k in range(8) for c in (fixed(math.sin(math.radians(12 * k))), 0,
	math.floor(-math.cos(math.radians(12 * k)) * ONE))]


def signed(word):
	v = int(word, 16)
	return v - (1 << 32) if v & 0x80000000 else v


def record():
	"""(the vertex drawings, slSetGouraudColor's arguments, the lines the disc must print)."""
	vertex, colors, want = [], [], []
	for line in (SPEC / "records" / "gouraud.txt").read_text(encoding="utf-8").splitlines():
		kind = line.split(" ", 1)[0]
		if kind == "vertex":
			left, words = line[len("vertex "):].split(" -> ")
			vertex.append([[signed(w) for w in part.split()] for part in left.split("|")])
			want.append(f"vertex -> {words.strip()}")
		elif kind == "color":
			argument = line.split()[1]
			if argument != "none":
				colors.append(int(argument, 16))
			want.append(line.strip())
		elif kind == "shot":
			want.append(line.strip())
	named = [line[len("shot "):].split(" -> ")[0] for line in want if line.startswith("shot ")]
	if named != [shot[0] for shot in SHOTS]:
		raise ValueError(f"gouraud.txt's shot lines aren't SHOTS': {named}")
	return vertex, colors, want


def digits():
	"""print.md's slDec2Hex values: {argument: what it returned}."""
	text = (SPEC / "print.md").read_text(encoding="utf-8")
	found = re.findall(r"`slDec2Hex\((0x[0-9A-Fa-f]+|\d+)\)`: printed ret1=([0-9A-F]{8})", text)
	first = re.search(r"the calls: `slDec2Hex\((\d+)\)`; `slDec2Hex\((\d+)\)`; `slDec2Hex\((\d+)\)`", text)
	returned = re.findall(r"returned \(ret\d\): ([0-9A-F]{8})", text)[:3]
	return {int(a, 0): r for a, r in [*zip(first.groups(), returned), *found]}


def cases_write(path, vertex, colors, values):
	def row(numbers):
		return "{ " + ", ".join(str(n) for n in numbers) + " }"

	lines = ["/* Written by sdk/tests/sgl_gouraud.py from spec/sgl/records/gouraud.txt and spec/sgl/print.md. */",
		"static const struct { FIXED matrix[9]; FIXED light[3]; FIXED normals[12]; } _vertex[] = {",
		*("\t{ " + ", ".join(row(part) for part in case) + " }," for case in vertex), "};",
		"static const uint16_t _color[] = " + row(colors) + ";",
		"static const struct { const char *name; FIXED matrix[9]; FIXED light[3]; uint16_t second; bool shaded[2]; } _shot[] = {",
		*(f'\t{{ "{name}", {row(matrix)}, {row(light)}, {second}, {row(shaded)} }},'
			for name, matrix, light, second, shaded in SHOTS), "};",
		"static const FIXED _shot_normals[] = " + row(SHOT_NORMALS) + ";",
		"static const uint32_t _digits[] = { " + ", ".join(f"{v:#x}U" for v in values) + " };", ""]
	path.write_text("\n".join(lines), encoding="utf-8", newline="\n")


def main():
	parser = argparse.ArgumentParser(description="slPutPolygonX's Gouraud shading on libsgl against spec/'s record (#933).")
	parser.add_argument("build", help="the sdk's build tree")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run there and leave it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_gouraud: {e}")
		return 2

	vertex, colors, want = record()
	values = digits()
	want += [f"slDec2Hex {v:08X} -> {r}" for v, r in values.items()]
	discs = {"sgl_gouraud": "none"}
	discs.update({f"sgl_gouraud_no_{name[2:].lower()}": name for name in CONTROLS})
	base = None
	try:
		_sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-sgl-gouraud-")
		cases_write(base / "gouraud_cases.h", vertex, colors, values)
		listed = ";".join(f"{disc}={control}" for disc, control in discs.items())
		sci_project.build(entries, Path(__file__).resolve().parent / "sgl_gouraud", base,
			[f"-DSGL_GOURAUD_DISCS={listed}", f"-DSGL_GOURAUD_CASES={base.as_posix()}"])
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
	for disc, control in discs.items():
		lines = printed[disc]
		got = lines[lines.index("start") + 1:] if "start" in lines else []
		ended = "end" in got
		if ended:
			got = got[:got.index("end")]
		wrong = [(w, g) for w, g in zip(want, got) if w != g]
		equal = ended and len(got) == len(want) and not wrong
		if control == "none":
			failed += not equal
			print(f"{'ok  ' if equal else 'FAIL'} {disc}: {min(len(got), len(want)) - len(wrong)} of {len(want)} lines")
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
