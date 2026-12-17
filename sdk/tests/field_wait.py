"""
Name:         field_wait.py
Description:  vdp2_tvmd_vblank_in_next_wait with the display off (#416): builds
              sdk/tests/field_wait from a reference build of the sdk (Release, LTO, as the SDK builds a
              program), runs its disc and its control with --sci-out, and checks that the wait counts the
              fields with the display on and off, and that the control (old code) waits for no field.
Version:      0.2.1
Created:      03-12-2026
Modified:     16-12-2026 (0.2.1: frames counted from power on with the console drive's boot, #832),
              09-12-2026 (0.2.0: the runs stop on the program's last line, --sci-until, #621; the tree's Janus, #622)
Author:       Sebastian Toyos

The disc's wait is vdp2_tvmd_vblank_in_next_wait. With the display on, TVSTAT's VBLANK alternates; with the
display off, it always reads 1 (ST-058-R2 TVSTAT). The disc samples both, and counts six fields with the
display on and off. The control defines FIELD_WAIT_CONTROL, so its wait is the old code: with the display
off it waits for no field.

    py sdk/tests/field_wait.py <reference build of the sdk> [--emulator ...]
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import buildtree
import framecheck
import sci_project
from sci_out import parse_sci_out, read_cache

# SDK discs reach their program near frame 855; the waits are short.
FRAMES = 1680
# The program's last line on the SCI, its main's printf("done\n") before it loops: the runs stop at the end of
# the frame it went out in, FRAMES only the cap (#621).
LAST_LINE = "done"

# Six NTSC fields at phi/8 in 320 mode (the figure the issue #416 gives; about 56,150 a field).
FIELD_TICKS_6 = 336900

# 1 %
TOLERANCE = 3400

DISC = "field_wait"
CONTROL = "field_wait_control"


def run_disc(run, out, base, disc):
	"""The master's text of one disc, or None and a reason."""
	cue = out / f"{disc}.cue"
	if not cue.is_file():
		return None, f"{cue} not found"
	out_file = base / f"{disc}-sci-out.txt"
	cmd = [str(run.path), str(cue), str(FRAMES), run.bios, "--sci-out", str(out_file),
		*sci_project.until_args(run, LAST_LINE)]
	r = subprocess.run(cmd, capture_output=True, text=True)
	if r.returncode != 0:
		return None, f"exit {r.returncode}\n{r.stderr[-2000:]}"
	try:
		sci = parse_sci_out(out_file)
	except (ValueError, OSError) as e:
		return None, str(e)
	text = bytes(b for (_frame, cpu, _cycle, b) in sci if cpu == "master").decode("ascii", errors="replace")
	if LAST_LINE not in text.splitlines():
		return None, f"the program did not reach its end\n{text[-200:]}"
	return text, None


def parse_samples(text, name):
	for line in text.splitlines():
		m = re.match(rf"samples\s+{name}\s+(\d+)\s+(\d+)\s+(\d+)\s+(\d+)\s+(\d+)\s+(\d+)", line)
		if m:
			return int(m.group(1)), int(m.group(2)), int(m.group(3)), int(m.group(4)), int(m.group(5)), int(m.group(6))
	return None


def parse_wait(text):
	for line in text.splitlines():
		m = re.match(r"wait\s+(\d+)\s+(\d+)", line)
		if m:
			return int(m.group(1)), int(m.group(2))
	return None


