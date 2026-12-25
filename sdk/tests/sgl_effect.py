#!/usr/bin/env python3
"""
Name:         sgl_effect.py
Description:  A DSP effect of the program's own through SND_MoveData and SND_ChgEfct on libsgl gives what
              spec/sgl/records/snd_data.txt says, and is heard (#1019)
Version:      0.1.0
Created:      25-12-2026
Modified:     25-12-2026
Author:       Sebastian Toyos

    py sdk/tests/sgl_effect.py <build> [--keep FOLDER] [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH]
        [--bios-dir DIR]

<build> is the sdk's build tree: its toolchain and host tools build sdk/tests/sgl_effect, a project outside sdk/, in a
temporary folder (or --keep's).

The record was measured with Sega's SND and driver on the native, with an area map and effects of our own. Its cases are
made here again, all of them: the ten moves; the headers whole; each byte of the header at 01 and at FF; and the bytes 20H
and 21H by the size of the ring's area. Of each, whether COEF, MADRS and MPRO are the effect's after SND_ChgEfct must be the
record's. SGL's are there 8 to 13 frames later and libsgl's when the call returns, so the frames aren't compared.

Of the moves, what libsgl states as exceptions (snd.c) differs and is checked as it says it: an effect is copied, up to its
540H bytes, somewhere in Janus's sound RAM, and no other kind of data is.

Then five sounds of slPCMOn's on the right, and the left through the DSP, checked as dsp_effect.py's: with nothing sent
silence, for the effect alone puts nothing in the output; the first effect; the second, whose delay needs RBL 1; silence
while the CD's analysis has the DSP; and the effect asked for meanwhile, from SND_StopVlAnl on. The sends and returns are
Janus's, since how Sega's driver sets them isn't measured.

The control disc never calls SND_ChgEfct: every case that must have the effect must fail in it, and the left be silent.
"""

import argparse
import re
import subprocess
import sys
from pathlib import Path

import dsp_effect
import framecheck
import sci_project

ROOT = Path(__file__).resolve().parents[2]
RECORD = ROOT / "spec" / "sgl" / "records" / "snd_data.txt"
FRAMES = 6000
DISC, CONTROL = "sgl_effect", "sgl_effect_control"

EFFECT_BYTES = 0x540
KIND_EFFECT = 2
# main.c's: a header whole, by the record's number for it.
HEADERS = {1: 0x41, 2: 0x42, 3: 0x43}
RING_BYTES = 0x8000

A, B = (1000, 1 / 2), (12000, 1 / 4)
SOUNDS = (("nothing sent", None), ("the first effect", A), ("the second effect", B), ("the analysis", None),
	("after the analysis", A))


def record_read():
	"""(the moves as (kind, number, size, bytes there or None), the areas as (its bytes, [((byte, value), loaded)]))."""
	lines = RECORD.read_text(encoding="utf-8").splitlines()
	moves, areas = [], []
	section = ""
	values = []
	headers, singles = [], []
	for i, line in enumerate(lines):
		m = re.match(r"\[\d+\] SND_MoveData kind (\d+) number (\d+) size (\d+): at (\S+)", line)
		if m:
			there = re.match(r"\s+bytes there (\d+)", lines[i + 1])
			moves.append((int(m.group(1)), int(m.group(2)), int(m.group(3)), int(there.group(1)) if there else None))
		if line.startswith("##"):
			section = line
			m = re.match(r"## Byte 20H at ((?:[0-9A-F]{2} )+)\(", line)
			if m:
				values = [int(v, 16) for v in m.group(1).split()]
			continue
		m = re.match(r"effect of our own, header (\d)", line)
		if m:
			right = [int(n) for n in re.findall(r"right (\d+) of|(\d+) of", lines[i + 1])[0] if n]
			headers.append(((HEADERS.get(int(m.group(1)), 0), 0), right[0] == 64))
		pairs = re.findall(r"(-?\d+):(-|\d+)", line)
		if section.startswith("## Each header byte") and pairs:
			value = 0xFF if "at FF" in section else 1
			singles += [((max(int(at), 0), value if int(at) >= 0 else 0), frames != "-") for at, frames in pairs]
		m = re.match(r"([0-9A-F]+): (.*)", line)
		if m and section.startswith("## Byte 2"):
			at = 0x20 if section.startswith("## Byte 20H") else 0x21
			areas.append((int(m.group(1), 16), [((at, values[int(n)] if at == 0x20 else int(n)), frames != "-")
				for n, frames in re.findall(r"(\d+):(-|\d+)", m.group(2))]))
	return moves, [(RING_BYTES, headers), (RING_BYTES, singles)] + areas


