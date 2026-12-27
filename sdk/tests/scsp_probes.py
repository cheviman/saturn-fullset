#!/usr/bin/env python3
"""
Name:         scsp_probes.py
Description:  Writes the sound probes' audio track, builds sdk/tests/scsp_probes (cheviman/saturn-chevoz#113, #230,
              #336, #340), runs it in the native emulator and prints what it sent over the SCI, checking that the
              probes' own controls hold. --build-only leaves the disc for the console.
Version:      0.1.0
Created:      26-12-2026
Modified:     26-12-2026
Author:       Sebastian Toyos

The figures the native gives are its own, not expected values: no console has run this disc. What is checked is each
probe's control: the FM page's slot with no FM plays the modulator's own sample (lag 0, no pair apart), the two slots
at FNS 200H stay together and the one at 204H moves, no transfer is still running when its block ends, the register
move takes its 4 cycles, EXTS's control word reads what was written and the DSP hears the CD when it plays.

    py sdk/tests/scsp_probes.py <repository's build of the sdk> [--build-only] --keep <folder>
"""

import argparse
import sys
from array import array
from pathlib import Path

import framecheck
import sci_project

# The disc's run: about 40 s of probes after the BIOS and the program's start.
RUN_FRAMES = 4600
RATE = 44100
SECTOR_SAMPLES = 588
SECONDS = 10
# The track: a square wave of 441 Hz, the left twice the right.
LEFT = 0x2000
RIGHT = 0x1000
CONTROL_WORD = "5AA5"


def write_track(path):
	count = SECONDS * RATE // SECTOR_SAMPLES * SECTOR_SAMPLES
	data = array("h", bytes(4 * count))
	for i in range(count):
		sign = 1 if i % 100 < 50 else -1
		data[2 * i], data[2 * i + 1] = sign * LEFT, sign * RIGHT
	if sys.byteorder == "big":
		data.byteswap()
	path.write_bytes(data.tobytes())


def controls(lines):
	"""What is wrong with the probes' controls, a line each."""
	rows = {}
	for line in lines:
		if line.startswith("sp ") and ":" in line:
			name, values = line[3:].split(":", 1)
			rows.setdefault(name, []).append(values.split())
	fails = []
	if "end" not in rows:
		return ["the program didn't end"]
	if rows["done"][0] != ["1", "1", "1"]:
		return ["a 68000 program didn't finish"]
	bad = [r[0] for r in rows["fm"] if r[1:3] != ["0", "0"]]
	if bad:
		fails.append(f"FM: the slot with no FM isn't at lag 0 for slots {' '.join(bad)}")
	for r in rows["pitch"]:
		if int(r[1]) != 0 or int(r[4]) == 0:
			fails.append(f"pitch: FNS 200H against itself {r[1]}, 204H {r[4]}")
	if any(r[2] != "0" for r in rows["dma"]):
		fails.append("DMA: a transfer was still running when its block ended")
	move = rows["wait"][0]
	if not 400 <= int(move[1]) <= 800:
		fails.append(f"68000: a register move takes {int(move[1]) / 100:.2f} cycles")
	for name in ("exts68k", "extssh2"):
		if any(r[5:7] != [CONTROL_WORD, CONTROL_WORD] for r in rows[name]):
			fails.append(f"{name}: the control word didn't read {CONTROL_WORD}")
	playing = rows["extsdsp"][1]
	for name, low, high, amplitude in (("EXTS0", 1, 2, LEFT), ("EXTS1", 3, 4, RIGHT)):
		if int(playing[high]) - int(playing[low]) < amplitude:
			fails.append(f"the DSP didn't hear the CD: {name} {playing[low]} to {playing[high]}")
	return fails


def main():
	parser = argparse.ArgumentParser(description="The sound probes (cheviman/saturn-chevoz#113, #230, #336, #340).")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--build-only", action="store_true", help="build the disc and stop, for the console")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	parser.add_argument("--frames", type=int, default=RUN_FRAMES)
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	base = sci_project.folder(args.keep, "janus-scsp-probes-")
	try:
		sdk, entries = sci_project.sdk_folder(args.build)
		track = base / "track-2.raw"
		write_track(track)
		sci_project.build(entries, sdk / "tests" / "scsp_probes", base, [f"-DSP_TRACK={track.as_posix()}"])
		if args.build_only:
			print(base / "build" / "scsp_probes.cue")
			return 0
		run = framecheck.resolve_run(args)
		print(f"emulator: {run}")
		lines = sci_project.run_disc(run, base, "scsp_probes", args.frames,
			until=sci_project.Prefix("sp end:"))
	except (sci_project.ProjectError, ValueError) as e:
		print(e)
		return 1
	finally:
		sci_project.remove(args.keep, base)
	print("\n".join(line for line in lines if line.startswith("sp ")))
	fails = controls(lines)
	for fail in fails:
		print(f"FAIL {fail}")
	print("scsp_probes: " + ("FAIL" if fails else "OK, the controls hold"))
	return 1 if fails else 0


if __name__ == "__main__":
	sys.exit(main())
