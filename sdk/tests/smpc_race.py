#!/usr/bin/env python3
"""
Name:         smpc_race.py
Description:  A program's SMPC commands against the INTBACK Janus sends at VBLANK-IN (#556), on the native emulator:
              builds sdk/tests/smpc_race, runs its discs with --sci-out and --events, and counts in the events the
              commands written to COMREG while the one before them hadn't been seen ending
Version:      0.3.0
Created:      13-12-2026
Modified:     13-12-2026
              13-12-2026 (0.2.0: the slave's discs, #745)
              14-12-2026 (0.3.0: the tail discs, #757)
Author:       Sebastian Toyos

Why it is built this way (#556): the reference is ST-169-R1, not the emulator's output.
- ST-169-R1, p. 19 (command issue limitations): where several tasks issue commands, the program keeps any two from
  being issued at once, and a command is issued only after the one before it has ended, as SF says. A dual issue is
  counted here when a command is written to COMREG with no read of SF at 0 since the COMREG write before it.
- The registers: COMREG at 2010001F and SF at 20100063 (ST-169-R1's register map), which the native's --events
  prints masked to 27 bits; SF's bit 0 is 1 while a command runs; INTBACK is command 10.
- main.c sweeps SNDOFF and SNDON across VBLANK-IN, one shot every two fields, while Janus reads the pads every field
  (smpc_peripheral_init): SHOTS is its SHOT_COUNT. It checks each answer's OREG31 itself and prints how many weren't
  their command's.
- The control, smpc_race_control, sends the commands as smpc_smc_call did before #556 (SF read at 0, then written,
  with interrupts unmasked): it must show dual issues, or the sweep met no INTBACK and proves nothing.
- The slave's discs (#745): smpc_race_slave sweeps the same commands from the slave, as Janus sends them (SF taken
  under a TAS.B lock both CPUs and the VBLANK-IN handler use); smpc_race_slave_control as smpc_smc_call did after
  #556 (SF taken with the slave's own interrupts masked, nothing against the master): it must show dual issues. The
  native prints the master's PC with every event, whoever made the access, so a dual issue's PC is the master's.
- The tail discs (#757): the same sweep, but each shot's SNDOFF is timed to end at VBLANK-IN rather than to start
  there (main.c measures one command's length first and prints it as 'smpc_race: tail N'). The SMPC writes a
  command's code to OREG31 when it begins the command (ST-169-R1, the result parameters, p. 21; the native does it
  at the COMREG write), so an INTBACK that Janus's VBLANK-IN handler sends after SF reads 0 and before the caller
  reads OREG31 gives the caller INTBACK's code.
  smpc_race_tail and smpc_race_slave_tail send the commands as Janus does (smpc_smc_call keeps the lock until OREG31
  is read); smpc_race_tail_control and smpc_race_slave_tail_control as smpc_smc_call did before #757 (SF taken under
  the lock, OREG31 read after the lock is given back): they must show wrong answers, or the sweep met no INTBACK in
  that window and proves nothing.
The draft of this script was the local worker's, reviewed.

    py sdk/tests/smpc_race.py <repository's build of the sdk> [--keep <folder>]
        [--emulator native|PATH] [--config INI] [--bios us|eur|jp|PATH] [--bios-dir DIR]
"""

import argparse
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

import framecheck
import sci_project
from sci_out import parse_sci_out

# The program starts near frame 664 (SDK discs, BIOS 1.01a) and sweeps 2 * SHOTS fields after two of calibration.
FRAMES = 2400
EVENTS_FROM = 600

# The SMPC's registers at 0x20100000 as the native prints them, masked to 27 bits (ST-169-R1's register map).
COMREG = 0x0010001F
SF = 0x00100063
SF_BUSY = 0x01
INTBACK = 0x10

# main.c's SHOT_COUNT: offsets -SHOT_MARGIN_TICKS to +SHOT_MARGIN_TICKS (48), SHOT_SUBSTEPS (4) each.
SHOTS = (2 * 48 + 1) * 4