def main():
	parser = argparse.ArgumentParser(description="vdp2_tvmd_vblank_in_next_wait with the display off (#416).")
	parser.add_argument("reference", help="the reference build of the sdk (its CMakeCache.txt)")
	parser.add_argument("--keep", metavar="FOLDER", help="run in this folder and keep it")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()

	keep = Path(args.keep).resolve() if args.keep else None
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(f"field_wait.py: {e}")
		return 2
	print(f"emulator: {run}")

	if run.kind != "native":
		print("field_wait.py: --sci-out is the native emulator's (chevoz_headless, #149); htmlsaturn stays as "
			"it is", file=sys.stderr)
		return 2

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-field_wait-"))
	base.mkdir(parents=True, exist_ok=True)
	try:
		build = Path(args.reference).resolve()
		cache = build / "CMakeCache.txt"
		if not cache.is_file():
			print(f"not found: {cache}")
			return 1
		entries = read_cache(cache)

		for name in ("CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "CMAKE_GENERATOR"):
			if not entries.get(name):
				print(f"FAIL: {name} not in CMakeCache.txt")
				return 1
		sdk = Path(entries["CMAKE_HOME_DIRECTORY"])
		project = Path(__file__).resolve().parent / "field_wait"
		print(f"sdk: {sdk}")

		cmake = os.environ.get("CMAKE") or entries.get("CMAKE_COMMAND") or "cmake"
		out = base / "build"

		# The project builds only its discs: not the sdk's samples nor its tests.
		configure = [cmake, "-S", str(project), "-B", str(out),
			"-G", entries["CMAKE_GENERATOR"],
			"--toolchain", entries["CMAKE_TOOLCHAIN_FILE"],
			f"-DSATURN_SDK={sdk.as_posix()}",
			"-DSATURN_BUILD_SAMPLES=OFF",
			"-DSATURN_BUILD_TESTS=OFF"]
		for name in ("CMAKE_MAKE_PROGRAM", "CMAKE_BUILD_TYPE", "SATURN_HOST_TOOLS", "SATURN_TOOLCHAIN", "LIBYAUL_IP_DIR"):
			if entries.get(name):
				configure.append(f"-D{name}={entries[name]}")
		# The reference tree's Janus, built once per tree, unless these options change it (#622).
		configure += buildtree.janus_args(entries["CMAKE_CACHEFILE_DIR"], configure)

		r = subprocess.run(configure, capture_output=True, text=True)
		if r.returncode:
			print(buildlog.command_failure(configure, r))
			return 1

		for disc in (DISC, CONTROL):
			cmd = [cmake, "--build", str(out), "--target", f"{disc}_disc"]
			r = subprocess.run(cmd, capture_output=True, text=True)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		failed = 0

		# Disc
		text, reason = run_disc(run, out, base, DISC)
		if text is None:
			print(f"FAIL {DISC}: {reason}")
			failed += 1
		else:
			samples_off = parse_samples(text, "off")
			samples_on = parse_samples(text, "on")
			wait = parse_wait(text)

			if samples_off is None:
				print(f"FAIL {DISC}: no samples off line\n{text.splitlines()[0] if text.splitlines() else ''}")
				failed += 1
			elif samples_on is None:
				print(f"FAIL {DISC}: no samples on line\n{text.splitlines()[0] if text.splitlines() else ''}")
				failed += 1
			elif wait is None:
				print(f"FAIL {DISC}: no wait line\n{text.splitlines()[0] if text.splitlines() else ''}")
				failed += 1
			else:
				vblank_off, samples_off_n, vcnt_min_off, vcnt_max_off, wraps_off, blank_lines_off = samples_off
				vblank_on, samples_on_n, vcnt_min_on, vcnt_max_on, wraps_on, blank_lines_on = samples_on
				on_ticks, off_ticks = wait

				# 1. samples off: vblank == samples
				if vblank_off == samples_off_n:
					print(f"ok   {DISC}: samples off: vblank {vblank_off} == samples {samples_off_n} (DISP 0 TVSTAT's VBLANK always reads 1)")
				else:
					print(f"FAIL {DISC}: samples off: vblank {vblank_off} != samples {samples_off_n}")
					failed += 1

				# 2. samples on: 0 < vblank < samples // 2
				if 0 < vblank_on < samples_on_n // 2:
					print(f"ok   {DISC}: samples on: 0 < vblank {vblank_on} < samples // 2 ({samples_on_n // 2})")
				else:
					print(f"FAIL {DISC}: samples on: vblank {vblank_on}, samples {samples_on_n}")
					failed += 1

				# 3. samples off: wraps >= 1 and 0 < blank_lines < samples // 2 and vcnt_min < 224 <= vcnt_max
				if wraps_off >= 1 and 0 < blank_lines_off < samples_off_n // 2 and vcnt_min_off < 224 <= vcnt_max_off:
					print(f"ok   {DISC}: samples off: wraps {wraps_off} >= 1, 0 < blank_lines {blank_lines_off} < samples // 2 "
						f"({samples_off_n // 2}), vcnt_min {vcnt_min_off} < 224 <= vcnt_max {vcnt_max_off}")
				else:
					print(f"FAIL {DISC}: samples off: wraps {wraps_off}, blank_lines {blank_lines_off}, vcnt_min {vcnt_min_off}, "
						f"vcnt_max {vcnt_max_off}, samples {samples_off_n}")
					failed += 1

				# 4. abs(on_ticks - FIELD_TICKS_6) <= TOLERANCE
				if abs(on_ticks - FIELD_TICKS_6) <= TOLERANCE:
					print(f"ok   {DISC}: wait on: {on_ticks} ticks, {FIELD_TICKS_6} +- {TOLERANCE}")
				else:
					print(f"FAIL {DISC}: wait on: {on_ticks} ticks, {FIELD_TICKS_6} +- {TOLERANCE}")
					failed += 1

				# 5. abs(off_ticks - on_ticks) <= TOLERANCE
				if abs(off_ticks - on_ticks) <= TOLERANCE:
					print(f"ok   {DISC}: wait off: {off_ticks} ticks, on {on_ticks} +- {TOLERANCE}")
				else:
					print(f"FAIL {DISC}: wait off: {off_ticks} ticks, on {on_ticks} +- {TOLERANCE}")
					failed += 1

		# Control
		text, reason = run_disc(run, out, base, CONTROL)
		if text is None:
			print(f"FAIL {CONTROL}: {reason}")
			failed += 1
		else:
			wait = parse_wait(text)
			if wait is None:
				print(f"FAIL {CONTROL}: no wait line\n{text.splitlines()[0] if text.splitlines() else ''}")
				failed += 1
			else:
				on_ticks, off_ticks = wait
				if off_ticks < FIELD_TICKS_6 // 12 and abs(on_ticks - FIELD_TICKS_6) <= TOLERANCE:
					print(f"ok   {CONTROL}: off {off_ticks} < {FIELD_TICKS_6 // 12} (no field), on {on_ticks} within "
						f"{FIELD_TICKS_6} +- {TOLERANCE}")
				else:
					print(f"FAIL {CONTROL}: off {off_ticks}, on {on_ticks}")
					failed += 1

		if failed:
			print(f"FAIL {failed} checks")
			return 1
		print("ok")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
