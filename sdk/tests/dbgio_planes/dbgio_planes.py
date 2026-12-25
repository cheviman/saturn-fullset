# Name:         dbgio_planes.py
# Description:  dbgio on the VDP2 beside a program's own planes (#345): runs each dbgio_planes disc and checks the
#               cycle patterns it leaves by plane_banks.py's rules, BGON, the text in dbgio's page, and the frame,
#               which must be the planes' dots with the text's over them. All of it is worked out from scene.h,
#               the manual (ST-058-R2) and dbgio's font. The controls must stop on the assert that says why, with
#               dbgio's reads alone on its screen (#344).
# Version:      0.2.0
# Created:      30-11-2026
# Modified:     25-12-2026 (0.2.0: VRAM-B0 the CPU's, #1039),
#               16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
#               30-11-2026
# Author:       Sebastian Toyos

#     py sdk/tests/dbgio_planes/dbgio_planes.py <build>/tests/dbgio_planes [--disc NAME] [--control NAME]
#
# With neither --disc nor --control it runs every disc and every control.

import argparse
import json
import os
import pathlib
import re
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "layer2d"))
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import chipcheck
import plane_banks

# SDK discs leave the BIOS near frame 855, and the scene is set at once and held.
FRAMES = 1380
# What Janus's __assert_func writes first (libc/exit/assert.c).
ASSERTION = "Assertion"

# Each TV mode's dots, lines and whether its cycle has four timings (TVMD, pp. 16-17; p. 31).
NORMAL, HIRES, EXCLUSIVE = (320, 224, False), (640, 224, True), (320, 480, True)

# Where the planes' data can go (main.c's DBGIO_PLANES_BANKS): anywhere, anywhere but VRAM-A0, which the program
# keeps whole, or NBG0's and NBG1's in VRAM-B1; or anywhere, with VRAM-B0 the CPU's during the display.
ANY, KEEP_A0, IN_B1, CPU_B0 = "any", "keep_a0", "in_b1", "cpu_b0"
# VRAM-B0, in plane_banks.py's numbers.
BANK_B0 = 2

# The discs (CMakeLists.txt). Each has its TV mode and where its planes' data can go. In between, it says
# whether the planes were planned with dbgio started (planned), before it (apart) or aren't there (none), or
# whether they were planned with dbgio started and it was closed after its text (closed).
DISCS = {
	"first_normal": (NORMAL, "planned", ANY),
	"first_hires": (HIRES, "planned", ANY),
	"first_exclusive": (EXCLUSIVE, "planned", ANY),
	"first_keep_a0": (NORMAL, "planned", KEEP_A0),
	"first_in_b1": (NORMAL, "planned", IN_B1),
	"first_cpu_b0": (NORMAL, "planned", CPU_B0),
	"after_normal": (NORMAL, "apart", ANY),
	"after_in_b1": (NORMAL, "apart", IN_B1),
	"after_hires": (HIRES, "apart", ANY),
	"after_exclusive": (EXCLUSIVE, "apart", ANY),
	"again_normal": (NORMAL, "planned", ANY),
	"closed_normal": (NORMAL, "closed", ANY),
	"alone_hires": (HIRES, "none", ANY),
	"alone_exclusive": (EXCLUSIVE, "none", ANY),
}

# The controls: what each one's assert must say.
CONTROLS = {
	"first_a1": "plane_banks: NBG3, dbgio's text, has no timings its reads may take in VRAM-B1",
	"after_a1": "dbgio: pattern names are read from VRAM-A1",
	"after_keep_a0": "dbgio: pattern names are read from VRAM-A1",
	"first_nbg3": "plane_banks: NBG3 is asked for, and it is dbgio's",
	"after_nbg3": "dbgio: NBG3 is one of the program's screens",
	"first_full": "plane_banks: NBG3, dbgio's text, has no timings its reads may take in VRAM-B1",
	"after_full": "dbgio: VRAM-B1 has no two timings free",
	"after_cpu_b0": "dbgio: VRAM-B1 has no two timings free",
	"after_2048": "dbgio: NBG0's or NBG1's colours or reduction take NBG3",
	"first_rotation": "rotation: VRAM-B1 is RBG0's",
	"after_rotation": "dbgio: VRAM-B1 is RBG0's or RBG1's",
	"first_rbg1": "rotation: RBG1 takes NBG3",
	"after_rbg1": "dbgio: VRAM-B1 is RBG0's or RBG1's",
	"removed": "dbgio: the program's cycle patterns removed dbgio's reads",
	"set": "plane_banks: dbgio is started on NBG3, and the set doesn't say so",
	"set_not_started": "plane_banks: the set says dbgio is started on NBG3, and it is not",
}

