#!/usr/bin/env python3
"""
Name:         textures.py
Description:  Runs libmic3d's texture set test disc (#700, sdk/tests/mic3d/textures.c; the scene and the record in
              textures.h) and checks the record: every picture drawn had its own dots in VDP1 VRAM, in its frame and
              once the next one had loaded; no frame loaded more than the cap; with the whole wall on the screen, more
              than VRAM holds, some are drawn small and the loads stop; and the row that comes forward ends whole. In the sweep
(textures.h, #1264), wherever in the field a frame that loads ends, the frame buffer has its pictures' dots and no
others, the loads queued are drawn small in that frame and whole in the next, and the one copied by the CPU is whole
in its own. Each
              disc runs twice, and the two must give the same record and the same picture in every field.
Version:      0.2.0
Created:      24-12-2026
Modified:     31-12-2026 (0.2.0: the sweep and its control, #1264)
Author:       Sebastian Toyos

The control, mic3d_textures_control, keeps only the frame's own pictures, so its loads go over what the last list
draws: it passes only when the record says so. The order control, mic3d_textures_order_control, takes a queued load as
there at once: it passes only when the sweep finds other dots.

    py sdk/tests/mic3d/textures.py <mic3d_textures.cue> [...] [--control | --order-control] [--frames N] [--out FOLDER] [emulator options]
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
	start = h["TEXTURES_W_ROWS"] + h["TEXTURES_FRAMES"] * size
	words = h["TEXTURES_SWEEP_WORDS"]
	sweep = struct.unpack_from(f">{h['TEXTURES_SWEEP_STEPS'] * words}I", vram, h["TEXTURES_RECORD_OFFSET"] + start * 4)
	rows += [sweep[s * words:][:words] for s in range(h["TEXTURES_SWEEP_STEPS"])]
	return rows, hashes.read_text(encoding="utf-8") if extra else "", ""


def sweep_check(sweep, h):
	"""What failed in the sweep, and its line of figures."""
	def column(name):
		return [step[h["TEXTURES_S_" + name]] for step in sweep]

	pictures = h["TEXTURES_SWEEP_PICTURES"]
	text = (f"sweep of {len(sweep)} steps, the drawing asked for in lines {min(column('LINE'))} to {max(column('LINE'))}: "
		f"other dots {sum(column('ALIEN'))} and then {sum(column('ALIEN_NEXT'))}, pictures missing "
		f"{sum(column('MISSING'))} and then {sum(column('MISSING_NEXT'))}, whole {sorted(set(column('WHOLE')))} and then "
		f"{sorted(set(column('WHOLE_NEXT')))} of {pictures}")
	fails = []
	for name in ("ALIEN", "MISSING", "ALIEN_NEXT", "MISSING_NEXT"):
		bad = [s for s, value in enumerate(column(name)) if value]
		if bad:
			fails.append(f"sweep {name}: in steps {bad}")
	# The one the CPU copies is there at once, and the queued ones from the next frame
	if set(column("LOADED")) != {pictures} or set(column("WHOLE")) != {1} or set(column("WHOLE_NEXT")) != {pictures}:
		fails.append(f"sweep: {sorted(set(column('LOADED')))} loaded, {sorted(set(column('WHOLE')))} whole at once and "
			f"{sorted(set(column('WHOLE_NEXT')))} in the next frame, not {pictures}, 1 and {pictures}")
	if max(column("LINE")) - min(column("LINE")) < h["TEXTURES_FIELD_LINES"] // 2:
		fails.append("the sweep's drawings weren't asked for all over the field")
	return fails, text


def check(rows, h, control, order_control):
	rows, sweep = rows[:h["TEXTURES_FRAMES"]], rows[h["TEXTURES_FRAMES"]:]
	sweep_fails, sweep_text = sweep_check(sweep, h)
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
	text += "; " + sweep_text
	fails = []
	if order_control:
		if sum(step[h["TEXTURES_S_ALIEN"]] + step[h["TEXTURES_S_MISSING"]] for step in sweep) == 0:
			fails.append("the control's sweep drew nothing wrong: the old order isn't seen")
		return fails, text
	if control:
		if total("WRONG_LAST") == 0:
			fails.append("the control's loads went over nothing the last list draws")
		return fails, text
	fails += sweep_fails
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
	parser.add_argument("--order-control", action="store_true",
		help="the discs are order controls: the sweep must find other dots")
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
				fails, text = check(runs[0][0], h, args.control, args.order_control)
				if runs[0][:2] != runs[1][:2]:
					fails.append("two runs of the disc aren't the same")
			print(f"{'FAIL' if fails else 'ok'} {cue.stem}{' (control)' if args.control else ''}{' (order control)' if args.order_control else ''}: {text}")
			for fail in fails:
				print(f"     {fail}")
			failed = failed or bool(fails)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
