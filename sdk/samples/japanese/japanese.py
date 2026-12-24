# Name:         japanese.py
# Description:  Checks the Japanese sample's discs (#696, #1008). It draws every page from ja.po and the font file alone, by
#               line breaking rules of its own, and looks for the pages' frames, whole, in the hashes of a run's frames
#               (the native's --frame-hashes): each page in its turn, for PAGE_FRAMES frames, with nothing between two of
#               them.
#               --small is japanese_small's: the pages before the first one over the cache are drawn, and that one stops
#               the program on drawTextFont's assert, with nothing of it drawn. --plane <glyphs> is the scroll screen's
#               (japanese_plane*), with room for so many: the same frames, but for an empty one between two pages that
#               don't fit in the room together, and a page over it is never shown, not even in part, over a red screen.
#               --same <disc> checks that the other disc's program and strings are byte for byte the same
#               (japanese_sjis). Before that, the font the build made holds the characters ja.po uses and no other.
# Version:      0.3.0
# Created:      24-12-2026
# Modified:     24-12-2026 (0.2.0: the sample is on libgame2d, #1009; 0.3.0: --plane, #1008)
# Author:       Sebastian Toyos
#
#     py sdk/samples/japanese/japanese.py build/sdk/samples/japanese/japanese.cue --same .../japanese_sjis.cue
#     py sdk/samples/japanese/japanese.py build/sdk/samples/japanese/japanese_small.cue --small
#     py sdk/samples/japanese/japanese.py build/sdk/samples/japanese/japanese_moved.cue          (control: fails)
#     py sdk/samples/japanese/japanese.py build/sdk/samples/japanese/japanese_plane.cue --plane 240
#     py sdk/samples/japanese/japanese.py build/sdk/samples/japanese/japanese_plane_all.cue --plane 660
#     py sdk/samples/japanese/japanese.py build/sdk/samples/japanese/japanese_plane_small.cue --plane 60
#     py sdk/samples/japanese/japanese.py build/sdk/samples/japanese/japanese_plane_moved.cue --plane 240  (control: fails)

import argparse
import importlib.util
import pathlib
import re
import sys
import unicodedata

HERE = pathlib.Path(__file__).resolve().parent
TESTS = HERE.parent.parent / "tests"
sys.path.insert(0, str(TESTS))
import chipcheck
import framecheck

# main.c's: change one, change the other.
SCREEN = (320, 224)
PAGE_X, PAGE_Y, PAGE_WIDTH = 16, 8, 288
PAGE_FRAMES = 60
# A new page's first frame copies its glyphs, and may take more than a field: the one before stays that much longer.
LATE_FIELDS = 2
BACK = (2, 4, 10)
# plane.c's under a page there is no room for.
BACK_FULL = (16, 0, 0)
INK = (31, 31, 31)
GLYPH = 16
# CMakeLists.txt's.
CACHE, CACHE_SMALL = 240, 64
# What the assert says (libgame2d's font_cache.c).
FULL = "drawTextFont: more different characters in a frame than loadFontCache was told"
# The BIOS and the disc's boot take the first (855 on the native), then a turn of every page.
BOOT_FRAMES = 960

SPACES = " 　"
# The rules, from "Requirements for Japanese Text Layout" (W3C JLREQ, 3.1.7 and 3.1.8, which describe JIS X 4051): the
# characters a line doesn't start with, and the ones it doesn't end with.
NOT_FIRST = set("、。，．・：；？！゛゜ヽヾゝゞ々ー〜～」』）】］｝〉》〕"
	"ぁぃぅぇぉっゃゅょゎァィゥェォッャュョヮヵヶ｡｣､･ｧｨｩｪｫｬｭｮｯｰﾞﾟ" "!),.:;?]}")
NOT_LAST = set("「『（【［｛〈《〔｢" "([{")

_spec = importlib.util.spec_from_file_location("text_check", str(TESTS / "text" / "text.py"))
_text = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_text)


def read_bdf(path):
	"""{character: (advance, rows of 0 and 1, GLYPH of them)} of a BDF whose glyphs' boxes are whole cells."""
	font = {}
	body = pathlib.Path(path).read_text(encoding="ascii")
	descent = int(re.search(r"^FONT_DESCENT (\d+)", body, re.M).group(1))
	for block in body.split("STARTCHAR ")[1:]:
		code = int(re.search(r"^ENCODING (\d+)", block, re.M).group(1))
		advance = int(re.search(r"^DWIDTH (\d+)", block, re.M).group(1))
		width, height, left, bottom = map(int, re.search(r"^BBX (-?\d+) (-?\d+) (-?\d+) (-?\d+)", block, re.M).groups())
		assert (height, left, bottom) == (GLYPH, 0, -descent), "U+%04X's box isn't the cell" % code
		lines = block[block.index("BITMAP") + 6:block.index("ENDCHAR")].split()
		font[chr(code)] = (advance, [[int(b) for b in format(int(line, 16), "0%db" % (4 * len(line)))[:width]]
			for line in lines])
	return font


