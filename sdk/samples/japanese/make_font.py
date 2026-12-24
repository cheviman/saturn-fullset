# Name:         make_font.py
# Description:  Writes the Japanese sample's font files (#696), BDF fonts of 16x16 glyphs, 8x16 the half-width ones.
#               fonts/codes.bdf, the repository's, isn't a typeface: it draws a character as its code point, four
#               hexadecimal digits in a frame, so every character has a shape of its own that says which it is; ASCII is
#               dbgio's default font (sdk/tests/text/make_font.py's reading of it, MIT). It holds ja.po's characters and
#               EXTRA's, which ja.po doesn't use and the build must leave out. codes_moved.bdf is the control: one dot of
#               one glyph moved.
#               --hex <unifont.hex> writes a font of the same characters from GNU Unifont's .hex file instead (OFL 1.1 or
#               GPL 2 with its font exception: not the repository's to ship as CC0).
#               It writes sjis/ja.po too, ja.po in Shift-JIS.
# Version:      0.1.0
# Created:      24-12-2026
# Modified:     24-12-2026
# Author:       Sebastian Toyos
#
#     py sdk/samples/japanese/make_font.py [--hex <unifont.hex> --out <font.bdf>]

import argparse
import importlib.util
import pathlib
import unicodedata

HERE = pathlib.Path(__file__).resolve().parent
TESTS = HERE.parent.parent / "tests"

GLYPH_HEIGHT = 16
FULL_WIDTH = 16
HALF_WIDTH = 8
# The rows under the baseline, of 16: Unifont's.
DESCENT = 2
# Characters ja.po hasn't: the kana's rest and a few kanji.
EXTRA = "ぁぃぅぇぉゎゐゑをんァィゥェォヮヰヱヲンヴヵヶ々〆龍鬱薔薇憂檸檬麒麟"
# The control: the glyph's first row with a dot has its first dot moved one column right.
MOVED = "海"

# A hexadecimal digit, 5 rows of 3 dots.
ROWS = {
	"0": (7, 5, 5, 5, 7), "1": (2, 6, 2, 2, 7), "2": (7, 1, 7, 4, 7), "3": (7, 1, 3, 1, 7),
	"4": (5, 5, 7, 1, 1), "5": (7, 4, 7, 1, 7), "6": (7, 4, 7, 5, 7), "7": (7, 1, 2, 2, 2),
	"8": (7, 5, 7, 5, 7), "9": (7, 5, 7, 1, 7), "A": (2, 5, 7, 5, 5), "B": (6, 5, 6, 5, 6),
	"C": (3, 4, 4, 4, 3), "D": (6, 5, 5, 5, 6), "E": (7, 4, 6, 4, 7), "F": (7, 4, 6, 4, 4),
}


def load(path, name):
	spec = importlib.util.spec_from_file_location(name, str(path))
	module = importlib.util.module_from_spec(spec)
	spec.loader.exec_module(module)
	return module


def half_width(ch):
	return unicodedata.east_asian_width(ch) in ("H", "Na", "N")


def code_glyph(ch):
	"""The character's code point in a frame, as rows of 0 and 1: two digits over two."""
	width = HALF_WIDTH if half_width(ch) else FULL_WIDTH
	rows = [[0] * width for _ in range(GLYPH_HEIGHT)]
	if width == FULL_WIDTH:
		for i in range(1, 15):
			rows[1][i] = rows[14][i] = rows[i][1] = rows[i][14] = 1
	xs = (3, 9) if width == FULL_WIDTH else (0, 4)
	for i, digit in enumerate("%04X" % ord(ch)):
		for y, bits in enumerate(ROWS[digit]):
			for x in range(3):
				if bits >> (2 - x) & 1:
					rows[(3 if i < 2 else 9) + y - (width == HALF_WIDTH)][xs[i % 2] + x] = 1
	return rows


def ascii_glyph(font, source, ch):
	return [[int(d) for d in row] for row in source.source_glyph(font, ord(ch)) for _ in range(2)]


