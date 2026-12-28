#!/usr/bin/env python3
"""
Name:         cpu_sync_mutex.py
Description:  Runs sdk/tests/cpu_sync_mutex's two discs (-O2 and -Os) on the native emulator (#1121): each call of
              cpu_sync_mutex() and cpu_sync_spinlock() takes the lock of its index, constant or not, and two SH-2s that
              take one lock by cpu_sync_mutex() lose no turn. Before #1121 the asm of cpu_sync_mutex() could give
              tas.b the index as an address.
Version:      0.1.0
Created:      28-12-2026
Modified:     28-12-2026
Author:       Sebastian Toyos

    py sdk/tests/cpu_sync_mutex.py <build>/tests/cpu_sync_mutex [emulator options]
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
LAST_LINE = "cpu_sync_mutex done"
DISCS = ("cpu_sync_mutex", "cpu_sync_mutex_os")
# main.c's probes: the takes that are true the first time and the second, and the locks taken
PROBES = {
	"constant": (1, 0, [7]),
	"variable": (1, 0, [20]),
	"loop": (4, 0, [40, 41, 42, 43]),
	"two": (2, 0, [60, 70]),
	"spin": (4, 0, [80, 81, 82, 83]),
}
# main.c's RACE_TURNS
TURNS = 20000


def lines_of(run, cue, out):
	"""What the master wrote on the SCI, by lines, up to the disc's last one."""
	r = subprocess.run([str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out), "--sci-until",
		LAST_LINE], capture_output=True, text=True)
	if r.returncode != 0 or not out.is_file():
		sys.exit(f"FAIL: {cue.name}: the emulator exited {r.returncode}\n{r.stderr[-2000:]}")
	text = bytes(b for (_, cpu, _, b) in sci_project.parse_sci_out(out) if cpu == "master")
	return text.decode("ascii", errors="replace").split("\n")


def judge(disc, lines):
	"""The faults of a disc's lines."""
	faults = []
	for name, (first, again, locks) in PROBES.items():
		found = [m for m in (re.fullmatch(rf"cpu_sync_mutex probe {name} true (\d+) (\d+) taken([ \d]*)", line)
			for line in lines) if m]
		if len(found) != 1:
			faults.append(f"{name}: its line came {len(found)} times")
			continue
		got = (int(found[0][1]), int(found[0][2]), [int(i) for i in found[0][3].split()])
		print(f"{disc}: {name}: true {got[0]} then {got[1]}, locks taken {got[2]}")
		if got != (first, again, locks):
			faults.append(f"{name}: true {got[0]} then {got[1]}, locks {got[2]}; want {first} then {again}, {locks}")
	found = [m for m in (re.fullmatch(r"cpu_sync_mutex race counter (\d+) turns (\d+) (\d+) refused (\d+) (\d+)", line)
		for line in lines) if m]
	if len(found) != 1:
		faults.append(f"race: its line came {len(found)} times")
	else:
		counter, master, slave, refused_master, refused_slave = map(int, found[0].groups())
		print(f"{disc}: race: counter {counter}, turns {master} + {slave}, refused {refused_master} + {refused_slave}")
		if (master, slave) != (TURNS, TURNS):
			faults.append(f"race: turns {master} and {slave}, want {TURNS} each")
		if counter != master + slave:
			faults.append(f"race: {master + slave - counter} turns of {master + slave} lost")
		if not (refused_master and refused_slave):
			faults.append("race: a CPU was never refused the lock: the two did not run at once")
	if LAST_LINE not in lines:
		faults.append("never done")
	return faults


def main():
	parser = argparse.ArgumentParser(description="The lock cpu_sync_mutex() takes, with any index, and its race.")
	parser.add_argument("build", type=pathlib.Path)
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	print(f"emulator: {run.path}")
	faults = []
	with tempfile.TemporaryDirectory() as tmp:
		for disc in DISCS:
			lines = lines_of(run, args.build / f"{disc}.cue", pathlib.Path(tmp) / f"{disc}.txt")
			faults += [f"{disc}: {fault}" for fault in judge(disc, lines)]
	for fault in faults:
		print(f"FAIL: {fault}")
	print("cpu_sync_mutex: " + ("FAIL" if faults else "every lock is the index's, and no turn was lost"))
	return 1 if faults else 0


if __name__ == "__main__":
	sys.exit(main())