def japanese(ch):
	return unicodedata.east_asian_width(ch) in ("W", "F", "H")


def may_break(before, after):
	if before in SPACES:
		return after not in SPACES and after not in NOT_FIRST
	return after not in SPACES and (japanese(before) or japanese(after)) and before not in NOT_LAST and \
		after not in NOT_FIRST


def wrap(text, font, width):
	"""The lines, each the longest that ends at a place it may; the spaces at its end aren't counted nor kept."""
	lines = []
	for paragraph in text.split("\n"):
		while True:
			def dots(n):
				return sum(font[ch][0] for ch in paragraph[:n].rstrip(SPACES))
			if dots(len(paragraph)) <= width or len(paragraph.rstrip(SPACES)) == 1:
				lines.append(paragraph)
				break
			ends = [n for n in range(1, len(paragraph)) if dots(n) <= width]
			if not ends:
				# A character wider than the line is one, with the spaces after it.
				ends = [len(paragraph) - len(paragraph[1:].lstrip(SPACES))]
			good = [n for n in ends if may_break(paragraph[n - 1], paragraph[n]) and paragraph[:n].strip(SPACES)]
			n = max(good or ends)
			lines.append(paragraph[:n].rstrip(SPACES) or paragraph[:n])
			paragraph = paragraph[n:]
	return lines


def draw(lines, font, back=BACK):
	rows = [[back] * SCREEN[0] for _ in range(SCREEN[1])]
	for i, line in enumerate(lines):
		x = PAGE_X
		for ch in line:
			advance, glyph = font[ch]
			for dy, bits in enumerate(glyph):
				for dx, bit in enumerate(bits):
					if bit and x + dx < SCREEN[0] and PAGE_Y + i * GLYPH + dy < SCREEN[1]:
						rows[PAGE_Y + i * GLYPH + dy][x + dx] = INK
			x += advance
	return rows


def fnv(rows):
	"""The native's hash of a frame: FNV-1a, 32 bits, of its RGBA."""
	value = 0x811C9DC5
	for row in rows:
		for dot in row:
			for v in (dot[0] << 3, dot[1] << 3, dot[2] << 3, 255):
				value = (value ^ v) * 0x01000193 & 0xFFFFFFFF
	return "%08x" % value


def glyphs_of(text):
	return set(text) - set(SPACES) - {"\n"}


def font_check(cue, texts):
	"""The font the build made holds what the pages use, and the character a missing one shows as nothing."""
	made = (cue.parent / (cue.stem + ".assets") / "kanji.c").read_text(encoding="utf-8")
	table = re.search(r"kanji_chars\[KANJI_GLYPHS\][^{]*\{([^}]*)\}", made).group(1)
	held = {chr(int(v, 16)) for v in re.findall(r"0x([0-9A-Fa-f]+)", table)}
	used = set("".join(texts)) - {"\n"}
	fails = []
	if held != used:
		fails.append("FAIL font: it holds %d characters, the pages use %d; %d not used, %d lacking" % (
			len(held), len(used), len(held - used), len(used - held)))
	if len(used) < 500:
		fails.append("FAIL pages: %d different characters, fewer than 500" % len(used))
	if not fails:
		print("ok   font: the %d characters the pages use and no other" % len(used))
	return fails


def runs_of(hashes):
	"""[hash, first frame, frames] of each run of equal frames."""
	runs = []
	for frame, value in hashes:
		if runs and runs[-1][0] == value:
			runs[-1][2] += 1
		else:
			runs.append([value, frame, 1])
	return runs


