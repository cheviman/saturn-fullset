#!/usr/bin/env python3
"""
Name:         ci_checks.py
Description:  The SDK's checks that CI runs (.github/workflows/sdk.yml, issue #19), in one list, each judged the
              way the round join scripts judge it, with every check of the list that does not run named with its
              reason. Nothing is skipped silently.
Version:      0.7.1
Created:      13-12-2026
Modified:     22-12-2026 (0.7.1: #964's check, libmic3d's cut of a face with corners far from the eye, and its control)
              21-12-2026 (0.7.0: janus_check.py on an installed Janus, --install, #876; 0.6.0: the Pong sample's tests from a recording and their control, cheviman/saturn-chevoz#261;
              0.5.0: #27's check, a game's logic on the PC; 0.4.0: #41's check, every C example of the documentation compiled, and its control;
              0.3.0: #40's check, the public headers against the last release's, and its control)
              13-12-2026 (0.2.0: #44's check, every public symbol documented, and its control)
Author:       Sebastian Toyos

    python3 sdk/tests/ci_checks.py [--build DIR] [--cc NAME] [--bios-dir DIR] [--emulator PATH]
                                   [--install DIR] [--only REGEX] [--timeout SECONDS] [--not-run NAME=REASON]

    python3 sdk/tests/ci_checks.py --bios-dir ~/bios
    python3 sdk/tests/ci_checks.py --only sgl_system --timeout 600

The BIOS checks boot the disc on the native emulator and need the BIOS files, which are never uploaded to GitHub
(not in the repository, artifacts or caches): without --bios-dir they are listed as NOT RUN with the reason
NO_BIOS. janus check on a new project (#658) also needs a Janus installed for this machine, --install's; CI's
packages are checked without a BIOS (package.yml), so this is the one run on each of the three systems by hand or by
the join (#876). --not-run names the extra checks the workflow passes with its own reason. The documentation's check (#44,
sdk/docs/build.py) needs Doxygen: $JANUS_DOXYGEN or doxygen on PATH (the workflow installs 1.18.0). The
examples' check (#41, sdk/tests/doc_examples.py) needs sh2eb-elf-gcc, found under $SATURN_TOOLCHAIN (the workflow
sets it) or ~/.local/x-tools/sh2eb-elf, and no build of the SDK. The log of every check goes to
build/ci-logs/<slug>.log; the totals go to GITHUB_STEP_SUMMARY when the environment has it.
"""

import argparse
import os
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PY = sys.executable

NO_BIOS = ("needs a BIOS to boot the disc on the native emulator; BIOS files are never uploaded to GitHub "
	"(not in the repository, artifacts or caches): run it where a BIOS is, with --bios-dir (#722)")

NO_INSTALL = ("needs a Janus installed for this machine: give its folder with --install (cmake --install of the tools' "
	"and the sdk's builds, or an unpacked package) (#876)")

# The workflow passes its own with --not-run: the emulator's case files it can't make this way.
NOT_IN_CI = []

# #256's known failure, judged by its FAIL line as the round joins do.
SGL_MATH_KNOWN = {"slInversMatrix", "slLookAt#3", "slLookAt#4", "slInversMatrix#1", "slInversMatrix#2",
	"slInversMatrix#4", "slInversMatrix#5"}


class Check:
	"""One check of the list: what to run, and how its exit code and output are judged."""

	def __init__(self, name, argv, judge=None, needs_bios=False, needs_install=False):
		self.name = name
		self.argv = argv
		self.judge = judge if judge is not None else (lambda code, out: code == 0)
		self.needs_bios = needs_bios
		self.needs_install = needs_install

	def not_run(self, args):
		"""Why this check can't run with those options, or None."""
		if self.needs_bios and args.bios_dir is None:
			return NO_BIOS
		if self.needs_install and args.install is None:
			return NO_INSTALL
		return None


