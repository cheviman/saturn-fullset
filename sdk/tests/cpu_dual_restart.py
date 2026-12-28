#!/usr/bin/env python3
"""
Name:         cpu_dual_restart.py
Description:  Runs sdk/tests/cpu_dual_restart's disc on the native emulator: a notification sent 0 to 20,000 cycles after
              cpu_dual_comm_mode_set() returned must be answered, in both modes (#1089). The slave's start clears the flag
              a notification sets: before, a few sent some 1,300 to 1,500 cycles after the call were lost on the native.
Version:      0.1.0
Created:      28-12-2026
Modified:     28-12-2026
Author:       Sebastian Toyos

    py sdk/tests/cpu_dual_restart.py <build>/tests/cpu_dual_restart [emulator options]
"""

import argparse
import pathlib
import re
import subprocess
import sys
import tempfile

import framecheck
import sci_project

FRAMES = 3600
LAST_LINE = "cpu_dual_restart done"
MODES = ("polling", "ici")
# main.c's POINTS
POINTS = 2501


def lines_of(run, cue, out, extra=()):
	"""What the master wrote on the SCI, by lines, up to the disc's last one."""
	r = subprocess.run([str(run.path), str(cue), str(FRAMES), run.bios, *extra, "--sci-out", str(out), "--sci-until",
		LAST_LINE], capture_output=True, text=True)
	if r.returncode != 0 or not out.is_file():
		sys.exit(f"FAIL: {cue.name}: the emulator exited {r.returncode}\n{r.stderr[-2000:]}")
	text = bytes(b for (_, cpu, _, b) in sci_project.parse_sci_out(out) if cpu == "master")
	return text.decode("ascii", errors="replace").split("\n")


def judge(lines):
	"""The faults of the disc's lines."""
	faults = []
	for mode in MODES:
		found = [m for m in (re.fullmatch(rf"cpu_dual_restart {mode} lost (\d+) of (\d+) first (-?\d+)", line)
			for line in lines) if m]
		if len(found) != 1:
			faults.append(f"{mode}: its line came {len(found)} times")
			continue
		lost, points, first = map(int, found[0].groups())
		print(f"{mode}: {points - lost} of {points} answered")
		if points != POINTS:
			faults.append(f"{mode}: {points} notifications, {POINTS} expected")
		if lost:
			faults.append(f"{mode}: {lost} notifications lost, the first {first} cycles after the call")
	if LAST_LINE not in lines:
		faults.append("never done")
	return faults


def main():
	parser = argparse.ArgumentParser(description="Notifications sent right after the slave is started again.")
	parser.add_argument("build", type=pathlib.Path)
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	print(f"emulator: {run.path}")
	with tempfile.TemporaryDirectory() as tmp:
		faults = judge(lines_of(run, args.build / "cpu_dual_restart.cue", pathlib.Path(tmp) / "sci.txt"))
	for fault in faults:
		print(f"FAIL: {fault}")
	print("cpu_dual_restart: " + ("FAIL" if faults else "every notification answered"))
	return 1 if faults else 0


if __name__ == "__main__":
	sys.exit(main())
