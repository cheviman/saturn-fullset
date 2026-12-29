# Name:         page_planes.py
# Description:  The test of the screens a program writes (#1146, liblayer2d's page_plane.h). main.c's scene is written
#               out again here and every picture it shows is computed from it: the frames the emulator composes
#               (--frame-hashes) must be those pictures and no other, in order, each at least once, from the first one
#               on. --vdp2-reads must report no screen left without its reads. The controls: shown writes a whole scene
#               into the copy on the screen, and some frame must be a mix; map gives a two-page plane an odd page, and
#               the layer's assert must be on the screen; old_stride places the second copy of 3 pages right after the
#               first, and the flip must show none of the pictures. line_fields (#1157) changes the line tables' fields
#               frame after frame; its control kept_fields writes a table of x alone while the registers keep x and y,
#               and must show a picture that isn't one of them. The disc's cycle counts are printed for the header.
# Version:      0.2.0
# Created:      29-12-2026
# Modified:     29-12-2026 (0.2.0: the line tables' fields by frame, #1157)
# Author:       Sebastian Toyos

import argparse
import os
import pathlib
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import chipcheck
import framecheck

# main.c's numbers.
CELLS = 2048
LINES = 224
WIDTH = 320
FEW = 4
TIMED = 64
# main.c's frames of changing fields.
FIELD_FRAMES = 8
# SDK discs leave the BIOS at about frame 855; the scene ends within 200 frames of it.
FRAMES = 1150
# FRT cycles a tick by TCR's CKS1-0 (SH7604 hardware manual, 11.2.6).
FRT_DIVISORS = {0: 8, 1: 32, 2: 128}
FNV_OFFSET = 0x811C9DC5
FNV_PRIME = 0x01000193
COSTS = ("copy", "lines", "columns", "off", "map", "flip", "fields")
# The ticks of writing a frame's line tables, once, with one field and with two.
FRAME_COSTS = ("one", "two")
COST_RE = re.compile(r"cost cks (\d+) calls (\d+) nothing (\d+) " +
	" ".join(r"%s (\d+)" % c for c in COSTS + FRAME_COSTS))
MAP_ASSERT = "page_plane: a map entry"
BACK = (4, 4, 4)
# NBG0's and NBG1's map of planes A to D at the start (page_planes' layout), and NBG0's after page_plane_map_set.
MAPS = ((0, 0, 1, 1), (2, 2, 2, 2))
SWAPPED = (1, 1, 0, 0)
# With 3 pages a copy, NBG0 shows page 2 and NBG1's plane of 2 pages the first two.
MAPS_ODD = ((2, 2, 2, 2), (0, 0, 0, 0))


def palette(number, code):
	"""main.c's two palettes, as 5-bit red, green, blue."""
	return (code * 2, 31 - code, 8) if number == 0 else (31 - code, 8, code * 2)


class Copy:
	"""A copy's content: the scene it holds, and the cells and names the few-cells steps changed."""

	def __init__(self, scene):
		self.scene = scene
		self.solid = {}
		self.names = {}

	def write(self, scene):
		self.__init__(scene)

	def few(self, k, page, column):
		self.solid[k] = 8 + k
		for i in range(FEW):
			self.names[(page, column + i * 2, 2 + k)] = k

	def name(self, page, cx, cy):
		"""(palette, cell) of a page's name."""
		if (page, cx, cy) in self.names:
			return 0, self.names[(page, cx, cy)]
		return page // 2, (cx + cy * 37 + page * 501 + self.scene * 131) % CELLS

	def code(self, cell, x, y):
		if cell in self.solid:
			return self.solid[cell]
		return (x + y * 3 + cell * 7 + self.scene * 5) & 15