def main():
	parser = argparse.ArgumentParser(description="Check the Japanese sample's disc.")
	parser.add_argument("cue", type=pathlib.Path)
	parser.add_argument("--font", default=str(HERE / "fonts" / "codes.bdf"), help="the BDF the disc was built with")
	parser.add_argument("--small", action="store_true", help="the disc has japanese_small's cache")
	parser.add_argument("--plane", type=int, metavar="GLYPHS", help="a scroll screen's disc, with room for so many")
	parser.add_argument("--same", type=pathlib.Path, help="a disc whose program is the same bytes")
	parser.add_argument("--draw", type=pathlib.Path, help="write the expected pages here as PNG and stop")
	chipcheck.add_emulator_args(parser)
	args = parser.parse_args()
	sys.stdout.reconfigure(errors="backslashreplace")

	font = read_bdf(args.font)
	pages = _text._read_po(str(HERE / "ja.po"))
	drawn = [(name, draw(wrap(text, font, PAGE_WIDTH), font)) for name, text in pages]
	if args.draw:
		args.draw.mkdir(parents=True, exist_ok=True)
		for name, rows in drawn:
			chipcheck.write_png(str(args.draw / (name + ".png")), rows)
		return 0

	fails = font_check(args.cue, [text for _, text in pages])
	if args.same:
		one, other = (cue.with_suffix(".bin").read_bytes() for cue in (args.cue, args.same))
		if one != other:
			fails.append("FAIL same: %s's program isn't %s's" % (args.same.stem, args.cue.stem))
		else:
			print("ok   same: %s's program is %s's, %d bytes" % (args.same.stem, args.cue.stem, len(one)))

	out = args.cue.parent / (args.cue.stem + ".check")
	out.mkdir(exist_ok=True)
	hashes_file = out / "frames.txt"
	hashes_file.unlink(missing_ok=True)
	run = framecheck.resolve_run(args)
	frames = BOOT_FRAMES + (len(pages) + 1) * PAGE_FRAMES
	code, _, stderr = framecheck.run_emulator(run, args.cue, frames, out / "frame.png", None, out / "dump",
		["--frame-hashes", str(hashes_file)])
	if code != 0:
		print(stderr, file=sys.stderr)
		return 2
	runs = runs_of([(int(line.split()[0]), line.split()[1].lower()) for line in hashes_file.read_text().splitlines()])

	cache = args.plane or (CACHE_SMALL if args.small else CACHE)
	empty, red = fnv(draw([], font)), fnv(draw([], font, BACK_FULL))
	names = {empty: "empty", red: "red"}
	names.update((fnv(rows), name) for name, rows in drawn)
	want = []
	before = set()
	for (name, text), (_, rows) in zip(pages, drawn):
		glyphs = glyphs_of(text)
		if args.plane:
			# The screen's glyphs keep their places until the page is off it: where both don't fit, a frame is empty. A page
			# over the room is known to be so only then, too.
			full = len(glyphs) > cache
			waits = 1 if len(glyphs | before) > cache and before - glyphs else 0
			if waits:
				want.append((empty, waits))
			value = red if full else fnv(rows)
			if want and want[-1][0] == value:
				want[-1] = (value, want[-1][1] + PAGE_FRAMES)
			else:
				want.append((value, PAGE_FRAMES - waits))
			before = set() if full else glyphs
			continue
		if len(glyphs) > cache:
			break
		want.append((fnv(rows), PAGE_FRAMES))
	if not args.plane and args.small == (len(want) == len(pages)):
		fails.append("FAIL pages: %d of %d fit the cache of %d" % (len(want), len(pages), cache))

	first = next((i for i, r in enumerate(runs) if r[0] == want[0][0]), None)
	if first is None:
		fails.append("FAIL %s: its frame isn't in the run (%s)" % (names[want[0][0]], hashes_file))
	else:
		for i, (value, count) in enumerate(want):
			got = runs[first + i] if first + i < len(runs) else ["none", 0, 0]
			line = "%-11s %3d frames" % (names[value], count)
			# The page before the one that stops the program stays until the assert has the screen.
			last = args.small and i == len(want) - 1
			if got[0] != value or got[2] < count or (got[2] > count + LATE_FIELDS and not last):
				fails.append("FAIL %s: at frame %d %s for %d" % (line, got[1], names.get(got[0], got[0]), got[2]))
			else:
				print("ok   %s from %d, %d" % (line, got[1], got[2]))
	if args.small:
		seen = {value for value, _, _ in runs}
		late = [name for name, rows in drawn[len(want):] if fnv(rows) in seen]
		page = "".join("".join(chipcheck.dbgio_text((out / "dump" / "vdp2-vram.bin").read_bytes())).split())
		if late or "".join(FULL.split()) not in page:
			fails.append("FAIL full: %s, the screen says \"%s\"" % (", ".join(late) or "no page over the cache", page))
		else:
			print("ok   full: %s stops the program: %s" % (drawn[len(want)][0], FULL))
	for line in fails:
		print(line)
	print("japanese: " + ("%d FAIL" % len(fails) if fails else "all checks pass"))
	return 1 if fails else 0


if __name__ == "__main__":
	sys.exit(main())