# The dual issues listed, at most.
DUAL_LISTED = 8

EVENT = re.compile(r"ev ([rw])(\d) a=([0-9a-f]{8}) v=([0-9a-f]{8}) m=([0-9a-f]{8}) mc=(\d+)")
RESULT = re.compile(r"smpc_race: shots (\d+) period (\d+) wrong (\d+)")
TAIL = re.compile(r"smpc_race: tail (\d+)")


def count_events(lines):
	"""The commands written to COMREG, the INTBACKs among them and the dual issues (the module's header), from the
	native's event lines, read as they come."""
	commands = 0
	intbacks = 0
	dual = 0
	dual_at = []
	free = True
	previous = None
	for line in lines:
		m = EVENT.match(line)
		if not m:
			continue
		kind = m.group(1)
		a = int(m.group(3), 16)
		v = int(m.group(4), 16)
		pc = int(m.group(5), 16)
		if kind == "r" and a == SF and (v & SF_BUSY) == 0:
			free = True
		if kind == "w" and a == COMREG:
			commands += 1
			intbacks += (v & 0xFF) == INTBACK
			if not free:
				dual += 1
				if len(dual_at) < DUAL_LISTED:
					dual_at.append((pc, v & 0xFF, previous))
			free = False
			previous = v & 0xFF
	return {"commands": commands, "intbacks": intbacks, "dual": dual, "dual_at": dual_at}


def read_sci_lines(out_file):
	"""The master's SCI lines from out_file, as sci_project.run_disc_frames does."""
	try:
		chars = [(frame, b) for (frame, cpu, _, b) in parse_sci_out(out_file) if cpu == "master"]
	except ValueError as e:
		raise sci_project.ProjectError(f"FAIL: {e}")
	lines = []
	current = bytearray()
	for frame, b in chars:
		if b == ord("\n"):
			lines.append(current.decode("ascii", errors="replace"))
			current = bytearray()
		else:
			current.append(b)
	lines.append(current.decode("ascii", errors="replace"))
	return lines


def run_emulator(run, base, disc):
	"""Runs the disc with --sci-out and --events and counts its events as they come (count_events): the counts and
	the master's SCI lines."""
	cue = base / "build" / f"{disc}.cue"
	if not cue.is_file():
		raise sci_project.ProjectError(f"FAIL: {cue} was not built")
	out_file = base / f"{disc}-sci-out.txt"
	cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out_file),
		f"--events={EVENTS_FROM}-{FRAMES}"]
	proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
	try:
		counts = count_events(proc.stdout)
		rc = proc.wait()
	finally:
		if proc.poll() is None:
			proc.kill()
			proc.wait()
	if rc not in (0, 1):
		raise sci_project.ProjectError(f"FAIL {disc}: exit {rc}")
	return counts, read_sci_lines(out_file)