def checks(args):
	"""All 30 checks, in the order of the list; the BIOS ones are built with args.emulator and args.bios_dir as
	given (main() decides whether to run them)."""
	B = args.build
	CC = args.cc
	emu = ["--emulator", args.emulator, "--bios", "us", "--bios-dir", str(args.bios_dir)]
	return [
		# #44: every public symbol of the installed headers documented, no broken reference (sdk/docs/build.py, the
		# site's own Doxyfile); its control: an undocumented function, a broken reference and a header with no @file
		# must fail, their documented twin pass.
		Check("docs --check (#44)", [PY, "sdk/docs/build.py", "--check", "--out", f"{B}/docs"]),
		Check("docs --control (#44)", [PY, "sdk/docs/build.py", "--control", "--out", f"{B}/docs"]),
		# #40: what a program of the last release would no longer find is named in CHANGELOG.md; its control: one change
		# of each kind. It reads the release's tag (sdk.yml fetches the tags).
		Check("api_changes (#40)", [PY, "sdk/tests/api_changes.py", "--out", f"{B}/api"]),
		Check("api_changes --control (#40)", [PY, "sdk/tests/api_changes.py", "--control", "--out", f"{B}/api"]),
		# #41: every C example of the public headers and the pages compiled with sh2eb-elf-gcc; its control: a function
		# that doesn't exist, an argument too many, an undeclared variable, a wrong field and a variable nobody set
		# must fail.
		Check("doc_examples (#41)", [PY, "sdk/tests/doc_examples.py", "--out", f"{B}/doc-examples"]),
		Check("doc_examples --control (#41)", [PY, "sdk/tests/doc_examples.py", "--control", "--out",
			f"{B}/doc-examples"]),
		# #27: gamemath on this machine gives the SH-2's words, and EMBER TIDE plays; its control: a rounded fix16_mul.
		# The comparison with the emulator's work RAM (--sdk) is the next one, with a BIOS.
		Check("host (#27)", [PY, "sdk/tests/host.py", "--host-tools", f"{B}/tools", "--cc", CC, "--control"]),
		Check("host --sdk (#27)", [PY, "sdk/tests/host.py", "--host-tools", f"{B}/tools", "--cc", CC,
			"--sdk", f"{B}/sdk", "--control"] + emu, needs_bios=True),
		Check("sgl_names", [PY, "sdk/tests/sgl_names.py", f"{B}/sdk"]),
		Check("sgl_list --cc", [PY, "sdk/tests/sgl_list.py", "--cc", CC]),
		Check("sgl_list --cc controls", [PY, "sdk/tests/sgl_list.py", "--cc", CC, "--controls"]),
		Check("sgl_registers --cc", [PY, "sdk/tests/sgl_registers.py", "--cc", CC]),
		Check("sgl_registers --cc controls", [PY, "sdk/tests/sgl_registers.py", "--cc", CC, "--controls"]),
		# #964: libmic3d's cut of a face with corners far from the eye, on render.c's text; its control: the cut
		# without the far test, as it was, must fail.
		Check("mic3d_clip (#964)", [PY, "sdk/tests/mic3d_clip.py", "--cc", CC]),
		Check("mic3d_clip --control", [PY, "sdk/tests/mic3d_clip.py", "--cc", CC, "--control"]),
		Check("gen_interface --check", [PY, "sdk/janus/libsgl/gen_interface.py", "--check"]),
		Check("gen_sine --check", [PY, "sdk/janus/libsgl/gen_sine.py", "--check"]),
		Check("gen_first_state_base --check", [PY, "sdk/janus/libjanus/kernel/sys/gen_first_state_base.py",
			"--check"]),
		Check("sh1 check", [PY, "sdk/toolchain/sh1/check.py"]),
		Check("sgl_list native", [PY, "sdk/tests/sgl_list.py", f"{B}/sdk"] + emu, needs_bios=True),
		Check("sgl_list native --wrong", [PY, "sdk/tests/sgl_list.py", f"{B}/sdk", "--wrong"] + emu, needs_bios=True),
		Check("sgl_system", [PY, "sdk/tests/sgl_system.py", f"{B}/sdk"] + emu, needs_bios=True),
		Check("sgl_system --control twice",
			[PY, "sdk/tests/sgl_system.py", f"{B}/sdk", "--control", "twice"] + emu,
			judge=lambda code, out: code == 1 and "FAIL 4 parts" in out and out.count("times, at [") >= 4,
			needs_bios=True),
		Check("sgl_system --control empty",
			[PY, "sdk/tests/sgl_system.py", f"{B}/sdk", "--control", "empty"] + emu,
			judge=lambda code, out: code == 1 and "FAIL 4 parts" in out and out.count("region at 60040") >= 4,
			needs_bios=True),
		Check("sgl_system --control whole",
			[PY, "sdk/tests/sgl_system.py", f"{B}/sdk", "--control", "whole"] + emu,
			judge=lambda code, out: code != 0 and "FAIL" in out,
			needs_bios=True),
		Check("sgl_system --control word",
			[PY, "sdk/tests/sgl_system.py", f"{B}/sdk", "--control", "word"] + emu,
			judge=lambda code, out: code == 1 and "FAIL 1 parts" in out and "CMDXA" in out,
			needs_bios=True),
		Check("sgl_events (#16)", [PY, "sdk/tests/sgl_events.py", f"{B}/sdk"] + emu, needs_bios=True),
		Check("sgl_math (#256)", [PY, "sdk/tests/sgl_math.py", f"{B}/sdk"] + emu,
			judge=lambda code, out: code == 1 and "FAIL 7 of 30" in out and
				{l.split(":")[0][5:].strip() for l in out.splitlines() if l.startswith("DIFF ")} == SGL_MATH_KNOWN,
			needs_bios=True),
		# cheviman/saturn-chevoz#261: a sample's test from a recording. pong.py plays pong_replay.jsonl, the script's match
		# recorded by chevoz_headless --record, and judges it by its model of the rules; replay_check.py is a project's
		# test of the same recording, the hashes at the frames pong.py judged; its control, START one frame later,
		# must fail at 1084, the first frame START changes.
		Check("pong --replay (saturn-chevoz#261)", [PY, "sdk/tests/game2d/pong.py", f"{B}/sdk/samples/pong/pong.cue",
			"--replay", "sdk/tests/game2d/pong_replay.jsonl"] + emu, needs_bios=True),
		Check("replay_check pong (saturn-chevoz#261)", [PY, "sdk/tests/replay_check.py",
			f"{B}/sdk/samples/pong/pong.cue", "sdk/tests/game2d/pong_replay.jsonl",
			"sdk/tests/game2d/pong_replay.hashes"] + emu, needs_bios=True),
		Check("replay_check pong --control moved (saturn-chevoz#261)", [PY, "sdk/tests/replay_check.py",
			f"{B}/sdk/samples/pong/pong.cue", "sdk/tests/game2d/pong_replay_moved.jsonl",
			"sdk/tests/game2d/pong_replay.hashes", "--expect-fail", "frame 1084:"] + emu, needs_bios=True),
		# #658, #860, #52: a project janus new makes from the install passes janus check, and its controls fail.
		Check("janus_check (#658)", [PY, "sdk/tests/janus_check.py", str(args.install), str(emulator_ini(args))],
			needs_bios=True, needs_install=True),
	]


