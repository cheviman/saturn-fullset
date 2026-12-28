#!/usr/bin/env python3
"""
Name:         mic3d_guard.py
Description:  Runs mic3d_guard's discs (mic3d_guard/main.c, render_guard_set, #1124) one at a time and checks them.
              The still ones, three scenes with a colour a face: a nearer limit (255, and 160, the screen's own side) changes no dot inside a
              face, where the dot's eight neighbours are its own colour at 1022; the split one at 255 draws the
              master's commands in the master's order; and, with --reference, the disc at 1022 leaves VDP1 VRAM byte for byte as the
              reference's. Then it prints the times the two timed discs keep, per limit and per place. The times are
              the emulator's: a console's are still to be measured.
Version:      0.2.0
Created:      28-12-2026
Modified:     28-12-2026 (0.2.0: the limits are 1022, 255 and 160, and the split disc is compared by what it draws)
Author:       Sebastian Toyos

    py sdk/tests/mic3d_guard.py BUILD_DIR [--out DIR] [--only still|times] [--scenes cue lists lights]
        [--reference PREFIX] [framecheck's emulator options]

BUILD_DIR holds the mic3d_guard*.cue discs. PREFIX is what goes before "<scene>1022.cue" in the path of the still discs
built with a libmic3d to compare with: the one before render_guard_set, for "without a call the list is the same".
"""

import argparse
import struct
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import framecheck

# The frames of a still disc and of a timed one, from power on: the program starts about 855 (#832), and a pass of the
# timed one is 72 frames of its own, most of them over one of the screen's.
HOLD_FRAMES = 930
TIMED_FRAMES = 1300
LIMITS = (1022, 255, 160)
PLACES = 6
SCENES = ("cue", "lists", "lights")
NEARER = (255, 160)
# The still discs' screen.
WIDTH = 320
# main.c's record_t: at VDP2 VRAM's 0x58000, magic and pass, then a row_t for each limit and place.
RECORD = 0x58000
MAGIC = 0x47554152
ROW = struct.Struct(">2H3I")


def run_disc(run, cue, frames, out):
	out.mkdir(parents=True, exist_ok=True)
	png = out / "frame.png"
	code, lines, err = framecheck.run_emulator(run, cue, frames, png, dump_dir=out / "dump")
	if code != 0:
		sys.exit("%s: exit %d\n%s\n%s" % (cue.name, code, "\n".join(lines[-5:]), err[-2000:]))
	return png, out / "dump"


def dots(png):
	w, h, rgba = framecheck.read_rgba(png)
	return [rgba[i * 4:i * 4 + 3] for i in range(w * h)]