CELL = 8
CHANNELS = 3
# The timing dbgio's character read has when it is alone in a normal mode (dbgio/dbgio.h).
DBGIO_CG_T = 3
# A page is 64 x 64 cells (Figure 4.8, p. 65) of a word a pattern name, 2000H bytes (Table 4.4, p. 64).
PAGE_BYTES = 0x2000
PAGE_DOTS = chipcheck.DBGIO_COLUMNS * CELL
# A cell's bytes by its colours (Table 4.1, p. 53).
CELL_BYTES = {16: 32, 256: 64}
# scene.h's planes: each one's colours.
PLANE_COLOURS = (16, 256, 16)
# What plane_layer_set keeps by default (PLANE_LAYER_CONFIG_DEFAULT): B1's last 4000H bytes, dbgio's. On a screen
# wider than dbgio's page it is 6000H, with dbgio's blank page below (dbgio.h's DBGIO_VDP2_WIDE_SIZE, #444).
KEPT = (0, 0, 0, 0x4000)
KEPT_WIDE = (0, 0, 0, 0x6000)
# dbgio's font (kernel/dbgio/font/default_font.c) has eight bytes a glyph, a row each, and the left dot is bit 0
# (font.c's conversion). Its text colour is the palette's yellow and the rest of a glyph is transparent.
FONT = pathlib.Path(__file__).resolve().parents[2] / "janus/libjanus/kernel/dbgio/font/default_font.c"
FONT_GLYPHS = 256
TEXT_COLOUR = (31, 31, 0)


def font():
	"""The default font's glyphs: eight bytes each."""
	source = FONT.read_text(encoding="utf-8")
	body = re.search(r"_default_font_cg\[[^=]*=\s*\{(.*?)\};", source, re.S).group(1)
	data = bytes(int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]{2})\b", body))
	if len(data) != FONT_GLYPHS * CELL:
		raise ValueError("%s: %d bytes of glyphs, expected %d" % (FONT, len(data), FONT_GLYPHS * CELL))
	return [data[i:i + CELL] for i in range(0, len(data), CELL)]


def text_lines(scene):
	"""scene.h's text as {console row: characters from column TEXT_COL}."""
	return {scene["TEXT_ROW"] + r: "".join(chr(scene["TEXT_FIRST"] + r * scene["TEXT_COLS"] + c)
		for c in range(scene["TEXT_COLS"])) for r in range(scene["TEXT_ROWS"])}


def frame(scene, mode, shown):
	"""scene.h's frame in 5 bits a channel: the text over plane 0, plane 1, plane 2 and the back screen. A screen
	wider than dbgio's page shows its text once: past dot 512 are the blank planes B and D (#444)."""
	width, height, _ = mode
	planes = shown != "none"
	glyphs = font()
	lines = text_lines(scene) if shown != "closed" else {}
	back = (scene["BACK_R"], scene["BACK_G"], scene["BACK_B"])
	colours = scene["colours"]

	def dot(x, y):
		row, col = y // CELL, x // CELL - scene["TEXT_COL"]
		if x < PAGE_DOTS and row in lines and 0 <= col < len(lines[row]):
			if glyphs[ord(lines[row][col])][y % CELL] >> (x % CELL) & 1:
				return TEXT_COLOUR
		for k in range(scene["PLANES"] if planes else 0):
			mx, my = x // CELL % scene["MAP"], y // CELL % scene["MAP"]
			t = (mx * scene["MAP_STEP_X"] + my * scene["MAP_STEP_Y"] * (k + 1) + k) % scene["TILES"]
			if t:
				at = (k * scene["CODES"] + (x % CELL * t + y % CELL) % scene["CODES"]) * CHANNELS
				return tuple(colours[at:at + CHANNELS])
		return back

	return [[dot(x, y) for x in range(width)] for y in range(height)]