def lines(f):
	"""main.c's line tables of frame f: (x, y) of each screen's line."""
	return (
		[((f * 3 + v) % 64, v + f * 2 + (8 if v & 16 else 0)) for v in range(LINES)],
		[(256 - v // 4 + f, v + f) for v in range(LINES)],
	)


def columns(f):
	"""main.c's column table of frame f, each screen's value by column."""
	return ([4 if (c + f) & 1 else 0 for c in range(41)], [(c + f) % 3 for c in range(41)])


def picture(copy, line, column, maps, screens):
	"""The RGBA of one picture. NBG0's plane is 1 x 1 pages and NBG1's 2 x 1 (ST-058-R2 p. 87): planes A B over C D.
	Each line's table gives x and the row shown (the vertical value is the line's own, scroll_plane's rules, p. 137);
	a column's value adds to the row. NBG1 has the priority; code 0 is transparent (p. 57)."""
	sizes = ((512, 512, 0), (1024, 512, 1))
	out = bytearray()
	cache = {}

	def dot(k, x, y):
		width, height, wide = sizes[k]
		plane = (x // width) % 2 + 2 * ((y // height) % 2)
		page = maps[k][plane] + ((x % width) // 512 if wide else 0)
		cx, cy = (x % 512) // 8, (y % 512) // 8
		key = (page, cx, cy)
		name = cache.get(key)
		if name is None:
			name = cache[key] = copy.name(page, cx, cy)
		code = copy.code(name[1], x % 8, y % 8)
		return None if code == 0 else palette(name[0], code)

	for v in range(LINES):
		for h in range(WIDTH):
			colour = None
			for k in screens:
				x, y = line[k][v]
				if column is not None:
					y += column[k][h // 8]
				colour = dot(k, x + h, y)
				if colour is not None:
					break
			r, g, b = colour if colour is not None else BACK
			out += bytes((r << 3, g << 3, b << 3, 255))
	return bytes(out)


def fnv1a(data):
	h = FNV_OFFSET
	for byte in data:
		h = ((h ^ byte) * FNV_PRIME) & 0xFFFFFFFF
	return h


def field_lines(f):
	"""main.c's _fields_write: frame f's lines, a screen with x alone showing row v on line v (the vertical scroll
	register is 0)."""
	both = lines(f)
	alone = ((f & 1) != 0, (f & 2) != 0)
	return tuple([(x, v) for v, (x, _) in enumerate(both[k])] if alone[k] else both[k] for k in range(2))


def pictures(variant):
	"""Every picture of the scene, in order, as (name, RGBA). variant "one_copy" has both copies in one, "nbg1_alone"
	only NBG1 with the few names in its pages."""
	out = []
	if variant == "line_fields":
		a = Copy(0)
		return [("lines %d" % f, picture(a, field_lines(f), None, list(MAPS), (1, 0))) for f in range(FIELD_FRAMES + 1)]
	a, b = Copy(0), Copy(None)
	if variant == "one_copy":
		b = a
	alone = variant == "nbg1_alone"
	odd = variant in ("three_pages", "old_stride")
	screens = (1,) if alone else (1, 0)
	few = (2, 40) if alone else ((2, 3) if odd else (0, 3))
	maps = list(MAPS_ODD if odd else MAPS)
	out.append(("start", picture(a, lines(0), columns(0), maps, screens)))
	for k in range(1, FEW + 1):
		a.few(k, *few)
		out.append(("few %d" % k, picture(a, lines(0), columns(0), maps, screens)))
	b.write(1)
	out.append(("the other copy", picture(b, lines(1), columns(1), maps, screens)))
	out.append(("columns off", picture(b, lines(1), None, maps, screens)))
	for k in range(1, FEW + 1):
		b.few(k, *few)
		out.append(("few %d of the other copy" % k, picture(b, lines(1), None, maps, screens)))
	if alone:
		maps[1] = (0, 0, 0, 0)
	else:
		maps[0] = SWAPPED
	out.append(("map changed", picture(b, lines(1), None, maps, screens)))
	a.write(2)
	out.append(("back to the first copy", picture(a, lines(2), columns(2), maps, screens)))
	return out


def run_disc(args, run, cue, out, frames):
	out.mkdir(parents=True, exist_ok=True)
	png, hashes, reads, sci = out / "frame.png", out / "hashes.txt", out / "reads.txt", out / "sci.txt"
	for path in (hashes, reads, sci):
		path.unlink(missing_ok=True)
	code, fail_lines, stderr = framecheck.run_emulator(run, cue, frames, str(png), None, str(out / "dump"),
		["--frame-hashes", hashes, "--vdp2-reads", reads, "--sci-out", sci])
	if code != 0:
		sys.stderr.write(stderr)
		raise SystemExit("page_planes: the emulator ended with %d %s" % (code, fail_lines))
	return png, hashes, reads, sci, stderr


def sci_text(path):
	"""The master's bytes of --sci-out's lines "<frame> <cpu> <cycle> <byte>"."""
	data = bytearray()
	for line in path.read_text().splitlines():
		fields = line.split()
		if len(fields) >= 4 and fields[1] == "master":
			data.append(int(fields[3], 16))
	return data.decode("ascii", "replace")


def costs(path):
	m = COST_RE.search(sci_text(path))
	if m is None:
		return None
	values = [int(v) for v in m.groups()]
	cks, calls, nothing = values[0:3]
	scale = FRT_DIVISORS[cks] / calls
	figures = {name: round((ticks - nothing) * scale) for name, ticks in zip(COSTS, values[3:])}
	for name, ticks in zip(FRAME_COSTS, values[3 + len(COSTS):]):
		figures["a frame's tables with %s field%s" % (name, "s" if name == "two" else "")] = ticks * FRT_DIVISORS[cks]
	return figures


def main(argv):
	parser = argparse.ArgumentParser(description="The screens a program writes (#1146).")
	parser.add_argument("build", help="the folder with the discs (build/<sdk>/tests/page_planes)")
	parser.add_argument("--control", choices=["shown", "map", "old_stride", "kept_fields"], default=None,
		help="run that control disc only")
	parser.add_argument("--variant", choices=["one_copy", "nbg1_alone", "three_pages", "line_fields"], default=None,
		help="run that disc instead")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/page_planes_out)")
	chipcheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	run = framecheck.resolve_run(args)
	print("emulator: %s" % run)
	build = pathlib.Path(args.build)
	name = "page_planes" if args.control is None else "page_planes_control_" + args.control
	if args.variant:
		name = "page_planes_" + args.variant
	out = (pathlib.Path(args.out) if args.out else build / "page_planes_out") / name
	png, hashes, reads, sci, stderr = run_disc(args, run, str(build / (name + ".cue")), out, FRAMES)

	if args.control == "map":
		vram = (out / "dump" / "vdp2-vram.bin").read_bytes()
		screen = " ".join(line.strip() for line in chipcheck.dbgio_text(vram) if line.strip())
		# dbgio wraps the assert's line, so blanks are left out.
		if "".join(MAP_ASSERT.split()) in "".join(screen.split()):
			print("control map: failed as it must: %s" % screen)
			return 0
		print("control map: no assert of the layer on the screen: %r" % screen)
		return 1

	expected = pictures({"old_stride": "old_stride", "kept_fields": "line_fields"}.get(args.control, args.variant))
	want = [(n, fnv1a(rgba)) for n, rgba in expected]
	names = {}
	for n, h in want:
		names.setdefault(h, n)
	if len(names) != len(want):
		print("FAIL two of the expected pictures are the same, so the order can't be judged")
		return 1
	frames = [(int(f[0]), int(f[1], 16)) for f in (line.split() for line in hashes.read_text().splitlines()) if f]
	start = next((i for i, (_, h) in enumerate(frames) if h == want[0][1]), None)
	if start is None:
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
	left_out = [line for line in reads.read_text().splitlines() if " left-out " in line and
		int(line.split()[0]) >= frames[start][0]]
	failed = False
	if strange and args.variant != "one_copy":
		print("FAIL %d frames are none of the pictures: %s" % (len(strange), strange[:12]))
		failed = True
	got, wanted = [n for n, _, _ in seen], [n for n, _ in want]
	if args.variant == "one_copy":
		# The first copy's steps in order, and the last picture; a picture written in place passes through others.
		ok = got[:FEW + 1] == wanted[:FEW + 1] and got[-1] == wanted[-1]
	else:
		ok = got == wanted
	if not ok:
		print("FAIL the pictures seen are not the %d expected, in order" % len(want))
		failed = True
	if left_out:
		print("FAIL the VDP2 left a screen without its reads: %s" % left_out[:4])
		failed = True
	w, h, rgba = framecheck.read_rgba(str(png))
	differ = sum(1 for i in range(0, len(rgba), 4) if rgba[i:i + 3] != expected[-1][1][i:i + 3])
	if differ:
		print("FAIL the last frame differs from the last picture in %d dots" % differ)
		failed = True
	figures = costs(sci)
	print("cycles a call: %s" % (", ".join("%s %d" % (k, v) for k, v in figures.items()) if figures else "not printed"))
	if args.control == "old_stride":
		# The frames up to the flip are whole; from it on the 2 x 1 plane shows the page before its own.
		if strange and [n for n, _, _ in seen][:FEW + 1] == [n for n, _ in want][:FEW + 1]:
			print("control old_stride: failed as it must, %d frames of none of the pictures" % len(strange))
			return 0
		print("control old_stride: it must show the first pictures and then none of the rest")
		return 1
	if args.control == "kept_fields":
		if strange and seen and seen[0][0] == want[0][0]:
			print("control kept_fields: failed as it must, %d frames of none of the pictures" % len(strange))
			return 0
		print("control kept_fields: it must show the first picture and then others that aren't any")
		return 1
	if args.control == "shown":
		if strange:
			print("control shown: failed as it must, %d frames of mixed pictures" % len(strange))
			return 0
		print("control shown: every frame was whole, it must show a mix")
		return 1
	if figures is None:
		print("FAIL the disc printed no costs")
		failed = True
	print("page_planes: %s" % ("failed" if failed else "passed"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
