# Name:         page_plane_options.py
# Description:  The test of page_plane's options (#1163). options.c's scene is written out again here and every picture
#               it shows is computed from it: the frames the emulator composes (--frame-hashes) must be those pictures
#               and no other, in order, from the first one on, and --vdp2-reads must report no screen left without its
#               reads. --variant copies runs the two-copy disc; --variant lines3 the line tables written while a commit
#               waits, which must also say that a commit waited for each of them. The controls: char_size says NBG0's
#               characters are 8 x 8; bgon shows NBG2 with BGON alone; maps exchanges the maps without the line tables;
#               priority leaves the special priority off; lines3_screen writes the tables into the one on the screen.
#               Every control must show a picture that isn't one of them. The disc's cycle counts are printed for the
#               header.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

import argparse
import os
import pathlib
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import chipcheck
import framecheck
from page_planes import FRT_DIVISORS, fnv1a, run_disc, sci_text

# options.c's numbers.
LINES = 224
WIDTH = 320
TIMED = 64
TEXT_CHARS = 256
TEXT_PALETTE = 16
HELD_FRAMES = 6
# The discs leave the BIOS at about frame 855; the text, the scene and its steps take a few hundred more.
FRAMES = 1300
BACK = (4, 4, 4)
# NBG0 to NBG3: priority, the plane each shows, scroll x and y; NBG0 has the special priority by character.
PRIORITIES = (2, 3, 1, 7)
SCROLL = ((0, 8), (0, 24), (40, 0), (0, 0))
COST_RE = re.compile(r"cost cks (\d+) calls (\d+) nothing (\d+) lines (\d+) show (\d+) exchange (\d+) flip (\d+)")
PENDING_RE = re.compile(r"pending (\d+) of (\d+)")
VARIANTS = ("copies", "lines3")
CONTROLS = ("char_size", "bgon", "maps", "priority", "lines3_screen")


def palette(index):
	"""options.c's colour RAM: 256 colours of the planes, then 16 of the text."""
	if index < 256:
		return (index & 31, (index >> 3) & 31, (31 - index) & 31)
	code = index - 256
	return (code * 2, 31, 31 - code * 2)


def line_x(plane, v, f):
	return (v + f * 40) % 64 if plane == 0 else 128 - v // 4 + f * 24


