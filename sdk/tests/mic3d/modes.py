# Name:         modes.py
# Description:  libmic3d in every display mode (#111). Runs mic3d.py on each mode disc of scene.h's scene_mode_cases
#               and on the orthographic ones of scene_mode_ortho_modes, and prints a table of the modes; then the disc
#               that sets its mode after some frames in another, which must leave what that mode's own disc leaves
#               (split.py's compare); then the controls: what libmic3d must refuse, each stopping on the assert that
#               names it. --control checks the test itself, with no disc's own help: a mode's dump checked as
#               another's must fail naming the system clip, and the frame of a double-density mode with the lines of
#               one field blanked must fail in a face's region on a line of that field and in none of the other's.
#
#               The modes run in threads, a mode's discs a piece, each disc in its own folder, and print in the
#               modes' order; then the late disc and the controls, each a piece too (#612).
#
#                   py sdk/tests/mic3d/modes.py <build>/tests/mic3d [--mode N] [--control] [--jobs N] [emulator options]
# Version:      0.2.1
# Created:      30-11-2026
# Modified:     12-12-2026 (0.2.1: the blanked-field control checks its frame with janus framecheck, #658), 09-12-2026 (0.2.0: the modes, the late disc and the controls in threads, --jobs, #612)
# Author:       Sebastian Toyos

import argparse
import copy
import io
import json
import os
import pathlib
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import chipcheck
import framecheck
import pieces

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mic3d
import split

HERE = pathlib.Path(__file__).resolve().parent
# The controls, scene.h's SCENE_MODE_CONTROL_*: what each asks for, its mode's define and what its assert must say
# (libmic3d's display.c).
CONTROLS = {
	1: ("Gouraud shading with 8 bits a dot", "MODE_CONTROL_BYTE_CASE", "8-bit frame buffer: Gouraud shading"),
	2: ("half-transparency with 8 bits a dot", "MODE_CONTROL_BYTE_CASE", "8-bit frame buffer: colour calculation"),
	3: ("an RGB character with 8 bits a dot", "MODE_CONTROL_BYTE_CASE", "8-bit frame buffer: the RGB colour mode"),
	4: ("an RGB colour with 8 bits a dot", "MODE_CONTROL_BYTE_CASE", "8-bit frame buffer: an RGB colour"),
	5: ("the 16-bit frame buffer at 640", "MODE_CONTROL_BYTE_CASE", "640 and 704 dots take the 8-bit frame buffer"),
	6: ("the exclusive monitor without the HDTV mode", "MODE_CONTROL_EXCLUSIVE_CASE",
		"the exclusive monitor, and no other mode, takes the VDP1's HDTV mode"),
	7: ("the rotated frame buffer", "MODE_CONTROL_ROTATED_CASE", "a rotated frame buffer isn't drawn"),
}
# The test's own control takes a double-density mode (352x448) and checks it as 352x224 too.
CONTROL_DOUBLE, CONTROL_OTHER = 8, 6
BLANK = bytes((8, 0, 0, 255))


def check_mode(args, case, ortho, cue, out):
	"""mic3d.py on one disc, its output in out/modes.log. Returns its exit code and the FAIL and known lines."""
	argv = [str(cue), "--mode-case", str(case), "--out", str(out)] + (["--mode-ortho"] if ortho else [])
	for name in ("emulator", "config", "bios", "bios_dir"):
		if getattr(args, name, None):
			argv += ["--" + name.replace("_", "-"), str(getattr(args, name))]
	text = io.StringIO()
	try:
		# This thread's output alone (#612): contextlib.redirect_stdout would take every thread's.
		with pieces.capture(text):
			code = mic3d.main(argv)
	except SystemExit as e:
		code = e.code if isinstance(e.code, int) else 2
		text.write("%s\n" % (e.code,))
	out.mkdir(parents=True, exist_ok=True)
	(out / "modes.log").write_text(text.getvalue(), encoding="utf-8")
	lines = text.getvalue().splitlines()
	kept = [l for l in lines if l.startswith(("FAIL", "known"))]
	if code != 0 and not kept:
		kept = lines[-1:]
	return code, kept


