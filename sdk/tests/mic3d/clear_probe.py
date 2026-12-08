# Name:         clear_probe.py
# Description:  clear_rows.c's probe discs for the console (#381): checks what each leaves in libmic3d's clear
#               polygon's command table, against what the probe asks for, and that the rest of the table is the one
#               libmic3d writes in that mode (mic3d.py's check_clear and its CMDPMOD). An erase-only disc must
#               leave every corner on the row below the screen's last one (out of the system clip, so the polygon
#               draws no dot) and CMDPMOD as libmic3d writes it; the ECD and SPD disc the corners as libmic3d works
#               them out and CMDPMOD with ECD and SPD off, where libmic3d has them on. The emulators erase the whole frame buffer at once, so
#               what the probes show (which rows keep the frame before) is the console's to say: this only checks
#               that each disc asks it what it says. The control checks each probe's mode's plain disc
#               (mic3d_clear_rows<N>) as the probe, which must fail naming the field it differs in.
#               --rows checks the plain discs of #111's console batch instead (every NTSC mode, 0 to 23): each
#               leaves libmic3d's polygon (check_clear, CMDPMOD 08C0), and its control checks each as the mode
#               of the same lines and interlace at the next width, which must fail naming the corners.
#
#                   py sdk/tests/mic3d/clear_probe.py <build>/tests/mic3d [--rows] [emulator options]
# Version:      0.2.0
# Created:      08-12-2026
# Modified:     08-12-2026
# Author:       Sebastian Toyos

import argparse
import os
import pathlib
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import chipcheck
import framecheck
import projection

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mic3d

HERE = pathlib.Path(__file__).resolve().parent

# The probes, CMakeLists.txt's: the disc, its row of scene_mode_cases, and what it asks of the clear polygon.
ERASE_ONLY, ECD_SPD_OFF = "erase only", "ECD and SPD off"
PROBES = [
	("mic3d_clear_erase0", 0, ERASE_ONLY),
	("mic3d_clear_erase6", 6, ERASE_ONLY),
	("mic3d_clear_erase7", 7, ERASE_ONLY),
	("mic3d_clear_erase9", 9, ERASE_ONLY),
	("mic3d_clear_nospd6", 6, ECD_SPD_OFF),
]
# CMDPMOD (VDP1 User's Manual ST-013-R3, section 6.3, pp. 89-97): bit 11 turns pre-clipping off, as libmic3d's
# polygon has it (render.c, _vdp1_init); bits 7 and 6 are ECD and SPD, which chapter 9 (p. 157) asks for in a part
# with no character, and which vdp1_cmdt_draw_mode_set sets in every command with none (vdp1/cmdt.h).
PMOD_PRECLIP_OFF = 0x0800
PMOD_ECD_SPD = 0x00C0
PMOD_LIBMIC3D = PMOD_PRECLIP_OFF | PMOD_ECD_SPD
CORNERS = "ABCD"
# --rows: scene_mode_cases' NTSC modes, the clear_rows loop in CMakeLists.txt; six to a width (224 and 240 lines,
# each with no, single and double interlace), so a case and the one ROWS_WIDTH_STEP on differ only in the width.
ROWS_CASES = range(24)
ROWS_WIDTH_STEP = 6


def run_disc(args, cue, out):
	"""A disc on the emulator. Returns its dump."""
	run = framecheck.resolve_run(args)
	out.mkdir(parents=True, exist_ok=True)
	code, _, stderr = framecheck.run_emulator(run, str(cue), mic3d.MODE_FRAMES, out / "frame.png", None, out / "dump",
		extra_args=[])
	if code not in (0, 1):
		print("clear_probe: %s on %s, exit %d\n%s" % (run.kind, cue, code, stderr))
		sys.exit(2)
	return chipcheck.read_dump("clear_probe", out, stderr)


def expected(mode, probe):
	"""The clear polygon's four corners (x, y), A to D, and its CMDPMOD, as the probe asks for them in this mode."""
	half_w, half_h = mode["width"] // 2, mode["height"] // 2
	left, right = -half_w, half_w - 1
	if probe == ERASE_ONLY:
		# clear_rows.c: every corner's y at the screen's height from its top, a row below the last one.
		return [(left, half_h), (right, half_h), (right, half_h), (left, half_h)], PMOD_LIBMIC3D
	# mic3d.py's check_clear: from the first row the erase isn't sure to reach to the screen's bottom.
	top, bottom = mode["erased"] - half_h, half_h - 1
	return [(left, top), (right, top), (right, bottom), (left, bottom)], PMOD_PRECLIP_OFF