def emulator_ini(args):
	"""Where main() writes the emulator.ini janus check reads (janus check has no --bios-dir)."""
	return ROOT / args.build / "ci-logs" / "emulator.ini"


def run_check(check, logs, timeout):
	"""Runs one check, writes its stdout+stderr to the log, prints the verdict and the tail of the log on a FAIL.
	Returns (ok, seconds)."""
	print(f"run  {check.name}", flush=True)
	slug = re.sub(r"[^A-Za-z0-9]+", "_", check.name).strip("_")
	log = logs / f"{slug}.log"
	start = time.monotonic()
	try:
		with open(log, "w", encoding="utf-8", errors="replace") as f:
			done = subprocess.run(check.argv, cwd=ROOT, stdout=f, stderr=subprocess.STDOUT,
				stdin=subprocess.DEVNULL, timeout=timeout)
		code = done.returncode
		out = log.read_text(encoding="utf-8", errors="replace")
	except subprocess.TimeoutExpired:
		code, out = -1, "timeout"
	seconds = time.monotonic() - start
	ok = check.judge(code, out)
	verdict = "ok" if ok else "FAIL"
	print(f"{verdict:4} {check.name} ({seconds:.0f} s)", flush=True)
	if not ok:
		tail = out.splitlines()[-15:]
		for line in tail:
			print(f"    {line}", flush=True)
	return ok, seconds


