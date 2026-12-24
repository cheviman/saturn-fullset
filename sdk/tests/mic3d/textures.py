#!/usr/bin/env python3
"""
Name:         textures.py
Description:  Runs libmic3d's texture set test disc (#700, sdk/tests/mic3d/textures.c; the scene and the record in
              textures.h) and checks the record: every picture drawn had its own dots in VDP1 VRAM, in its frame and
              once the next one had loaded; no frame loaded more than the cap; with the whole wall on the screen, more
              than VRAM holds, some are drawn small and the loads stop; and the row that comes forward ends whole. Each
              disc runs twice, and the two must give the same record and the same picture in every field.
Version:      0.1.0
Created:      24-12-2026
Author:       Sebastian Toyos

The control, mic3d_textures_control, keeps only the frame's own pictures, so its loads go over what the last list
draws: it passes only when the record says so.

    py sdk/tests/mic3d/textures.py <mic3d_textures.cue> [...] [--control] [--frames N] [--out FOLDER] [emulator options]
"""

import argparse
import concurrent.futures
import re
import struct
import sys
import tempfile
from pathlib import Path

# framecheck is in sdk/tests, one folder up from this script.
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

import framecheck

# The program starts near frame 855 with the US BIOS (#832).
FRAMES = 3600
# The last frames of the hold, and of the front row's, in which nothing may load any more.
SETTLED = 16
# VDP1 VRAM's bytes for textures (vdp1/vram.h's default partition).
ROOM = 0x6BFE0


def read_header(path):
	defines = re.findall(r"^#define\s+(TEXTURES_\w+)\s+((?:0x[0-9A-Fa-f]+|\d+)(?:UL)?)(?=\s|$)",
		path.read_text(encoding="utf-8"), re.M)
	return {name: int(value.removesuffix("UL"), 0) for name, value in defines}


def run_once(run, cue, h, frames, folder):
	"""A run's rows, its pictures' hashes and what failed."""
	folder.mkdir(parents=True, exist_ok=True)
	dump = folder / "dump"
	dump.mkdir(exist_ok=True)
	hashes = folder / "hashes.txt"
	extra = ["--frame-hashes", hashes] if run.kind == "native" else None
	code, lines, stderr = framecheck.run_emulator(run, cue, frames, folder / (cue.stem + ".png"), None, dump, extra)
	if code not in (0, 1):
		return None, None, f"{run.kind}: exit {code}\n" + "\n".join(lines) + stderr[-2000:]
	vram = (dump / "vdp2-vram.bin").read_bytes()
	size = h["TEXTURES_ROW_WORDS"]
	w = struct.unpack_from(f">{h['TEXTURES_W_ROWS'] + h['TEXTURES_FRAMES'] * size}I", vram, h["TEXTURES_RECORD_OFFSET"])
	if w[h["TEXTURES_W_DONE"]] != h["TEXTURES_DONE"]:
		return None, None, f"not done in {frames} frames: {w[h['TEXTURES_W_FRAMES']]} of {h['TEXTURES_FRAMES']}"
	rows = [w[h["TEXTURES_W_ROWS"] + f * size:][:size] for f in range(h["TEXTURES_FRAMES"])]
	return rows, hashes.read_text(encoding="utf-8") if extra else "", ""