def check(name, vram, mode, probe):
	"""The clear polygon's table against the probe. Returns its FAIL lines; prints an ok line when it passes."""
	t = projection.TABLE_SUBR
	corners, pmod = expected(mode, probe)
	got_corners = [(chipcheck.table_sword(vram, t, "X" + c), chipcheck.table_sword(vram, t, "Y" + c)) for c in CORNERS]
	got_pmod = chipcheck.table_word(vram, t, "PMOD")
	fails = []
	if got_corners != corners:
		fails.append("FAIL %s as %s: table %d (clear polygon) corners %s, expected %s"
			% (name, probe, t, got_corners, corners))
	if got_pmod != pmod:
		fails.append("FAIL %s as %s: table %d (clear polygon) CMDPMOD %04X, expected %04X" % (name, probe, t, got_pmod, pmod))
	if not fails:
		print("ok   %s (%s, %s): corners %s, CMDPMOD %04X; the erase is sure of rows 0 to %d"
			% (name, mic3d.mode_name(mode), probe, corners, pmod, mode["erased"] - 1))
	return fails


def plain_fails(name, vram, mode):
	"""A plain disc against libmic3d's polygon in its mode: mic3d.py's check_clear and CMDPMOD. Returns FAIL lines."""
	lines = mic3d.check_clear(vram, mode)
	if chipcheck.table_word(vram, projection.TABLE_SUBR, "PMOD") != PMOD_LIBMIC3D:
		lines.append("FAIL %s: CMDPMOD isn't libmic3d's %04X" % (name, PMOD_LIBMIC3D))
	return lines


def quiet(fn, *a):
	"""fn's result with its ok lines kept off the output (a control's check prints them for the wrong mode)."""
	with open(os.devnull, "w") as sink:
		saved, sys.stdout = sys.stdout, sink
		try:
			return fn(*a)
		finally:
			sys.stdout = saved


def check_rows(args, s, out):
	"""--rows: every plain disc, and its control as the mode at the next width. Returns FAIL lines."""
	fails = []
	for case in ROWS_CASES:
		mode = mic3d.scene_mode(s, case)
		name = "mic3d_clear_rows%d" % case
		vram = run_disc(args, args.build / (name + ".cue"), out / name)["vdp1-vram"]
		print("%s (%s):" % (name, mic3d.mode_name(mode)))
		fails += plain_fails(name, vram, mode)
		other_case = (case + ROWS_WIDTH_STEP) % len(ROWS_CASES)
		other = mic3d.scene_mode(s, other_case)
		named = any("corners" in line for line in quiet(mic3d.check_clear, vram, other))
		print("%s control: %s checked as case %d (%s): %s" % ("ok  " if named else "FAIL", name, other_case,
			mic3d.mode_name(other), "failed as it must, naming its corners" if named else "no FAIL line names its corners"))
		if not named:
			fails.append("FAIL control %s as case %d" % (name, other_case))
	return fails


def main(argv=None):
	parser = argparse.ArgumentParser(description="clear_rows.c's probe discs (#381) and their control.")
	parser.add_argument("build", type=pathlib.Path, help="the build's tests/mic3d folder")
	parser.add_argument("--out", type=pathlib.Path, default=None, help="where the runs go (default <build>/clear_probe)")
	parser.add_argument("--rows", action="store_true", help="the plain discs of every NTSC mode (#111) instead of the probes")
	chipcheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	out = args.out or args.build / "clear_probe"
	s = chipcheck.read_scene(str(HERE / "scene.h"))

	if args.rows:
		fails = check_rows(args, s, out)
		for line in fails:
			print(line)
		print("clear_probe --rows: %s" % ("FAIL, %d" % len(fails) if fails else "all pass"))
		return 1 if fails else 0

	fails = []
	plain = {}
	for name, case, probe in PROBES:
		mode = mic3d.scene_mode(s, case)
		vram = run_disc(args, args.build / (name + ".cue"), out / name)["vdp1-vram"]
		fails += check(name, vram, mode, probe)
		if case not in plain:
			plain[case] = run_disc(args, args.build / ("mic3d_clear_rows%d.cue" % case), out / ("plain%d" % case))["vdp1-vram"]

	# The control: each mode's plain disc, which leaves libmic3d's polygon, must pass mic3d.py's check and fail as
	# every probe of its mode, naming what that probe changes.
	for case, vram in sorted(plain.items()):
		mode = mic3d.scene_mode(s, case)
		name = "mic3d_clear_rows%d" % case
		fails += plain_fails(name, vram, mode)
		for _, probe_case, probe in PROBES:
			if probe_case != case:
				continue
			field = "corners" if probe == ERASE_ONLY else "CMDPMOD"
			lines = quiet(check, name, vram, mode, probe)
			named = any(field in line for line in lines)
			print("%s control: %s checked as %s: %s" % ("ok  " if named else "FAIL", name, probe,
				"failed as it must, naming its %s" % field if named else "no FAIL line names its %s" % field))
			if not named:
				fails.append("FAIL control %s as %s" % (name, probe))

	for line in fails:
		print(line)
	print("clear_probe: %s" % ("FAIL, %d" % len(fails) if fails else "all pass"))
	return 1 if fails else 0


if __name__ == "__main__":
	sys.exit(main())