def compare(whole, now):
	"""How many dots of now differ from whole's, and how many of those are inside a face of whole: the dot and its
	eight neighbours one colour, so no edge is within a dot of it."""
	changed = within = 0
	for i, (a, b) in enumerate(zip(whole, now)):
		if a == b:
			continue
		changed += 1
		x, y = i % WIDTH, i // WIDTH
		within += all(whole[WIDTH * v + u] == a for v in range(max(0, y - 1), min(len(whole) // WIDTH, y + 2))
			for u in range(max(0, x - 1), min(WIDTH, x + 2)))
	return changed, within


def bands(vram, limit):
	"""The commands of render_fixed_xform's faces in a list, told by their colour (main.c's BAND_RED), and how many of
	them have a corner past the limit."""
	drawn = past = at = back = 0
	for _ in range(len(vram) // 32):
		ctrl, link, _, colour, _, _, *corners = struct.unpack_from(">6H8h", vram, at)
		if ctrl & 0x8000:
			break
		if not ctrl & 0x4000 and ctrl & 15 == 4 and colour & 0xFC1F == 0xFC06:
			drawn += 1
			past += any(abs(v) > limit for v in corners)
		# CMDCTRL's JP: bit 14 skips the command, and the two under it say where the next is: right after, at the link,
		# at the link as a subroutine, or back from it (VDP1 User's Manual ST-013-R3, 6.2)
		jump = (ctrl >> 12) & 3
		after = at + 32
		at = (after, link * 8, link * 8, back)[jump]
		back = after if jump == 2 else back
	return drawn, past


def list_drawn(vram):
	"""What the VDP1 draws from a list, command by command in the order it takes them: each one's words but where the
	next is, with its Gouraud table's entries in place of where the table is, and a character's words only where a
	character is drawn. Two lists that draw the same are equal here wherever each has its commands and its tables."""
	out, at, back = [], 0, 0
	for _ in range(len(vram) // 32):
		ctrl, link, mode, colour, char, size, *corners, table = struct.unpack_from(">6H8hH", vram, at)
		if ctrl & 0x8000:
			break
		if not ctrl & 0x4000:
			command = ctrl & 15
			# CMDPMOD's bit 2 is Gouraud shading, of a part: commands 0 to 6 (VDP1 User's Manual ST-013-R3, 6.4)
			entries = struct.unpack_from(">4H", vram, table * 8) if command < 8 and mode & 4 else None
			out.append((ctrl & 0x8FFF, mode, colour, (char, size) if command < 4 else None, tuple(corners), entries))
		jump = (ctrl >> 12) & 3
		after = at + 32
		at = (after, link * 8, link * 8, back)[jump]
		back = after if jump == 2 else back
	return out


def main():
	parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	parser.add_argument("build", type=Path, help="the folder with the discs")
	parser.add_argument("--out", type=Path, help="where the frames and dumps go (default: a new temporary folder)")
	parser.add_argument("--only", choices=("still", "times"), help="the still discs alone, or the timed ones")
	parser.add_argument("--scenes", nargs="+", choices=SCENES, default=SCENES, help="the still discs' scenes")
	parser.add_argument("--reference", help="the path of the still discs built with another libmic3d, up to the scene")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args()
	run = framecheck.resolve_run(args)
	out = args.out or Path(tempfile.mkdtemp(prefix="mic3d_guard_"))
	failures = []

	def disc(name, frames):
		return run_disc(run, args.build / (name + ".cue"), frames, out / name)

	for scene in args.scenes if args.only != "times" else ():
		held = {name: disc("mic3d_guard_%s%s" % (scene, name), HOLD_FRAMES)
			for name in ["1022", "255_split"] + [str(limit) for limit in NEARER]}
		whole = dots(held["1022"][0])
		drawn = sum(d != whole[0] for d in whole)
		if drawn < len(whole) // 4:
			failures.append("%s: %d dots drawn: the scene isn't there" % (scene, drawn))
		vram = {name: (held[name][1] / "vdp1-vram.bin").read_bytes() for name in held}
		for limit in map(str, NEARER):
			changed, within = compare(whole, dots(held[limit][0]))
			print("%s: %s against 1022: %d dots changed of %d drawn, %d of them inside a face" % (scene, limit, changed,
				drawn, within))
			if within:
				failures.append("%s: %s changes %d dots inside a face" % (scene, limit, within))
			if vram[limit] == vram["1022"]:
				failures.append("%s: the limit at %s leaves the list of 1022: nothing was measured" % (scene, limit))
		if scene == "lists":
			counts = [bands(vram[str(limit)], NEARER[0]) for limit in (1022,) + NEARER]
			print("lists: render_fixed_xform's commands at %s, with a corner past %d: %s" % ("1022, 255 and 160", NEARER[0],
				", ".join("%d and %d" % c for c in counts)))
			if not counts[0][1] or counts[1][1] or counts[2][1]:
				failures.append("lists: render_fixed_xform's faces aren't cut, or weren't past the limit")
		# The commands are where each CPU's turn left them, so what is compared is what they draw. The control: the same
		# comparison tells 255 from 1022
		lists = {name: list_drawn(vram[name]) for name in ("1022", "255", "255_split")}
		print("%s: 255 draws %d commands, the split disc %d, 1022 %d" % (scene, len(lists["255"]), len(lists["255_split"]),
			len(lists["1022"])))
		if lists["255"] != lists["255_split"]:
			failures.append("%s: the split disc at 255 doesn't draw what the master's does" % scene)
		if lists["255"] == lists["1022"] or len(lists["255"]) < 8:
			failures.append("%s: the lists' comparison doesn't tell 255 from 1022" % scene)
		if args.reference:
			_, dump = run_disc(run, Path("%s%s1022.cue" % (args.reference, scene)), HOLD_FRAMES, out / ("ref_" + scene))
			same = (dump / "vdp1-vram.bin").read_bytes() == vram["1022"]
			print("%s: 1022 against the reference: VDP1 VRAM %s" % (scene, "the same" if same else "differs"))
			if not same:
				failures.append("%s: without a call, VDP1 VRAM differs from the reference's" % scene)

	for name in ("mic3d_guard", "mic3d_guard_split") if args.only != "still" else ():
		_, dump = disc(name, TIMED_FRAMES)
		v = (dump / "vdp2-vram.bin").read_bytes()
		magic, passes = struct.unpack_from(">2I", v, RECORD)
		if magic != MAGIC or passes == 0:
			failures.append("%s: no whole pass in %d frames" % (name, TIMED_FRAMES))
			continue
		print("%s, pass %d, the emulator's microseconds (master, VDP1, slave, commands)" % (name, passes))
		rows = [[ROW.unpack_from(v, RECORD + 8 + ROW.size * (l * PLACES + p)) for p in range(PLACES)]
			for l in range(len(LIMITS))]
		for p in range(PLACES):
			print("  place %d  %s" % (p, "  ".join("%4d: %5d %6d %5d %3d" % (r[p][0], r[p][2], r[p][3], r[p][4],
				r[p][1]) for r in rows)))
		for l, limit in enumerate(LIMITS):
			master, vdp1, slave, commands = (sum(r[k] for r in rows[l]) / PLACES for k in (2, 3, 4, 1))
			print("  mean %4d: master %5.0f, VDP1 %6.0f, slave %5.0f, commands %4.1f" % (limit, master, vdp1, slave,
				commands))

	print("frames and dumps in %s" % out)
	for f in failures:
		print("FAIL " + f)
	print("FAILED: %d" % len(failures) if failures else "OK")
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