def cases_write(folder, moves, areas):
	folder.mkdir(parents=True, exist_ok=True)
	text = "/* Written by sgl_effect.py from spec/sgl/records/snd_data.txt. */\n"
	text += "".join(f"#define HEADER_{name}\t0x{value:02X}\n" for name, value in
		(("PATTERN", HEADERS[1]), ("FF", HEADERS[2]), ("PLACE", HEADERS[3])))
	text += "#define MOVES\t" + ", ".join(f"{{ {kind}, {number}, {size} }}" for kind, number, size, _ in moves) + "\n"
	text += "#define AREA_CASES\t" + ", ".join(f"{{ 0x{size:X}, {len(cases)} }}" for size, cases in areas) + "\n"
	text += "#define EFFECT_CASES\t" + ", ".join(f"{{ 0x{byte:02X}, 0x{value:02X} }}" for _, cases in areas
		for (byte, value), _ in cases) + "\n"
	(folder / "cases.h").write_text(text, encoding="utf-8", newline="\n")


def check(disc, lines, moves, areas):
	"""[(ok, line)] of what a disc printed."""
	control = disc == CONTROL
	found = []
	got = [int(line.split()[1]) for line in lines if line.startswith("move ")]
	want = [min(there, EFFECT_BYTES) if there and kind == KIND_EFFECT else -1 for kind, _, _, there in moves]
	found.append((got == want, f"{disc}: {sum(g == w for g, w in zip(got, want))} of {len(want)} moves"))

	printed = [line.split() for line in lines if line.startswith("area ")]
	if [int(words[1], 16) for words in printed] != [size for size, _ in areas]:
		return found + [(False, f"{disc}: its areas aren't the record's")]
	wrong, loaded, total = [], 0, 0
	for (size, cases), (_, _, marks) in zip(areas, printed):
		for ((byte, value), there), mark in zip(cases, marks, strict=True):
			total += 1
			loaded += there
			if mark != ("1" if there else "0"):
				wrong.append(f"{value:02X} at {byte:02X}, area of {size:X}: {mark}")
	if control:
		found.append((len(wrong) == loaded, f"{disc}: {len(wrong)} of the {loaded} effects to load aren't there"))
	else:
		found.append((not wrong, f"{disc}: {total - len(wrong)} of {total} cases, {loaded} of them loaded"
			+ "".join(f"\n     {line}" for line in wrong[:16])))
		for want in ("missing 1 1", "sends 0", "analysis 0", "effect in it 0", "effect after it 1", "end"):
			found.append((want in lines, f"{disc}: {want}"))
	return found


def main():
	parser = argparse.ArgumentParser(description="A DSP effect through libsgl's SND_ChgEfct (#1019), and its control.")
	parser.add_argument("build", help="the sdk's build tree")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run there and leave it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"sgl_effect: {e}")
		return 2
	if run.kind != "native":
		print("sgl_effect: --sci-out and --audio are the native emulator's (chevoz_headless)")
		return 2

	moves, areas = record_read()
	base = None
	found = []
	try:
		_sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-sgl-effect-")
		cases_write(base / "cases", moves, areas)
		sci_project.build(entries, Path(__file__).resolve().parent / "sgl_effect", base,
			[f"-DSGL_EFFECT_CASES={(base / 'cases').as_posix()}"])
		for disc in (DISC, CONTROL):
			wav = base / f"{disc}.wav"
			lines = sci_project.run_disc(run, base, disc, FRAMES, ("--audio", str(wav)), until="end")
			found += check(disc, lines, moves, areas)
			sounds = dsp_effect.sounds_get(wav, len(SOUNDS))
			if len(sounds) != len(SOUNDS):
				found.append((False, f"{disc}: {len(sounds)} sounds in the audio"))
				continue
			for (name, effect), (left, right) in zip(SOUNDS, sounds):
				if disc == CONTROL:
					effect = None
				found += [(ok, f"{disc}, {line}") for ok, line in
					dsp_effect.judge(name, left, right, dsp_effect.SAMPLES, effect, B if effect == A else A)]
	except sci_project.ProjectError as e:
		print(e)
		return 1
	except subprocess.CalledProcessError as e:
		print(f"FAIL: {e}")
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)

	for ok, line in found:
		print(f"{'ok  ' if ok else 'FAIL'} {line}")
	failed = sum(not ok for ok, _line in found)
	print("PASS" if failed == 0 else f"FAIL {failed}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