def known_summary(name, lines):
	"""A disc's known differences in a line each: the issue, and the faces (or the table) it's about. They are the
	disc's, perspective or orthographic: each is something the mode's test could not pass on."""
	faces = {}
	for line in lines:
		issue = line.rsplit("(", 1)[1].rstrip(")")
		what = line[len("known "):].split(":")[0] if not line.startswith("known frame") else (
			line[len("known frame: "):].split(":")[0].split(", ")[0])
		faces.setdefault(issue, []).append(what)
	return ["%s: known %s: %s" % (name, issue, ", ".join(sorted(set(what)))) for issue, what in faces.items()]


def run_disc(args, pal, cue, out, frames):
	"""A disc on the emulator, for the checks that don't need mic3d.py's. Returns its dump."""
	run_args = copy.copy(args)
	if pal and not args.bios:
		run_args.bios = "eur"
	run = framecheck.resolve_run(run_args)
	out.mkdir(parents=True, exist_ok=True)
	code, _, stderr = framecheck.run_emulator(run, cue, frames, out / "frame.png", None, out / "dump", extra_args=[])
	if code not in (0, 1):
		print("modes: %s on %s, exit %d\n%s" % (run.kind, cue, code, stderr))
		sys.exit(2)
	return chipcheck.read_dump("modes", out, stderr)


def check_late(args, s, build, out):
	"""mic3d_mode_late against its last mode's own disc, as split.py compares two discs' dumps."""
	dirs = []
	for name in ("mic3d_mode%d" % s["MODE_LATE"], "mic3d_mode_late"):
		where = out / ("late_" + name)
		run_disc(args, False, build / (name + ".cue"), where, mic3d.MODE_FRAMES)
		(where / "dump" / "frame.png").write_bytes((where / "frame.png").read_bytes())
		dirs.append(where / "dump")
	same, why, _, _ = split.compare_dumps(dirs[0], dirs[1], split.read_frame_time_header(HERE / "frame_time.h"))
	print("%s mic3d_mode_late (mode %d, then %d after %d frames)%s" % ("ok  " if same else "FAIL",
		s["MODE_LATE_FIRST"], s["MODE_LATE"], s["MODE_LATE_FRAMES"],
		": the same as mic3d_mode%d" % s["MODE_LATE"] if same else ": " + why))
	return same


def check_control(args, s, number, build, out):
	"""A control disc: libmic3d must have stopped on the assert that names what it asks for."""
	what, case, text = CONTROLS[number]
	mode = mic3d.scene_mode(s, s[case])
	dump = run_disc(args, mode["pal"], build / ("mic3d_mode_control%d.cue" % number), out / ("control%d" % number),
		mic3d.MODE_FRAMES)
	screen = " ".join(line.strip() for line in chipcheck.dbgio_text(dump["vdp2-vram"]) if line.strip())
	caught = "".join(text.split()) in "".join(screen.split())
	print("%s control %d, %s (%s): %s" % ("ok  " if caught else "FAIL", number, what, mic3d.mode_name(mode),
		"stopped, naming it" if caught else 'expected "%s", the screen holds: %s' % (text, screen[:160] or "nothing")))
	return caught


