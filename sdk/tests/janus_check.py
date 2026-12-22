#!/usr/bin/env python3
"""
Name:         janus_check.py
Description:  janus check on a project made by an installed Janus's janus new (#658): the fresh project passes;
              the control, the same project with one line of its text changed, fails, and the frame and the picture
              it writes show the difference; janus check --accept takes that frame, and the project passes again.
              Before the check, the project must hold the template's agent skill, byte for byte (#52). With its
              check/expected.png taken away, the check must still run, write the frame and fail with "no expected
              frame yet", and --accept must take that frame, the template's dot for dot (#860).
Version:      0.4.0
Created:      12-12-2026
Modified:     21-12-2026 (0.4.0: janus new --2d's project, its sprite against its PNG, #20), 17-12-2026 (0.3.0: a project with no expected frame yet, #860; 0.2.0: the project's agent skill, #52), 16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              12-12-2026
Author:       Sebastian Toyos

The reference is the template's check/expected.png, hello's frame after 1380 frames (docs/decisions.md, #658). The
control changes hello's first line, "Hello, world!", to "Hello, Saturn!": the pixels that differ are those of the
text's row, and the written diff.png has them in magenta and nothing else.

janus new --2d's project (#20) is checked too: it passes janus check, and since its expected.png is a frame of the
emulator's, its sprite is compared with player.png itself: the first picture's dots at the screen's middle, where
main.c puts it. With the pad's left held, one of the four pictures must be there turned over, as many dots to the left
as fields it was held. The control, main.c's sprite a dot to the right, fails both.

    py sdk/tests/janus_check.py <installed Janus> <emulator.ini> [--keep <folder>]

The emulator.ini is janus check's (the template's CMakeLists.txt): [emulator] native and [bios], absolute paths or
relative to the file. CMAKE in the environment picks the cmake to run (default: the one on PATH).
"""

import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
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

# main.c of janus new --2d (sdk/template-2d): its screen, its sheet's pictures and the dots it moves a frame.
SCREEN_2D = (320, 224)
PICTURE_2D = (32, 24)
SPEED_2D = 2
X_2D = "int x = (GAME_WIDTH - moth.width) / 2;"
X_2D_CONTROL = "int x = (GAME_WIDTH - moth.width) / 2 + 1;"
# The input run: left held from this frame to the end. pad1a is the pad's first byte, 0 where a button is down, and
# left its bit 6 (SMPC User's Manual, ST-169-R1, the standard pad's data).
HELD_FROM = 1300
HELD_FRAMES = 40
PAD_LEFT = 0xFF & ~(1 << 6)
# Frames between a step of the input and the frame that shows it: the pad's read, the draw and the frame's change.
LATENCY_MAX = 4


def run(cmd, cwd):
	return subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)



def sprite_at(frame, sheet, picture, x, y, mirrored):
	"""Whether the frame has the sheet's picture with its top left dot at (x, y): each of its solid dots, in the
	Saturn's 5 bits a colour."""
	(fw, _fh, dots), (sw, _sh, source) = frame, sheet
	pw, ph = PICTURE_2D
	for row in range(ph):
		for col in range(pw):
			s = (row * sw + picture * pw + (pw - 1 - col if mirrored else col)) * 4
			f = ((y + row) * fw + x + col) * 4
			if source[s + 3] and any(source[s + c] >> 3 != dots[f + c] >> 3 for c in range(3)):
				return False
	return True


def check_2d(janus, ini, cmake, base):
	"""janus new --2d's project: what is wrong with it, or None."""
	project = base / "newgame2d"
	check = [str(janus), "check", "--config", str(ini)]
	build = [cmake, "--build", "--preset", "saturn"]
	for cmd, cwd in (([str(janus), "new", str(project), "--2d"], base), ([cmake, "--preset", "saturn"], project),
			(build, project)):
		r = run(cmd, cwd)
		if r.returncode:
			return buildlog.command_failure(cmd, r)
	errors = skill_check.project_errors(project)
	if errors:
		return f"the 2D project's agent skill: {'; '.join(errors[:5])}"
	r = run(check, project)
	if r.returncode != 0 or "PASS" not in r.stdout:
		return "a fresh 2D project does not pass janus check\n" + buildlog.command_failure(check, r)

	sheet = framecheck.read_rgba(project / "player.png")
	middle = tuple((SCREEN_2D[i] - PICTURE_2D[i]) // 2 for i in range(2))
	shown = project / "build" / "check" / "frame.png"
	frame = framecheck.read_rgba(shown)
	if frame[:2] != SCREEN_2D or not sprite_at(frame, sheet, 0, *middle, False):
		return f"the 2D project's frame doesn't have player.png's first picture at {middle}"
	print(f"janus_check: --2d's fresh project passes, and shows player.png's first picture at {middle}")

	# The pad.
	steps = project / "build" / "left.json"
	steps.write_text(json.dumps([{"frame": HELD_FROM, "set": {"peripheral1": "pad", "pad1a": PAD_LEFT, "pad1b": 0xFF}}]))
	moved = project / "build" / "left.png"
	cmd = [str(janus), "run", "--config", str(ini), "--frames", str(HELD_FROM + HELD_FRAMES), "--png", str(moved),
		"--input", str(steps)]
	r = run(cmd, project)
	if r.returncode:
		return buildlog.command_failure(cmd, r)
	frame = framecheck.read_rgba(moved)
	found = [middle[0] - x for x in range(middle[0] + 1) for picture in range(sheet[0] // PICTURE_2D[0])
		if sprite_at(frame, sheet, picture, x, middle[1], True)]
	least, most = (HELD_FRAMES - LATENCY_MAX) * SPEED_2D, HELD_FRAMES * SPEED_2D
	if len(set(found)) != 1 or not least <= found[0] <= most:
		return f"with left held {HELD_FRAMES} frames the sprite is turned over {found} dots left, not {least} to {most}"
	print(f"janus_check: left held {HELD_FRAMES} frames moves it {found[0]} dots, turned over")

	# The control.
	main_c = project / "main.c"
	text = main_c.read_text(encoding="utf-8")
	if text.count(X_2D) != 1:
		return f"--2d's main.c has no single {X_2D}: the template changed, change this test with it"
	main_c.write_text(text.replace(X_2D, X_2D_CONTROL), encoding="utf-8", newline="\n")
	r = run(build, project)
	if r.returncode:
		return buildlog.command_failure(build, r)
	r = run(check, project)
	if r.returncode != 1 or sprite_at(framecheck.read_rgba(shown), sheet, 0, *middle, False):
		return "control: the sprite a dot to the right passes\n" + buildlog.command_failure(check, r)
	print("janus_check: control, the sprite a dot to the right: janus check and the comparison with player.png fail")
	return None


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
	# --2d's project beside the other: they share nothing but the installed Janus, which both only read.
	pool = ThreadPoolExecutor(1)
	second = pool.submit(check_2d, janus, ini, cmake, base)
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

		problem = second.result()
		if problem:
			print(f"FAIL: {problem}")
			return 1
		return 0
	finally:
		pool.shutdown()
		if not keep:
			shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
	sys.exit(main())
