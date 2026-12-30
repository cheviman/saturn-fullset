#!/usr/bin/env python3
"""
Name:         save_pack.py
Description:  Runs sdk/tests/save_pack's two discs on the native emulator (#1226, save_pack.h): streams of records
              come back as they went in, with the work memory in work RAM, VDP1 VRAM and VDP2 VRAM; a room too
              small is 0 and nothing is written past it; damaged, cut and made-up packed bytes end, write nothing
              past a record and are reported. The control disc changes one packed byte: its comparison and
              save_unpack_end must both fail. It prints the sizes and the times of both ways.
Version:      0.1.0
Created:      30-12-2026
Modified:     30-12-2026
Author:       Sebastian Toyos

    py sdk/tests/save_pack.py <build>/tests/save_pack [emulator options]
"""

import argparse
import pathlib
import re
import subprocess
import sys
import tempfile

import framecheck
import sci_project

FRAMES = 7200
LAST_LINE = "save_pack done"
STREAMS = ("scene-hwram", "scene-vdp1", "scene-vdp2", "odd-hwram")
# The backup memory the ticket is about: the scene must fit in it
BACKUP_BYTES = 32 * 1024
STREAM = re.compile(r"save_pack stream (\S+) records (\d+) sizes (\d+) raw (\d+) packed (\d+) equal ([01]) end ([01]) "
	r"pack_us (\d+) unpack_us (\d+) hash ([0-9A-F]{8})")


def lines_of(run, cue, out):
	"""What the master wrote on the SCI, by lines, up to the disc's last one."""
	r = subprocess.run([str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out), "--sci-until",
		LAST_LINE], capture_output=True, text=True)
	if r.returncode != 0 or not out.is_file():
		sys.exit(f"FAIL: {cue.name}: the emulator exited {r.returncode}\n{r.stderr[-2000:]}")
	text = bytes(b for (_, cpu, _, b) in sci_project.parse_sci_out(out) if cpu == "master")
	lines = text.decode("ascii", errors="replace").split("\n")
	for line in lines:
		if line.startswith("save_pack"):
			print(f"{cue.stem}: {line}")
	return lines


def streams_of(lines):
	return {m[1]: {"raw": int(m[4]), "packed": int(m[5]), "equal": int(m[6]), "end": int(m[7]), "hash": m[10]}
		for m in (STREAM.fullmatch(line) for line in lines) if m}


def judge(lines):
	"""The faults of the test disc's lines."""
	faults = []
	streams = streams_of(lines)
	for name in STREAMS:
		s = streams.get(name)
		if s is None:
			faults.append(f"{name}: no line")
		elif not (s["equal"] and s["end"] and s["packed"]):
			faults.append(f"{name}: packed {s['packed']}, equal {s['equal']}, end {s['end']}")
	scene = [streams[name] for name in STREAMS[:3] if name in streams]
	if len({s["hash"] for s in scene}) > 1:
		faults.append("the packed bytes differ with where the work is")
	if scene and scene[0]["packed"] > BACKUP_BYTES:
		faults.append(f"the scene's {scene[0]['raw']} bytes packed to {scene[0]['packed']}, more than {BACKUP_BYTES}")

	room = [m for m in (re.fullmatch(r"save_pack room cases (\d+) wrong (\d+) past (\d+)", line) for line in lines) if m]
	if len(room) != 1 or int(room[0][1]) == 0 or (int(room[0][2]), int(room[0][3])) != (0, 0):
		faults.append("room: " + (room[0][0] if room else "no line"))
	damage = [m for m in (re.fullmatch(r"save_pack damage cases (\d+) reported (\d+) same (\d+) silent (\d+) past (\d+)",
		line) for line in lines) if m]
	if len(damage) != 1:
		faults.append("damage: no line")
	else:
		cases, reported, same, silent, past = map(int, damage[0].groups())
		# "same" is a change the records don't show (the coder's last bytes): right records, rightly passed
		if silent or past or not cases or cases != reported + same or reported < cases * 9 // 10:
			faults.append("damage: " + damage[0][0])
	if LAST_LINE not in lines:
		faults.append("never done")
	return faults


def judge_control(lines):
	"""The control must fail: one packed byte changed, the records differ and the end says so."""
	s = streams_of(lines).get("scene-hwram")
	if s is None or LAST_LINE not in lines:
		return ["control: no line or never done"]
	if s["equal"] or s["end"]:
		return [f"control: a packed byte changed and equal {s['equal']}, end {s['end']}"]
	print("control: failed as it must")
	return []


def main():
	parser = argparse.ArgumentParser(description="The saved game packer, save_pack.h.")
	parser.add_argument("build", type=pathlib.Path)
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	print(f"emulator: {run.path}")
	with tempfile.TemporaryDirectory() as tmp:
		tmp = pathlib.Path(tmp)
		faults = judge(lines_of(run, args.build / "save_pack.cue", tmp / "test.txt"))
		faults += judge_control(lines_of(run, args.build / "save_pack_control.cue", tmp / "control.txt"))
	for fault in faults:
		print(f"FAIL: {fault}")
	print("save_pack: " + ("FAIL" if faults else "every stream came back, and damage was reported"))
	return 1 if faults else 0


if __name__ == "__main__":
	sys.exit(main())