def screens(scene, mode, shown, banks):
	"""The planes as plane_banks.py takes them, in the set the program planned."""
	nbg = [plane_banks.OFF] * plane_banks.SCREENS
	if shown != "none":
		for k, colours in enumerate(PLANE_COLOURS):
			nbg[k] = plane_banks.screen(colours=colours, pn_size=PAGE_BYTES,
				cg_size=scene["TILES"] * CELL_BYTES[colours])
			if banks == IN_B1 and k < 2:
				nbg[k].update(pn_bank=plane_banks.DBGIO_BANK, cg_bank=plane_banks.DBGIO_BANK)
	kept = list(KEPT_WIDE if mode[0] > PAGE_DOTS else KEPT)
	if banks == KEEP_A0:
		kept[0] = plane_banks.BANK_SIZE
	return plane_banks.screens(nbg, hires=mode[2], reserved=kept, dbgio=(shown != "apart"),
		cpu_banks=(BANK_B0,) if banks == CPU_B0 else ())


def cycle_checks(scene, mode, shown, banks, regs):
	"""The cycle patterns by plane_banks.py. The set is always the one displayed: with dbgio's NBG3, or without it
	once dbgio is closed, when any read of NBG3's is a fault. The banks of the planes' data are the plan's, with
	dbgio or without it, as the program planned them. The frame's check shows the data is there, because
	elsewhere its dots would be others. (name, faults)."""
	planned = screens(scene, mode, shown, banks)
	plan = plane_banks.plan_for(planned)
	bank = dict(plan["bank"])
	bank.update({("pn", plane_banks.DBGIO_NBG): plane_banks.DBGIO_BANK,
		("cg", plane_banks.DBGIO_NBG): plane_banks.DBGIO_BANK})
	words = []
	for b in range(plane_banks.BANKS):
		off = chipcheck.VDP2_CYC + chipcheck.VDP2_CYC_BANK_BYTES * b
		words.append(int.from_bytes(regs[off:off + chipcheck.VDP2_CYC_BANK_BYTES], "big"))
	slots = plane_banks.slots_of(words)
	faults = plane_banks.check(dict(planned, dbgio=(shown != "closed")), {"slots": slots, "bank": bank})
	if shown == "apart":
		# Started after the planes, dbgio moves none of their reads: what is not its own is the plan's.
		own = (plane_banks.CMD_PN + plane_banks.DBGIO_NBG, plane_banks.CMD_CG + plane_banks.DBGIO_NBG)
		for b in range(plane_banks.BANKS):
			for t in range(plane_banks.TIMINGS_NORMAL):
				was, now = plan["slots"][b][t], slots[b][t]
				if was != now and (was != plane_banks.CMD_NA or now not in own):
					faults.append("%s T%d: %X where the planes' plan had %X" % (plane_banks.BANK_NAMES[b], t, now, was))
	if banks == KEEP_A0:
		# The disc is for this: the same planes planned alone read their pattern names from A1, and not here.
		alone = plane_banks.plan_for(dict(planned, dbgio=False))
		if 1 not in (alone["bank"][("pn", k)] for k in range(scene["PLANES"])):
			faults.append("the planes planned without dbgio don't use VRAM-A1 for pattern names, so this disc shows nothing")
	if banks == IN_B1 and shown == "apart" and plan["slots"][plane_banks.DBGIO_BANK][DBGIO_CG_T] == plane_banks.CMD_NA:
		faults.append("the planes leave VRAM-B1's T%d free, so this disc shows nothing" % DBGIO_CG_T)
	return "cycle patterns %s" % " ".join("%08X" % w for w in words), faults


def verdict(name, faults):
	line = ("FAIL %s: %s" % (name, "; ".join(faults))) if faults else "ok   %s" % name
	print(line)
	return [line] if faults else []