def summary(rows, not_run, total_seconds):
	"""The Markdown table of GITHUB_STEP_SUMMARY when the environment has it, and the totals line."""
	n_ok = sum(1 for _, ok, _ in rows if ok)
	n_fail = len(rows) - n_ok
	n_not = len(not_run)
	print(f"ci_checks: {n_ok} ok, {n_fail} FAIL, {n_not} not run, {total_seconds:.0f} s", flush=True)
	path = os.environ.get("GITHUB_STEP_SUMMARY")
	if not path:
		return
	lines = ["| check | verdict | seconds |", "| --- | --- | --- |"]
	for (check, ok, seconds) in rows:
		lines.append(f"| {check.name} | {'ok' if ok else 'FAIL'} | {seconds:.0f} |")
	if not_run:
		lines.append("")
		lines.append("**Not run**")
		for name, reason in not_run:
			lines.append(f"- **{name}**: {reason}")
	with open(path, "a", encoding="utf-8") as f:
		f.write("\n".join(lines) + "\n")


def main():
	parser = argparse.ArgumentParser(description="The SDK's CI checks, each judged the way the round joins judge it.")
	parser.add_argument("--build", default="build", help="root of the builds (default build)")
	parser.add_argument("--cc", default="gcc", help="host C compiler for the --cc forms (default gcc)")
	parser.add_argument("--bios-dir", help="a folder with the BIOS files; only when given, the BIOS checks run")
	parser.add_argument("--emulator", help="the native emulator (default <build>/emu/chevoz_headless)")
	parser.add_argument("--install", help="an installed Janus of this machine; only when given, janus_check runs (#876)")
	parser.add_argument("--only", help="run only the checks whose name matches this regex")
	parser.add_argument("--timeout", type=int, default=7200, help="seconds per check (default 7200)")
	parser.add_argument("--not-run", action="append", default=[], metavar="NAME=REASON",
		help="an extra line printed as NOT RUN with that reason (repeatable)")
	args = parser.parse_args()

	if args.emulator is None:
		args.emulator = str(ROOT / args.build / "emu" / "chevoz_headless")
		if os.name == "nt":
			args.emulator += ".exe"

	all_checks = checks(args)
	if args.only:
		pattern = re.compile(args.only)
		all_checks = [c for c in all_checks if pattern.search(c.name)]

	logs = ROOT / args.build / "ci-logs"
	logs.mkdir(parents=True, exist_ok=True)
	if args.bios_dir is not None:
		emulator_ini(args).write_text("[emulator]\nuse = native\nnative = %s\n[bios]\ndefault = us\ndir = %s\n" % (
			Path(args.emulator).resolve().as_posix(), Path(args.bios_dir).resolve().as_posix()), encoding="utf-8")

	start = time.monotonic()
	rows = []
	not_run = []
	for check in all_checks:
		if check.not_run(args) is not None:
			not_run.append((check.name, check.not_run(args)))
			continue
		ok, seconds = run_check(check, logs, args.timeout)
		rows.append((check, ok, seconds))

	for check in all_checks:
		if check.not_run(args) is not None:
			print(f"NOT RUN {check.name}: {check.not_run(args)}", flush=True)
	for name, reason in NOT_IN_CI:
		print(f"NOT RUN {name}: {reason}", flush=True)
		not_run.append((name, reason))
	for entry in args.not_run:
		name, _, reason = entry.partition("=")
		print(f"NOT RUN {name}: {reason}", flush=True)
		not_run.append((name, reason))

	summary(rows, not_run, time.monotonic() - start)
	return 1 if any(not ok for _, ok, _ in rows) else 0


if __name__ == "__main__":
	sys.exit(main())