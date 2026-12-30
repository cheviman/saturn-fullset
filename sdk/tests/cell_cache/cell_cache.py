# Name:         cell_cache.py
# Description:  The test of the cell cache (#1223, liblayer2d's cell_cache.h). main.c's map and scene are written out
#               again here and every picture is drawn whole from them: the frames the emulator composes
#               (--frame-hashes) must be those pictures, or black with the display off, and no other, in order, each at
#               least once, from the first one on. --vdp2-reads must report no screen left without its reads, and the
#               disc's counts must show cells evicted and refused, and none left missing. A control disc must fail by the
#               pictures. The disc's costs are printed.
# Version:      0.1.0
# Created:      29-12-2026
# Modified:     29-12-2026
# Author:       Sebastian Toyos

import argparse
import concurrent.futures
import os
import pathlib
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import chipcheck
import framecheck

# main.c's numbers.
HEIGHT = 224
STAND_IN, BORDER = 0, 1
CELLS_PLAIN, CELLS_LATE = 1200, 300
LATE_COLUMN = 200
OUTSIDE = -2
SOLID_CODE, SOLID_PALETTE = 9, 4
NONE = -1
# SDK discs leave the BIOS at about frame 855; the longest disc ends within 1200 of it.
FRAMES = 2400
# FRT cycles a tick by TCR's CKS1-0 (SH7604 hardware manual, 11.2.6).
FRT_DIVISORS = {0: 8, 1: 32, 2: 128}
FNV_OFFSET = 0x811C9DC5
FNV_PRIME = 0x01000193
COST_RE = re.compile(r"cost cks (\d+) cells (\d+) load (\d+) steps (\d+) scroll (\d+) still (\d+)")
STATS_RE = re.compile(r"stats places (\d+) used (\d+) loads (\d+) prefetches (\d+) evictions (\d+) refusals (\d+) "
	r"full (\d+) missing (\d+)")