def check(rows, h, control):
	column = {name.removeprefix("TEXTURES_R_"): value for name, value in h.items() if name.startswith("TEXTURES_R_")}

	def get(name, frame):
		return rows[frame][column[name]]

	def total(name):
		return sum(row[column[name]] for row in rows)

	count = h["TEXTURES_COUNT"]
	hold = range(h["TEXTURES_PATH"], h["TEXTURES_PATH"] + h["TEXTURES_HOLD"])
	front = range(hold.stop, h["TEXTURES_FRAMES"])
	last = front.stop - 1
	text = (f"{len(rows)} frames, {total('LOADED')} loads of {total('BYTES') // 1024} KB, "
		f"{total('EVICTED')} evictions, {total('NO_ROOM')} with no room, {total('DELAYED')} delayed, "
		f"{total('SMALL')} drawn small of {total('NEEDED')}; "
		f"the wall whole {get('NEEDED', hold[-1]) - get('SMALL', hold[-1])} of {get('NEEDED', hold[-1])}, "
		f"{get('USED', hold[-1]) // 1024} KB; wrong {total('WRONG')}, a list later {total('WRONG_LAST')}; the choice "
		f"{get('CHOICE_US', hold[-1])} us with the wall still, "
		f"{max(get('CHOICE_US', f) for f in hold[-SETTLED:])} at most; the last list "
		f"{rows[-1][column['HASH']]:08X}")
	fails = []
	if control:
		if total("WRONG_LAST") == 0:
			fails.append("the control's loads went over nothing the last list draws")
		return fails, text
	for name in ("WRONG", "WRONG_LAST"):
		bad = [f for f in range(len(rows)) if get(name, f)]
		if bad:
			fails.append(f"{name}: pictures with dots that aren't theirs in frames {bad[:8]}")
	bad = [f for f in range(len(rows)) if get("BYTES", f) > h["TEXTURES_UPLOAD_MAX"]]
	if bad:
		fails.append(f"over the cap in frames {bad[:8]}")
	bad = [f for f in hold if get("NEEDED", f) != count or get("SMALL", f) == 0]
	if bad or count * h["TEXTURES_BYTES"] <= ROOM:
		fails.append(f"the wall isn't all on the screen and over what fits, in frames {bad[:8]}")
	if get("USED", hold[-1]) + 2 * h["TEXTURES_BYTES"] < ROOM - count * 32:
		fails.append(f"room left over: {get('USED', hold[-1])} bytes used")
	for name, span in (("hold", hold), ("front", front)):
		settled = span[-SETTLED:]
		if any(get("LOADED", f) for f in settled) or len({get("HASH", f) for f in settled}) != 1:
			fails.append(f"the {name}'s last {SETTLED} frames still load or change")
	if total("EVICTED") == 0:
		fails.append("nothing was evicted")
	if get("FRONT_SMALL", front[0]) == 0 or get("FRONT_SMALL", last) != 0:
		fails.append(f"the row that comes forward has {get('FRONT_SMALL', front[0])} drawn small when it does, and "
			f"{get('FRONT_SMALL', last)} at the end")
	return fails, text


def main():
	parser = argparse.ArgumentParser(description="libmic3d's texture sets, with more textures than VRAM holds.")
	parser.add_argument("cues", nargs="+", help="the mic3d_textures discs' .cue files")
	parser.add_argument("--control", action="store_true", 
		help="the discs are controls: the last list's must be written over")
	parser.add_argument("--frames", type=int, default=FRAMES)
	parser.add_argument("--out", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"textures: {e}")
		return 2
	print(f"emulator: {run}")
	h = read_header(Path(__file__).resolve().parent / "textures.h")

	failed = False
	with tempfile.TemporaryDirectory(prefix="janus-textures-") as tmp:
		folder = Path(args.out).resolve() if args.out else Path(tmp)
		for name in args.cues:
			cue = Path(name).resolve()
			if not cue.is_file():
				print(f"not found: {cue}")
				return 2
			with concurrent.futures.ThreadPoolExecutor(2) as pool:
				runs = list(pool.map(lambda k: run_once(run, cue, h, args.frames, folder / f"{cue.stem}-{k}"), (0, 1)))
			fails, text = [error for _, _, error in runs if error], ""
			if not fails:
				fails, text = check(runs[0][0], h, args.control)
				if runs[0][:2] != runs[1][:2]:
					fails.append("two runs of the disc aren't the same")
			print(f"{'FAIL' if fails else 'ok'} {cue.stem}{' (control)' if args.control else ''}: {text}")
			for fail in fails:
				print(f"     {fail}")
			failed = failed or bool(fails)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
