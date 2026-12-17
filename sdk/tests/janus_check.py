#!/usr/bin/env python3
"""
Name:         janus_check.py
Description:  janus check on a project made by an installed Janus's janus new (#658): the fresh project passes;
              the control, the same project with one line of its text changed, fails, and the frame and the picture
              it writes show the difference; janus check --accept takes that frame, and the project passes again.
              Before the check, the project must hold the template's agent skill, byte for byte (#52). With its
              check/expected.png taken away, the check must still run, write the frame and fail with "no expected
              frame yet", and --accept must take that frame, the template's dot for dot (#860).
Version:      0.3.0
Created:      12-12-2026
Modified:     17-12-2026 (0.3.0: a project with no expected frame yet, #860; 0.2.0: the project's agent skill, #52), 16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              12-12-2026
Author:       Sebastian Toyos

The reference is the template's check/expected.png, hello's frame after 1380 frames (docs/decisions.md, #658). The
control changes hello's first line, "Hello, world!", to "Hello, Saturn!": the pixels that differ are those of the
text's row, and the written diff.png has them in magenta and nothing else.

    py sdk/tests/janus_check.py <installed Janus> <emulator.ini> [--keep <folder>]

The emulator.ini is janus check's (the template's CMakeLists.txt): [emulator] native and [bios], absolute paths or
relative to the file. CMAKE in the environment picks the cmake to run (default: the one on PATH).
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import buildlog
import framecheck
import skill_check

# hello's text rows (sdk/samples/hello/expected.json): the first line is the 8 rows from y = 96.
TEXT_ROW_TOP = 96
TEXT_ROW_HEIGHT = 8
OLD_LINE = '"Hello, world!"'
NEW_LINE = '"Hello, Saturn!"'
# fc_diff_picture's mark (tools/frame/framecheck.c).
DIFF_MARK = (255, 0, 255)


def run(cmd, cwd):
	return subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)


def main():
	args = sys.argv[1:]
	keep = None
	if "--keep" in args:
		i = args.index("--keep")
		if i + 1 >= len(args):
			print("--keep needs a folder")
			return 2
		keep = Path(args[i + 1]).resolve()
		del args[i:i + 2]
	if len(args) != 2:
		print(f"usage: {sys.argv[0]} <installed Janus> <emulator.ini> [--keep <folder>]")
		return 2

	prefix = Path(args[0]).resolve()
	ini = Path(args[1]).resolve()
	janus = prefix / "bin" / ("janus.exe" if os.name == "nt" else "janus")
	cmake = os.environ.get("CMAKE", "cmake")
	for path in (janus, ini):
		if not path.is_file():
			print(f"not found: {path}")
			return 1

	base = keep if keep else Path(tempfile.mkdtemp(prefix="janus-check-"))
	base.mkdir(parents=True, exist_ok=True)
	project = base / "newgame"
	if project.exists():
		print(f"{project} already exists")
		return 1
	check = [str(janus), "check", "--config", str(ini)]
	try:
		for cmd, cwd in (([str(janus), "new", str(project)], base),
				([cmake, "--preset", "saturn"], project),
				([cmake, "--build", "--preset", "saturn"], project)):
			r = run(cmd, cwd)
			if r.returncode:
				print(buildlog.command_failure(cmd, r))
				return 1

		# The agent skill (#52), as the repository's template holds it: the package's install carried it.
		errors = skill_check.project_errors(project)
		if errors:
			print(f"FAIL: the project's agent skill: {'; '.join(errors[:5])}")
			return 1
		print("janus_check: the project holds the template's agent skill, byte for byte")

		# The fresh project passes.
		r = run(check, project)
		if r.returncode != 0 or "PASS" not in r.stdout:
			print("FAIL: a fresh project does not pass janus check")
			print(buildlog.command_failure(check, r))
			return 1
		print("janus_check: the fresh project passes")

		# A project's first check, with no expected frame yet (#860): it runs, writes the frame and fails naming it;
		# --accept takes that frame, which must be the template's, hello's frame (the reference), dot for dot.
		expected_png = project / "check" / "expected.png"
		frame = project / "build" / "check" / "frame.png"
		w, h, template_frame = framecheck.read_rgba(expected_png)
		expected_png.unlink()
		frame.unlink(missing_ok=True)
		r = run(check, project)
		if r.returncode != 1 or not re.search(r"^FAIL: no expected frame yet: look at .+ and --accept", r.stdout, re.M) \
				or not frame.is_file():
			print("FAIL: with no check/expected.png, janus check does not run, write build/check/frame.png and fail "
				"with \"no expected frame yet: look at ... and --accept\"")
			print(buildlog.command_failure(check, r))
			return 1
		print("janus_check: with no expected.png the check runs, writes the frame and says there is no expected one yet")
		cmd = check + ["--accept"]
		r = run(cmd, project)
		if r.returncode != 0 or not expected_png.is_file() or expected_png.read_bytes() != frame.read_bytes():
			print("FAIL: --accept did not write the first frame as check/expected.png")
			print(buildlog.command_failure(cmd, r))
			return 1
		fw, fh, accepted = framecheck.read_rgba(expected_png)
		differ = (fw, fh) != (w, h) or any(
			template_frame[i + 3] and any((accepted[i + c] >> 3) != (template_frame[i + c] >> 3) for c in range(3))
			for i in range(0, w * h * 4, 4))
		if differ:
			print("FAIL: the frame --accept took is not the template's expected frame")
			return 1
		print("janus_check: --accept takes the first frame, the template's dot for dot")

		# The control: one line of its text changed fails, and what it writes shows where.
		main_c = project / "main.c"
		text = main_c.read_text(encoding="utf-8")
		if text.count(OLD_LINE) != 1:
			print(f"FAIL: main.c has no single {OLD_LINE}: the template's program changed, change this test with it")
			return 1
		main_c.write_text(text.replace(OLD_LINE, NEW_LINE), encoding="utf-8", newline="\n")
		cmd = [cmake, "--build", "--preset", "saturn"]
		r = run(cmd, project)
		if r.returncode:
			print(buildlog.command_failure(cmd, r))
			return 1
		r = run(check, project)
		m = re.search(r"^FAIL: (\d+) pixels differ", r.stdout, re.M)
		if r.returncode != 1 or not m:
			print("FAIL: the changed project does not fail janus check")
			print(buildlog.command_failure(check, r))
			return 1
		count = int(m.group(1))
		diff = project / "build" / "check" / "diff.png"
		w, h, got = framecheck.read_rgba(frame)
		dw, dh, marks = framecheck.read_rgba(diff)
		_, _, want = framecheck.read_rgba(project / "check" / "expected.png")
		if (dw, dh) != (w, h):
			print(f"FAIL: diff.png is {dw}x{dh}, the frame {w}x{h}")
			return 1
		marked = changed = outside = 0
		for y in range(h):
			for x in range(w):
				i = (y * w + x) * 4
				is_mark = tuple(marks[i:i + 3]) == DIFF_MARK
				differs = any((got[i + c] >> 3) != (want[i + c] >> 3) for c in range(3))
				marked += is_mark
				changed += differs
				if (is_mark or differs) and not TEXT_ROW_TOP <= y < TEXT_ROW_TOP + TEXT_ROW_HEIGHT:
					outside += 1
				if is_mark != differs:
					print(f"FAIL: diff.png at ({x},{y}) {'marks' if is_mark else 'does not mark'} a pixel that "
						f"{'does not differ' if not differs else 'differs'}")
					return 1
		if not (count == marked == changed) or count == 0 or outside:
			print(f"FAIL: janus check says {count} pixels, diff.png marks {marked}, the frames differ in {changed}, "
				f"{outside} of them outside the text's row")
			return 1
		print(f"janus_check: the changed line fails, {count} pixels, all in the text's row and marked in diff.png")

		# --accept takes the frame looked at, and the project passes again.
		for cmd in (check + ["--accept"], check):
			r = run(cmd, project)
			if r.returncode != 0:
				print(buildlog.command_failure(cmd, r))
				return 1
		if (project / "check" / "expected.png").read_bytes() != frame.read_bytes():
			print("FAIL: --accept did not write the checked frame as check/expected.png")
			return 1
		print("janus_check: janus check --accept, and the changed project passes")
		return 0
	finally:
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
