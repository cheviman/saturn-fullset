#!/usr/bin/env python3
"""
Name:         janus_child_end.py
Description:  The test for #888. janus tells a headless that crashed from one that never started, and both from
              one that ended with an exit code. The headless is this Python. The "disc" janus hands it as its first
              argument is a Python script, so the script decides how the child ends:
              - an access violation on Windows, or SIGSEGV on POSIX: "stopped with 0xC0000005" or
                "stopped with signal 11";
              - exit 3: "ended with 3";
              - a headless that exists but is no program: "did not start".
              janus check (both platforms) and plain janus run (Windows) are tested. On POSIX, janus run is exec,
              so janus is no longer there to say anything. The control is the janus before #888: on Windows its
              crash case says "did not start", so the test must fail on it.
Version:      0.1.0
Created:      18-12-2026
Modified:     18-12-2026
Author:       Sebastian Toyos

    py sdk/tests/janus_child_end.py <janus> [--expect-fail]

<janus> is the janus program to test. --expect-fail is the control's mode: the test passes only if at least one
check fails.
"""

import argparse
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

WINDOWS = os.name == "nt"
# How Windows ends a process that read address 0, and how POSIX does: the codes janus must name.
ACCESS_VIOLATION = "0xC0000005"
SIGSEGV = 11
CRASH_TEXT = ACCESS_VIOLATION if WINDOWS else f"signal {SIGSEGV}"
# The exit code of the child that ends by itself, not 0, so "ended with" is told from a pass.
EXIT_CODE = 3
# janus's own failure code when the child did not start or crashed (cmd_run), and janus check's FAIL.
JANUS_CANNOT_RUN = 2
JANUS_CHECK_FAIL = 1
# The frames expected.json asks for: any count, the child never runs a disc.
FRAMES = 10

# A real crash on both platforms: faulthandler's test helper reads address 0 in C. ctypes.string_at(0) is not one:
# ctypes catches the access violation and Python exits with 1 (seen 18-12-2026). faulthandler stays off, so nothing
# catches this one.
CRASH_SCRIPT = "import faulthandler\nfaulthandler._read_null()\n"
EXIT_SCRIPT = f"import sys\nsys.exit({EXIT_CODE})\n"

failures = 0


def check(name, ok, detail):
	global failures
	print(f"{'PASS' if ok else 'FAIL'} {name}" + ("" if ok else f": {detail}"))
	if not ok:
		failures += 1


def make_case(root, name, native, script):
	"""A project whose check runs <native> on a disc that is <script>, with its emulator.ini."""
	project = root / name
	(project / "check").mkdir(parents=True)
	(project / "check/expected.json").write_text(json.dumps({"frames": FRAMES, "png": "expected.png"}), newline="\n")
	disc = project / "disc.cue"
	disc.write_text(script, newline="\n")
	bios = root / "bios.bin"
	if not bios.exists():
		bios.write_bytes(b"\0")
	ini = project / "emulator.ini"
	ini.write_text(f"[emulator]\nnative = {Path(native).as_posix()}\n\n[bios]\ndefault = {bios.as_posix()}\n", newline="\n")
	return project, disc, ini


def run(janus, args):
	p = subprocess.run([janus] + args, capture_output=True, text=True, errors="replace")
	return p.returncode, p.stdout + p.stderr


def main():
	ap = argparse.ArgumentParser()
	ap.add_argument("janus")
	ap.add_argument("--expect-fail", action="store_true")
	a = ap.parse_args()
	janus = str(Path(a.janus).resolve())
	with tempfile.TemporaryDirectory() as tmp:
		root = Path(tmp)
		# A headless that exists but is no program: a text file (with no execute bit on POSIX).
		not_a_program = root / ("not_a_program.exe" if WINDOWS else "not_a_program")
		not_a_program.write_text("not a program\n", newline="\n")
		cases = {
			"crash": make_case(root, "crash", sys.executable, CRASH_SCRIPT),
			"exit": make_case(root, "exit", sys.executable, EXIT_SCRIPT),
			"nostart": make_case(root, "nostart", not_a_program, EXIT_SCRIPT),
		}

		for kind, (project, disc, ini) in cases.items():
			code, out = run(janus, ["check", str(project), "--config", str(ini), "--disc", str(disc)])
			said_crash = f"stopped with {CRASH_TEXT}" in out
			said_nostart = "did not start" in out
			said_exit = f"ended with {EXIT_CODE}" in out
			want = {"crash": (True, False, False), "exit": (False, False, True), "nostart": (False, True, False)}[kind]
			check(f"check, {kind}: the message", (said_crash, said_nostart, said_exit) == want, out.strip())
			check(f"check, {kind}: janus check fails", code == JANUS_CHECK_FAIL, f"exit {code}")

			if not WINDOWS and kind == "crash":
				continue	# janus run is exec on POSIX: the shell, not janus, sees the signal
			code, out = run(janus, ["run", str(project), "--config", str(ini), "--disc", str(disc)])
			said_crash = f"stopped with {CRASH_TEXT}" in out
			said_nostart = "did not start" in out
			if kind == "exit":
				check("run, exit: the child's code, no message", code == EXIT_CODE and not said_crash and not said_nostart,
					f"exit {code}: {out.strip()}")
			else:
				check(f"run, {kind}: the message", (said_crash, said_nostart) == (kind == "crash", kind == "nostart"), out.strip())
				check(f"run, {kind}: janus fails", code == JANUS_CANNOT_RUN, f"exit {code}")

	if a.expect_fail:
		print(f"control: {failures} check(s) failed, as they must" if failures else "control FAILED: every check passed")
		return 0 if failures else 1
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