def run(args, scene, name, mode, shown, banks, out, control=False):
	"""One disc: its FAIL lines."""
	out.mkdir(parents=True, exist_ok=True)
	expected = {"frames": FRAMES, "png": "expected.png"}
	(out / "expected.json").write_text(json.dumps(expected))
	chipcheck.write_png(out / "expected.png", frame(scene, mode, shown))
	code, fail_lines, stderr = chipcheck.run_frame("dbgio_planes", args,
		str(pathlib.Path(args.build) / ("dbgio_planes_%s.cue" % name)), out)
	dump = chipcheck.read_dump("dbgio_planes", out, stderr)
	lines = chipcheck.dbgio_text(dump["vdp2-vram"])
	screen = " ".join(line.strip() for line in lines if line.strip())
	if ASSERTION in screen:
		line = "FAIL assertion on the screen: %s" % screen
		print(line)
		return [line] + chipcheck.check_dbgio_reads(dump["vdp2-regs"])
	if control:
		return ["FAIL no assertion on the screen"]
	if code == 1 and not fail_lines:
		fail_lines = ["FAIL the frame"]
	what, faults = cycle_checks(scene, mode, shown, banks, dump["vdp2-regs"])
	fail_lines += verdict(what, faults)
	shown_bits = (chipcheck.BGON_N3ON if shown != "closed" else 0) | 		((1 << scene["PLANES"]) - 1 if shown != "none" else 0)
	bgon = int.from_bytes(dump["vdp2-regs"][chipcheck.VDP2_BGON:chipcheck.VDP2_BGON + 2], "big")
	fail_lines += verdict("BGON 0x%04X" % bgon, [] if bgon & chipcheck.BGON_SCREENS == shown_bits
		else ["expected the screens 0x%02X" % shown_bits])
	text = text_lines(scene)
	want = [(" " * scene["TEXT_COL"] + text[row]).rstrip() if row in text else "" for row in range(len(lines))]
	# The page's lower half is not dbgio's: the back screen's word is its last cell.
	fail_lines += verdict("the text in dbgio's page", [] if lines == want else ["it holds %s" % screen])
	return fail_lines


def run_control(args, scene, name, out):
	"""A control's verdict: 0 when the disc stopped on the assert that says why, with dbgio's reads alone."""
	want = CONTROLS[name]
	lines = run(args, scene, "control_" + name, NORMAL, "planned", ANY, out, control=True)
	squeeze = lambda t: "".join(t.split())
	if not any(ASSERTION in line and squeeze(want) in squeeze(line) for line in lines):
		print("FAIL control %s: no assert says: %s" % (name, want))
		return 1
	if chipcheck.dbgio_reads_failed(lines):
		print("FAIL control %s" % name)
		return 1
	print("ok   control %s: stopped, saying: %s" % (name, want))
	return 0


def main(argv):
	parser = argparse.ArgumentParser(description="The test of dbgio beside a program's planes (#345).")
	parser.add_argument("build", help="the folder with the discs (<build>/tests/dbgio_planes)")
	parser.add_argument("--disc", action="append", choices=sorted(DISCS), default=None)
	parser.add_argument("--control", action="append", choices=sorted(CONTROLS), default=None)
	parser.add_argument("--out", default=None)
	chipcheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	scene = chipcheck.read_scene(str(pathlib.Path(__file__).resolve().parent / "scene.h"))
	out = pathlib.Path(args.out) if args.out else pathlib.Path(args.build) / "dbgio_planes_out"
	everything = args.disc is None and args.control is None
	failed = []
	for name in (list(DISCS) if everything else args.disc or []):
		mode, shown, banks = DISCS[name]
		lines = run(args, scene, name, mode, shown, banks, out / name)
		print("%s %s" % ("FAIL" if lines else "ok  ", name))
		if lines:
			failed.append(name)
	for name in (list(CONTROLS) if everything else args.control or []):
		if run_control(args, scene, name, out / ("control_" + name)):
			failed.append("control " + name)
	print("dbgio_planes: %s" % ("failed: %s" % ", ".join(failed) if failed else "passed"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