class Picture:
	"""One picture: copy g's characters, the screens shown, the plane NBG0 and NBG1 each show and the lines' frame."""

	def __init__(self, g, chars, screens=(0, 1, 2, 3), planes=(0, 1), f=0, whole=()):
		self.g, self.chars, self.screens, self.planes, self.f = g, chars, screens, planes, f
		self.whole = whole	# the screens with their line table off

	def dot(self, screen, x, y, cache):
		"""(palette index, special priority bit) of the screen's dot (x, y) of its map, or None for transparent."""
		if screen == 3:
			cx, cy = (x % 512) // 8, (y % 512) // 8
			if not (1 <= cy <= 3 and 2 <= cx <= 30):
				return None
			m = 1 + (cx + cy) % (TEXT_CHARS - 1)
			px, py = x % 8, y % 8
			if px >= 6 or py >= 6:
				return None
			return TEXT_PALETTE * 16 + (m + px + py) % 15 + 1, 0
		plane = self.planes[screen] if screen < 2 else 2
		cx, cy = (x % 1024) // 16, (y % 1024) // 16
		n = (cx + cy * 37 + plane * 501 + self.g * 131) % self.chars
		px, py = x % 16, y % 16
		if (px // 8 + py // 8 + n) % 3 == 0:
			return None
		code = 1 + (px + py * 3 + n * 7 + self.g * 50) % 255
		return code, 1 if plane == 0 and (cx + cy) % 4 == 0 else 0

	def rgba(self, special):
		out = bytearray()
		for v in range(LINES):
			starts = []
			for screen in self.screens:
				sx, sy = SCROLL[screen]
				if screen < 2 and screen not in self.whole:
					sx = line_x(self.planes[screen], v, self.f)
				starts.append((screen, sx, v + sy))
			for h in range(WIDTH):
				best, colour = -1, None
				for screen, sx, y in starts:
					priority = PRIORITIES[screen]
					# No dot of a screen at or under the best priority so far can win: ties go to the lower screen.
					if priority + 1 <= best:
						continue
					found = self.dot(screen, sx + h, y, None)
					if found is None:
						continue
					if screen == 0 and special:
						priority = (priority & ~1) | found[1]
					if priority > best:
						best, colour = priority, palette(found[0])
				r, g, b = colour if colour is not None else BACK
				out += bytes((r << 3, g << 3, b << 3, 255))
		return bytes(out)


def pictures(variant):
	"""Every picture of the disc, in order, as (name, RGBA)."""
	if variant == "lines3":
		return [("lines %d" % f, Picture(0, 1024, f=f).rgba(True)) for f in range(HELD_FRAMES + 1)]
	chars = 256 if variant == "copies" else 1024
	steps = [
		("all", Picture(0, chars)),
		("NBG2 off", Picture(0, chars, screens=(0, 1, 3))),
		("NBG3 off", Picture(0, chars, screens=(0, 1, 2))),
		("both off", Picture(0, chars, screens=(0, 1))),
	]
	out = [(name, p.rgba(True)) for name, p in steps]
	out.append(("all again", out[0][1]))
	last = 0
	if variant == "copies":
		out.append(("the other copy", Picture(1, chars).rgba(True)))
		last = 1
	out.append(("planes exchanged", Picture(last, chars, planes=(1, 0)).rgba(True)))
	out.append(("NBG0 whole", Picture(last, chars, planes=(1, 0), whole=(0,)).rgba(True)))
	out.append(("lines again", out[-2][1]))
	return out


def costs(text):
	m = COST_RE.search(text)
	if m is None:
		return None
	values = [int(v) for v in m.groups()]
	cks, calls, nothing = values[0:3]
	scale = FRT_DIVISORS[cks] / calls
	return {name: round((ticks - nothing) * scale) for name, ticks in zip(("lines", "show", "exchange", "flip"),
		values[3:])}


def main(argv):
	parser = argparse.ArgumentParser(description="page_plane's options (#1163).")
	parser.add_argument("build", help="the folder with the discs (build/<sdk>/tests/page_planes)")
	parser.add_argument("--variant", choices=VARIANTS, default=None, help="run that disc instead of the scene's")
	parser.add_argument("--control", choices=CONTROLS, default=None, help="run that control disc instead")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/page_planes_out)")
	chipcheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	run = framecheck.resolve_run(args)
	print("emulator: %s" % run)
	build = pathlib.Path(args.build)
	name = "page_plane_options"
	if args.variant:
		name += "_" + args.variant
	if args.control:
		name += "_control_" + args.control
	out = (pathlib.Path(args.out) if args.out else build / "page_planes_out") / name
	png, hashes, reads, sci, stderr = run_disc(args, run, str(build / (name + ".cue")), out, FRAMES)

	held = args.variant == "lines3" or args.control == "lines3_screen"
	expected = pictures("lines3" if held else args.variant)
	want = [(n, fnv1a(rgba)) for n, rgba in expected]
	names = {}
	for n, h in want:
		names.setdefault(h, n)
	frames = [(int(f[0]), int(f[1], 16)) for f in (line.split() for line in hashes.read_text().splitlines()) if f]
	start = next((i for i, (_, h) in enumerate(frames) if h == want[0][1]), None)
	if start is None:
		if args.control and costs(sci_text(sci)) is not None:
			# The disc ran to its cycle counts and no frame of it was right. The priority's must show exactly the last
			# picture without the special priority.
			if args.control == "priority":
				w, h, rgba = framecheck.read_rgba(str(png))
				without = Picture(0, 1024, planes=(1, 0)).rgba(False)
				if any(rgba[i:i + 3] != without[i:i + 3] for i in range(0, len(rgba), 4)):
					print("control priority: the last frame isn't the picture without the special priority")
					return 1
			print("control %s: failed as it must, no frame is the first picture" % args.control)
			return 0
		print("FAIL no frame is the first picture")
		return 1
	seen, strange = [], []
	for number, h in frames[start:]:
		if h not in names:
			strange.append(number)
		elif not seen or seen[-1][0] != names[h]:
			seen.append((names[h], number, 1))
		else:
			seen[-1] = (seen[-1][0], seen[-1][1], seen[-1][2] + 1)
	print("frames %d to %d: %s" % (frames[start][0], frames[-1][0],
		", ".join("%s x%d" % (n, count) for n, _, count in seen)))
	# "all again" is "all"'s picture.
	wanted = [names[h] for _, h in want]
	got = [n for n, _, _ in seen]
	left_out = [line for line in reads.read_text().splitlines() if " left-out " in line and
		int(line.split()[0]) >= frames[start][0]]
	failed = False
	if strange:
		verdict = "" if args.control else "FAIL"
		print("%s %d frames are none of the pictures: %s" % (verdict, len(strange), strange[:12]))
		failed = True
	if got != wanted:
		print("%s the pictures seen are not the %d expected, in order" % ("" if args.control else "FAIL", len(want)))
		failed = True
	if left_out:
		print("%s the VDP2 left a screen without its reads: %s" % ("" if args.control else "FAIL", left_out[:2]))
		failed = True
	text = sci_text(sci)
	if held:
		m = PENDING_RE.search(text)
		print("commits waiting: %s" % (m.group(0) if m else "not printed"))
		if args.control is None and (m is None or m.group(1) != m.group(2)):
			print("FAIL a frame's tables weren't written with a commit waiting")
			failed = True
	else:
		figures = costs(text)
		print("cycles a call: %s" % (", ".join("%s %d" % (k, v) for k, v in figures.items()) if figures else
			"not printed"))
		if figures is None and args.control is None:
			print("FAIL the disc printed no costs")
			failed = True
	if args.control:
		print("control %s: %s" % (args.control, "failed as it must" if failed else "passed, and it must fail"))
		return 0 if failed else 1
	w, h, rgba = framecheck.read_rgba(str(png))
	differ = sum(1 for i in range(0, len(rgba), 4) if rgba[i:i + 3] != expected[-1][1][i:i + 3])
	if differ:
		print("FAIL the last frame differs from the last picture in %d dots" % differ)
		failed = True
	print("page_plane_options: %s" % ("failed" if failed else "passed"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