class Scene:
	"""The map as main.c's _cell_at answers it, and what has arrived."""

	def __init__(self, side, width, planes):
		self.side, self.width, self.planes = side, width, planes
		self.arrived = True
		self.changes = {}
		self.x = self.y = 0
		self.views = []

	def cell(self, plane, x, y):
		if (plane, x, y) in self.changes:
			return self.changes[(plane, x, y)]
		if x < OUTSIDE or y < OUTSIDE:
			return NONE if plane == 0 else BORDER
		if plane == 1 and ((x * 5 + y * 3) & 0xFFFFFFFF) % 7 == 0:
			return NONE
		h = (x * 7919 + y * 104729 + plane * 31337) & 0xFFFFFFFF
		h ^= h >> 7
		if x >= LATE_COLUMN and ((x + y) & 0xFFFFFFFF) % 3 == 0:
			return CELLS_PLAIN + h % CELLS_LATE
		return 2 + h % (CELLS_PLAIN - 2)

	def view(self):
		"""What the picture of the view holds: each plane's characters in sight, as (cell, character)."""
		side = self.side
		x0, y0 = self.x // 8, self.y // 8
		names = []
		for plane in range(self.planes):
			rows = []
			for ny in range(y0, y0 + HEIGHT // 8 + 1):
				row = []
				for nx in range(x0, x0 + self.width // 8 + 1):
					cx, cy = nx // side, ny // side
					c = self.cell(plane, cx, cy)
					i = (ny - cy * side) * side + (nx - cx * side)
					if c >= CELLS_PLAIN and not self.arrived:
						c = STAND_IN if plane == 0 else NONE
					row.append((c, i))
				rows.append(row)
			names.append(rows)
		self.views.append((self.x % 8, self.y % 8, names))


def scene(side, width, planes):
	"""main.c's scene: every view whose picture is shown, in order."""
	s = Scene(side, width, planes)

	def scroll(dx, dy, steps):
		for _ in range(steps):
			s.x += dx
			s.y += dy
			s.view()

	def jump(x, y):
		s.x, s.y = x, y
		s.view()

	jump(3, 5)
	scroll(5, 0, 6)
	scroll(0, 3, 6)
	scroll(16, 16, 20)
	scroll(-16, 0, 12)
	scroll(0, -16, 14)
	scroll(-13, -11, 16)
	scroll(16, 8, 8)
	s.arrived = False
	jump(LATE_COLUMN * side * 8 + 11, 301)
	scroll(8, 0, 4)
	s.arrived = True
	s.view()
	scroll(7, 9, 4)
	cx, cy = s.x // (side * 8), s.y // (side * 8)
	s.changes[(0, cx + 2, cy + 1)] = 7
	s.changes[(planes - 1, cx + 3, cy + 3)] = NONE
	s.changes[(0, cx + width // (side * 8) + 4, cy + 2)] = 9
	s.view()
	scroll(16, 0, 14)
	jump(3, 5)
	jump(-700, -400)
	jump(100, -60)
	scroll(16, 16, 10)
	scroll(-1, -1, 10)
	return s.views


def colour(palette, code):
	"""main.c's palettes, as RGBA."""
	return bytes((((code * 2) & 31) << 3, ((palette * 7 + code) & 31) << 3, ((palette * 5 + 31 - code) & 31) << 3,
		255))


def code_of(cell, character, x, y):
	if y == 0:
		return (cell >> (4 * (3 - x // 2))) & 15
	if y == 1:
		return (character >> (4 * (1 - x // 4))) & 15
	return (cell * 7 + character * 3 + x + y * 2) & 15


def dots(plane, name, y, cache):
	"""The 8 colours of row y of a name of a plane, None where it is transparent."""
	cell, character = name
	key = (plane, cell, character, y)
	row = cache.get(key)
	if row is None:
		if cell == NONE:
			row = [colour(SOLID_PALETTE, SOLID_CODE) if plane == 0 else None] * 8
		else:
			palette = (cell + character) % 4
			codes = [code_of(cell, character, x, y) for x in range(8)]
			row = [None if plane == 1 and c == 0 else colour(palette, c) for c in codes]
		cache[key] = row
	return row


def picture(view, width):
	fx, fy, names = view
	cache, rows, out = {}, {}, []
	for v in range(HEIGHT):
		ny, y = divmod(v + fy, 8)
		key = (y,) + tuple(tuple(plane[ny]) for plane in names)
		line = rows.get(key)
		if line is None:
			line = []
			for n in range(len(names[0][ny])):
				under = dots(0, names[0][ny][n], y, cache)
				if len(names) == 2:
					over = dots(1, names[1][ny][n], y, cache)
					line += [o if o is not None else u for o, u in zip(over, under)]
				else:
					line += under
			line = rows[key] = b"".join(line[fx:fx + width])
		out.append(line)
	return b"".join(out)


def fnv1a(data):
	h = FNV_OFFSET
	for byte in data:
		h = ((h ^ byte) * FNV_PRIME) & 0xFFFFFFFF
	return h


def sci_text(path):
	"""The master's bytes of --sci-out's lines "<frame> <cpu> <cycle> <byte>"."""
	data = bytearray()
	for line in path.read_text().splitlines():
		fields = line.split()
		if len(fields) >= 4 and fields[1] == "master":
			data.append(int(fields[3], 16))
	return data.decode("ascii", "replace")


def run_disc(run, cue, out, frames):
	out.mkdir(parents=True, exist_ok=True)
	png, hashes, reads, sci = out / "frame.png", out / "hashes.txt", out / "reads.txt", out / "sci.txt"
	for path in (png, hashes, reads, sci):
		path.unlink(missing_ok=True)
	code, fail_lines, stderr = framecheck.run_emulator(run, cue, frames, str(png), None, str(out / "dump"),
		["--frame-hashes", hashes, "--vdp2-reads", reads, "--sci-out", sci])
	if code != 0:
		sys.stderr.write(stderr)
		raise SystemExit("cell_cache: the emulator ended with %d %s" % (code, fail_lines))
	return png, hashes, reads, sci


def judge(name, side, width, planes, args, run, build):
	"""Runs a disc and returns (whether its pictures are the expected ones, the lines to print, its counts)."""
	out = (pathlib.Path(args.out) if args.out else build / "cell_cache_out") / name
	png, hashes, reads, sci = run_disc(run, str(build / (name + ".cue")), out, FRAMES)
	said = []
	text = sci_text(sci)
	m = COST_RE.search(text)
	if m:
		cks, cells, load, steps, scroll, still = (int(v) for v in m.groups())
		d = FRT_DIVISORS[cks]
		said.append("cycles: a cell loaded %d, a picture 16 dots further %d, a still one %d" %
			(load * d // cells, scroll * d // steps, still * d))
	s = STATS_RE.search(text)
	stats = dict(zip(("places", "used", "loads", "prefetches", "evictions", "refusals", "full", "missing"),
		(int(v) for v in s.groups()))) if s else None
	said.append("counts: %s" % stats)
	if "done" not in text:
		said.append("FAIL the disc did not reach its end")
		return None, said, stats

	with concurrent.futures.ThreadPoolExecutor(16) as pool:
		pictures = list(pool.map(lambda v: fnv1a(picture(v, width)), scene(side, width, planes)))
	want = [h for i, h in enumerate(pictures) if i == 0 or h != pictures[i - 1]]
	black = fnv1a(b"\0\0\0\xff" * (width * HEIGHT))
	frames = [(int(f[0]), int(f[1], 16)) for f in (line.split() for line in hashes.read_text().splitlines()) if f]
	start = next((i for i, (_, h) in enumerate(frames) if h == want[0]), None)
	if start is None:
		said.append("FAIL no frame is the first picture")
		return False, said, stats
	known = set(want)
	seen, strange = [], []
	for number, h in frames[start:]:
		if h == black:
			continue
		if h not in known:
			strange.append(number)
		elif not seen or seen[-1] != h:
			seen.append(h)
	said.append("%d pictures expected, %d seen, frames %d to %d" % (len(want), len(seen), frames[start][0],
		frames[-1][0]))
	ok = True
	if strange:
		said.append("FAIL %d frames are none of the pictures, first %s" % (len(strange), strange[:8]))
		ok = False
	if seen != want:
		first = next((i for i, (a, b) in enumerate(zip(seen, want)) if a != b), min(len(seen), len(want)))
		said.append("FAIL the pictures seen are not the expected ones in order, from picture %d" % first)
		ok = False
	left_out = [line for line in reads.read_text().splitlines() if " left-out " in line and
		int(line.split()[0]) >= frames[start][0]]
	if left_out:
		said.append("FAIL the VDP2 left a screen without its reads: %s" % left_out[:4])
		ok = False
	return ok, said, stats


def main(argv):
	parser = argparse.ArgumentParser(description="The cell cache (#1223).")
	parser.add_argument("build", help="the folder with the discs (build/<sdk>/tests/cell_cache)")
	parser.add_argument("--only", action="append", default=None, help="run these discs only")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/cell_cache_out)")
	chipcheck.add_emulator_args(parser)
	args = parser.parse_args(argv)
	run = framecheck.resolve_run(args)
	print("emulator: %s" % run)
	build = pathlib.Path(args.build)
	discs = [("cell_cache_%d_%d_%d" % (side, width, planes), side, width, planes, False)
		for side in (3, 6) for width in (320, 640) for planes in (1, 2)]
	discs.append(("cell_cache_3_320_2_256", 3, 320, 2, False))
	discs += [("cell_cache_control_%s_%d" % (c, side), side, 320, 2, True)
		for c in ("take_shown", "no_partial") for side in (3, 6)]
	failed = False
	for name, side, width, planes, control in discs:
		if args.only and name not in args.only:
			continue
		ok, said, stats = judge(name, side, width, planes, args, run, build)
		if control:
			verdict = "failed as it must" if ok is False else "FAIL the control passed or did not run"
			failed |= ok is not False
		else:
			counts = stats is not None and stats["evictions"] > 0 and stats["refusals"] > 0 and \
				stats["missing"] == 0 and stats["loads"] > stats["places"]
			if ok and not counts:
				said.append("FAIL the counts: cells must be evicted and refused, and none left missing")
			verdict = "passed" if ok and counts else "FAILED"
			failed |= not (ok and counts)
		print("%s: %s" % (name, verdict))
		for line in said:
			print("\t" + line)
	print("cell_cache: %s" % ("failed" if failed else "passed"))
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