def check_disc(disc, sci_lines, counts, role):
	"""Checks one disc's results by its role: "fix", "dual_control" or "tail_control". Returns (failed, checks)."""
	failed = 0
	checks = 0
	done = "smpc_race: done" in sci_lines
	shots = None
	period = None
	wrong = None
	tail = None
	for line in sci_lines:
		m = RESULT.match(line)
		if m:
			shots = int(m.group(1))
			period = int(m.group(2))
			wrong = int(m.group(3))
		m = TAIL.match(line)
		if m:
			tail = int(m.group(1))

	commands = counts["commands"]
	intbacks = counts["intbacks"]
	dual = counts["dual"]

	# Info line.
	print(f"  {disc}: {commands} commands, {intbacks} INTBACKs, {dual} dual issues, "
		f"wrong answers {wrong}, period {period} ticks" + (f", tail {tail} ticks" if tail is not None else ""))
	for (pc, value, previous) in counts["dual_at"]:
		prev_str = f"{previous:02x}" if previous is not None else "??"
		print(f"    dual at {pc:08x}: {value:02x} over {prev_str}")

	# done line present.
	checks += 1
	if done:
		print(f"ok   {disc}: done line present")
	else:
		print(f"FAIL {disc}: done line present: missing")
		failed += 1

	# shots == SHOTS.
	checks += 1
	if shots == SHOTS:
		print(f"ok   {disc}: shots == {SHOTS}")
	else:
		print(f"FAIL {disc}: shots == {SHOTS}: got {shots}")
		failed += 1

	# intbacks > 0.
	checks += 1
	if intbacks > 0:
		print(f"ok   {disc}: intbacks > 0 ({intbacks})")
	else:
		print(f"FAIL {disc}: intbacks > 0: got {intbacks}")
		failed += 1

	if role == "dual_control":
		# dual > 0 for the control.
		checks += 1
		if dual > 0:
			print(f"ok   {disc}: dual > 0 ({dual})")
		else:
			print(f"FAIL {disc}: dual > 0: the control met no INTBACK: the sweep proves nothing")
			failed += 1
	elif role == "tail_control":
		# wrong > 0 for the tail's control.
		checks += 1
		if wrong is not None and wrong > 0:
			print(f"ok   {disc}: wrong > 0 ({wrong})")
		else:
			print(f"FAIL {disc}: wrong > 0: the control read no wrong OREG31: the tail sweep proves nothing")
			failed += 1
	else:
		# wrong == 0 for the fix.
		checks += 1
		if wrong == 0:
			print(f"ok   {disc}: wrong == 0")
		else:
			print(f"FAIL {disc}: wrong == 0: got {wrong}")
			failed += 1

		# commands >= 2 * SHOTS for the fix.
		checks += 1
		if commands >= 2 * SHOTS:
			print(f"ok   {disc}: commands >= {2 * SHOTS} ({commands})")
		else:
			print(f"FAIL {disc}: commands >= {2 * SHOTS}: got {commands}")
			failed += 1

		# dual == 0 for the fix.
		checks += 1
		if dual == 0:
			print(f"ok   {disc}: dual == 0")
		else:
			print(f"FAIL {disc}: dual == 0: got {dual}")
			failed += 1

	return failed, checks


def main():
	parser = argparse.ArgumentParser(
		description="The test of the SMPC race fixes (#556, #745, #757) on the native emulator.")
	parser.add_argument("build", help="the repository's build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="build and run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"smpc_race: {e}")
		return 2
	print(f"emulator: {run}")
	if run.kind != "native":
		print("smpc_race: --sci-out and --events are the native emulator's (chevoz_headless)", file=sys.stderr)
		return 2

	base = None
	try:
		sdk, entries = sci_project.sdk_folder(args.build)
		base = sci_project.folder(args.keep, "janus-smpc-race-")
		sci_project.build(entries, sdk / "tests" / "smpc_race", base)

		total_failed = 0
		total_checks = 0
		discs = (("smpc_race", "fix"), ("smpc_race_control", "dual_control"),
			("smpc_race_slave", "fix"), ("smpc_race_slave_control", "dual_control"),
			("smpc_race_tail", "fix"), ("smpc_race_tail_control", "tail_control"),
			("smpc_race_slave_tail", "fix"), ("smpc_race_slave_tail_control", "tail_control"))
		# The runs on as many threads, their results in the discs' order.
		with ThreadPoolExecutor(max_workers=len(discs)) as pool:
			outcomes = list(pool.map(lambda d: run_emulator(run, base, d[0]), discs))
		for (disc, role), (counts, sci_lines) in zip(discs, outcomes):
			failed, checks = check_disc(disc, sci_lines, counts, role)
			total_failed += failed
			total_checks += checks

		if total_failed:
			print(f"smpc_race: {total_failed} of {total_checks} wrong")
			return 1
		print(f"smpc_race: {total_checks} of {total_checks} right")
		return 0
	except sci_project.ProjectError as e:
		print(e)
		return 1
	finally:
		if base is not None:
			sci_project.remove(args.keep, base)


if __name__ == "__main__":
	sys.exit(main())