def test_controls(args, s, build, out):
	"""The test's own controls (--control)."""
	cue = build / ("mic3d_mode%d.cue" % CONTROL_DOUBLE)
	ok = True
	_, lines = check_mode(args, CONTROL_OTHER, False, cue, out / "test_other_mode")
	named = any("(system clip) CMDYC" in l for l in lines)
	print("%s mode %d's disc checked as mode %d: %s" % ("ok  " if named else "FAIL", CONTROL_DOUBLE, CONTROL_OTHER,
		"failed as it must, naming the system clip" if named else "no FAIL line names the system clip"))
	ok = ok and named
	where = out / "test_fields"
	code, lines = check_mode(args, CONTROL_DOUBLE, False, cue, where)
	if code != 0:
		print("FAIL mode %d must pass before its fields are blanked: %s" % (CONTROL_DOUBLE, "; ".join(lines)[:200]))
		return False
	regions = json.loads((where / "expected.json").read_text())["regions"]
	w, h, rgba = framecheck.read_rgba(str(where / "frame.png"))
	for field, name in ((0, "even"), (1, "odd")):
		blanked = bytearray(rgba)
		for y in range(field, h, 2):
			blanked[y * w * 4:(y + 1) * w * 4] = BLANK * w
		# The frame check is janus framecheck's since #658 (framecheck.py lost check_frame): the blanked frame goes
		# to it as a PNG, against the same expected.json.
		png = where / ("blanked_%s.png" % name)
		framecheck.write_rgba_png(str(png), w, h, bytes(blanked))
		proc = subprocess.run([str(framecheck.find_janus(args.config)), "framecheck", str(where / "expected.json"),
			str(png)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
		if proc.returncode not in (0, 1):
			print("FAIL janus framecheck on the %s field blanked: %s" % (name, proc.stderr.strip()[:200]))
			return False
		lines = proc.stdout.splitlines()
		fails = [l for l in lines if l.startswith("FAIL")]
		missed = [r["name"] for r in regions if ", %s line" % name in r["name"]
			and not any(r["name"] + ":" in l for l in fails)]
		other = [l for l in fails if ", %s line" % name not in l]
		good = bool(fails) and not missed and not other
		print("%s the %s field blanked: %d of %d regions fail, %s" % ("ok  " if good else "FAIL", name, len(fails),
			len(regions), "every one on its lines and no other" if good else
			"missed %s, others %s" % (missed[:3], other[:3])))
		ok = ok and good
	return ok


def main(argv):
	parser = argparse.ArgumentParser(description="libmic3d in every display mode (#111).")
	parser.add_argument("build", help="the folder with the mode discs (<build>/tests/mic3d)")
	parser.add_argument("--mode", type=int, action="append", help="only this row of scene_mode_cases, and no control")
	parser.add_argument("--control", action="store_true", help="check the test itself; see above")
	chipcheck.add_emulator_args(parser)
	parser.add_argument("--out", help="output directory (default: <build>/modes.out)")
	pieces.add_jobs_arg(parser)
	args = parser.parse_args(argv)

	s = chipcheck.read_scene(str(HERE / "scene.h"))
	build = pathlib.Path(args.build).resolve()
	out = pathlib.Path(args.out).resolve() if args.out else build / "modes.out"
	if args.control:
		ok = test_controls(args, s, build, out)
		print("modes: the controls were caught" if ok else "modes: failed")
		return 0 if ok else 1

	count = len(s["mode_cases"]) // s["MODE_CASE_FIELDS"]

	# A mode is a piece (#612): its perspective and orthographic discs, each in its own folder, its lines printed
	# together in the modes' order. It gives its counts and its known lines, which are added up in that order.
	def one_mode(case):
		mode = mic3d.scene_mode(s, case)
		results, lines, found = [], [], []
		bad = ran = 0
		for ortho in (False, True):
			if ortho and case not in s["mode_ortho_modes"]:
				results.append("orthographic -")
				continue
			name = "mic3d_mode%s%d" % ("_ortho" if ortho else "", case)
			code, kept = check_mode(args, case, ortho, build / (name + ".cue"), out / name)
			ran += 1
			bad += code != 0
			results.append("%s %s" % ("orthographic" if ortho else "perspective", "passed" if code == 0 else "FAILED"))
			lines += ["%s: %s" % (name, l) for l in kept if not l.startswith("known")][:6]
			summary = known_summary(name, [l for l in kept if l.startswith("known")])
			lines += summary
			found += [(line.split(": known ")[1].split(":")[0], name) for line in summary]
		print("%s mode %2d  %-42s %s" % ("FAIL" if any("FAILED" in r for r in results) else "ok  ", case,
			mic3d.mode_name(mode), ", ".join(results)), flush=True)
		for line in lines:
			print("       %s" % line[:190])
		return bad, ran, found

	bad = ran = 0
	known = {}
	for mode_bad, mode_ran, found in pieces.run("modes", args.mode if args.mode is not None else range(count),
			one_mode, args.jobs):
		bad += mode_bad
		ran += mode_ran
		for issue, name in found:
			known.setdefault(issue, []).append(name)
	if args.mode is None:
		# The late disc and each control are pieces too, in this order.
		checks = [lambda: check_late(args, s, build, out)]
		checks += [lambda number=number: check_control(args, s, number, build, out) for number in sorted(CONTROLS)]
		bad += sum(not passed for passed in pieces.run("modes late and controls", checks, lambda c: c(), args.jobs))
	for issue, names in sorted(known.items()):
		print("known %s: %d discs: %s" % (issue, len(names), " ".join(n[len("mic3d_"):] for n in names)))
	print("modes: %d discs of modes, %d with a known difference, %s" % (ran,
		len({n for names in known.values() for n in names}), "passed" if not bad else "%d checks failed" % bad))
	return 1 if bad else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