def bdf(name, comment, glyphs):
	out = ["STARTFONT 2.1", "COMMENT " + comment, "FONT " + name, "SIZE 16 72 72",
		"FONTBOUNDINGBOX 16 16 0 %d" % -DESCENT, "STARTPROPERTIES 2", "FONT_ASCENT %d" % (GLYPH_HEIGHT - DESCENT),
		"FONT_DESCENT %d" % DESCENT, "ENDPROPERTIES", "CHARS %d" % len(glyphs)]
	for ch, rows in glyphs:
		width = len(rows[0])
		out += ["STARTCHAR U+%04X" % ord(ch), "ENCODING %d" % ord(ch), "SWIDTH %d 0" % (width * 1000 // GLYPH_HEIGHT),
			"DWIDTH %d 0" % width, "BBX %d %d 0 %d" % (width, GLYPH_HEIGHT, -DESCENT), "BITMAP"]
		out += ["%0*X" % (width // 4, int("".join(map(str, row)), 2)) for row in rows]
		out.append("ENDCHAR")
	return "\n".join(out + ["ENDFONT", ""])


def hex_glyphs(path, chars):
	want = {"%04X" % ord(ch): ch for ch in chars}
	glyphs = []
	with open(path, encoding="ascii") as f:
		for line in f:
			code, bits = line.strip().split(":")
			if code in want:
				digits = len(bits) // GLYPH_HEIGHT
				glyphs.append((want.pop(code), [[int(b) for b in format(int(bits[i:i + digits], 16), "0%db" % (digits * 4))]
					for i in range(0, len(bits), digits)]))
	assert not want, "not in %s: %s" % (path, " ".join(want))
	return glyphs


def main():
	parser = argparse.ArgumentParser(description="Write the Japanese sample's font files.")
	parser.add_argument("--hex", help="GNU Unifont's .hex file, to make a font from")
	parser.add_argument("--out", help="where --hex's font goes")
	args = parser.parse_args()

	po = load(TESTS / "text" / "text.py", "text_check")
	strings = po._read_po(str(HERE / "ja.po"))
	chars = sorted((set("".join(text for _, text in strings)) - {"\n"}) | set(EXTRA))
	if args.hex:
		with open(args.out, "w", encoding="ascii", newline="\n") as f:
			f.write(bdf("unifont-japanese", "made by make_font.py from GNU Unifont, OFL 1.1", hex_glyphs(args.hex, chars)))
		return

	source = load(TESTS / "text" / "make_font.py", "text_make_font")
	font = source.source_font()
	glyphs = [(ch, ascii_glyph(font, source, ch) if ord(ch) < 0x7F else
		[[0] * FULL_WIDTH] * GLYPH_HEIGHT if ch == "　" else code_glyph(ch)) for ch in chars]
	comment = "made by make_font.py: each character is its code point in hexadecimal"
	(HERE / "fonts" / "codes.bdf").write_text(bdf("codes", comment, glyphs), encoding="ascii", newline="\n")
	moved = [(ch, [list(row) for row in rows]) for ch, rows in glyphs]
	row = next(row for ch, rows in moved if ch == MOVED for row in rows if any(row))
	x = row.index(1)
	row[x], row[-1] = 0, 1
	(HERE / "fonts" / "codes_moved.bdf").write_text(bdf("codes", comment + ", a dot of U+%04X moved" % ord(MOVED), moved),
		encoding="ascii", newline="\n")
	text = (HERE / "ja.po").read_text(encoding="utf-8")
	assert text.count("charset=UTF-8") == 1
	(HERE / "sjis" / "ja.po").write_bytes(text.replace("charset=UTF-8", "charset=Shift_JIS").encode("cp932"))
	print("codes.bdf: %d glyphs, %d of them not in ja.po" % (len(glyphs), len(set(EXTRA) - set("".join(t for _, t in strings)))))


if __name__ == "__main__":
	main()
