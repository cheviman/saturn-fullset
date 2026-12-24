"""
    Name:         satasset_japanese.py
    Description:  The test of satasset's Japanese text (#696), which satasset_test.py runs: every character of code page
                  932 through a Shift-JIS PO file and back to the bytes it was; a Shift-JIS PO file and characters file
                  giving byte for byte what the same files in UTF-8 give; the characters command, against the
                  characters Python counts in the strings; a sheet cut to the characters a file names; the width a
                  full-width character keeps; and what is refused: a byte that is no Shift-JIS, a string with more
                  characters than the font's cache, a character the sheet doesn't have.
    Version:      0.1.0
    Created:      24-12-2026
    Modified:     24-12-2026
    Author:       Sebastian Toyos

    The reference is Python's own cp932 codec and the strings below, never satasset's output or source.
"""

import os
import re

HEADER = 'msgid ""\nmsgstr "Content-Type: text/plain; charset=%s\\n"\n\n'
# A string with the characters whose second byte is an ASCII one that a PO reader looks for: 5CH in the first six
# (a backslash), 7CH in the next (a bar), beside real escapes.
TRAPS = "表示ソ能十予\\n\\\"ポ\\\" \\\\ ｱｲｳ ＡＢＣ"
STRINGS = (("title", "日本語のテスト、です。"), ("traps", TRAPS), ("ascii", "Score: 100"))


def po(strings, charset):
	return HEADER % charset + "".join('msgid "%s"\nmsgstr "%s"\n\n' % s for s in strings)


def write(folder, name, data):
	with open(os.path.join(folder, name), "wb") as f:
		f.write(data)


def read(folder, name):
	path = os.path.join(folder, name)
	if not os.path.exists(path):
		return b""
	with open(path, "rb") as f:
		return f.read()


def unescape(text):
	return re.sub(r"\\(.)", lambda m: {"n": "\n"}.get(m.group(1), m.group(1)), text)


def every_character():
	"""Every code of code page 932 that Python's codec knows and that is no control character, by lead byte."""
	rows = [[bytes((b,)) for b in range(0x20, 0x7F)], [bytes((b,)) for b in range(0xA1, 0xE0)]]
	for lead in list(range(0x81, 0xA0)) + list(range(0xE0, 0xFD)):
		row = []
		for trail in range(0x40, 0xFD):
			try:
				bytes((lead, trail)).decode("cp932")
			except UnicodeDecodeError:
				continue
			row.append(bytes((lead, trail)))
		if row:
			rows.append(row)
	return rows


def check(run, tmp, write_png):
	fails = []
	folder = os.path.join(tmp, "japanese")
	os.makedirs(folder, exist_ok=True)
	at = lambda name: os.path.join("japanese", name)

	def ran(name, r, code=0, holds=()):
		if r.returncode != code or any(h not in r.stderr for h in holds):
			fails.append("japanese %s: exit %d, expected %d naming %s; stderr %r" % (name, r.returncode, code, holds, r.stderr))
			return False
		return True

	# Every character there and back: a string for each lead byte.
	rows = every_character()
	escape = {b'"': b'\\"', b"\\": b"\\\\"}
	data = (HEADER % "Shift_JIS").encode("ascii")
	for i, row in enumerate(rows):
		data += b'msgid "row%d"\nmsgstr "' % i + b"".join(escape.get(c, c) for c in row) + b'"\n\n'
	write(folder, "all.po", data)
	if ran("all: characters", run("characters", at("all.txt"), at("all.po"))) and ran("all: strings",
			run("strings", at("all.txt"), at("all.c"), at("all.h"), "all", at("all.po"))):
		got = re.findall(r'^\t\t"(.*)",$', read(folder, "all.c").decode("utf-8"), re.M)
		count = again = 0
		for i, row in enumerate(rows):
			text = unescape(got[i]) if i < len(got) else ""
			if len(text) != len(row):
				fails.append("japanese all: string %d has %d characters, expected %d" % (i, len(text), len(row)))
				continue
			for code, char in zip(row, text):
				count += 1
				# The code page has some characters twice (NEC's and IBM's rows): both codes are one character, which
				# goes back to one of them, the same one Python's codec takes.
				back = char.encode("cp932")
				if back != code:
					again += 1
					if back.decode("cp932") != code.decode("cp932"):
						fails.append("japanese all: %s came back as %s" % (code.hex(), back.hex()))
		if count < 9000 or again > 400:
			fails.append("japanese all: %d characters, %d of them a second code; the test isn't looking at the code page"
				% (count, again))

	# The same strings in both encodings: the same C, byte for byte, with the files of the same name.
	utf8, sjis = os.path.join(folder, "utf8"), os.path.join(folder, "sjis")
	os.makedirs(utf8, exist_ok=True)
	os.makedirs(sjis, exist_ok=True)
	write(utf8, "ja.po", po(STRINGS, "UTF-8").encode("utf-8"))
	write(sjis, "ja.po", po(STRINGS, "Shift_JIS").encode("cp932"))
	for d in ("utf8", "sjis"):
		at_d = lambda name, d=d: os.path.join("japanese", d, name)
		ran(d + ": characters", run("characters", at_d("chars.txt"), at_d("ja.po")))
		ran(d + ": strings", run("strings", at_d("chars.txt"), at_d("text.c"), at_d("text.h"), "text", at_d("ja.po")))
	for name in ("chars.txt", "text.c", "text.h"):
		if not read(utf8, name) or read(utf8, name) != read(sjis, name):
			fails.append("japanese: %s from Shift-JIS isn't the one from UTF-8" % name)
	# What the characters command writes is what the strings use, and nothing else.
	used = sorted(set("".join(unescape(t) for _, t in STRINGS)) - {"\n"})
	got = read(utf8, "chars.txt").decode("utf-8")
	if sorted(got.replace("\n", "")) != used:
		fails.append("japanese characters: %r, expected %r" % (got, used))
	write(folder, "more.txt", "0123456789表\n".encode("cp932"))
	if ran("with", run("characters", at("with.txt"), at("utf8/ja.po"), "--with", at("more.txt"), "--encoding", "shift_jis")):
		got = read(folder, "with.txt").decode("utf-8")
		if sorted(got.replace("\n", "")) != sorted(set(used) | set("0123456789")):
			fails.append("japanese --with: %r" % got)

	# A sheet of five 16x16 glyphs, glyph g with g + 1 dots in its left columns: the three asked for, and their widths,
	# the full-width ones whole.
	sheet_chars = "Aあ。｡一"
	white, clear = (255, 255, 255, 255), (0, 0, 0, 0)
	write_png(os.path.join(tmp, "japanese", "sheet.png"),
		[[white if (x % 16) <= (x // 16) and y == 3 else clear for x in range(80)] for y in range(16)])
	write(folder, "sheet.txt", sheet_chars.encode("cp932"))
	write(folder, "only.txt", "｡あA".encode("cp932"))
	font = lambda *options: run("font", at("sheet.png"), at("sheet.txt"), at("font.c"), at("font.h"), "font", "--glyph",
		"16x16", "--encoding", "shift_jis", *options)
	if ran("only", font("--widths", "--only", at("only.txt"), "--cache", "2")):
		c, h = read(folder, "font.c").decode("ascii"), read(folder, "font.h").decode("ascii")
		values = lambda name: [int(v, 16) for v in re.findall(r"0x[0-9A-F]+",
			re.search(r" %s\[.*?\] .*?= \{(.*?)\};" % name, c, re.S).group(1))]
		kept = [ch for ch in sheet_chars if ch in "｡あA"]
		glyphs = values("font")
		if "#define FONT_GLYPHS 3\n" not in h or "#define FONT_CACHE_GLYPHS 2\n" not in h:
			fails.append("japanese only: the header says %s" % h)
		if values("font_chars") != sorted(ord(ch) for ch in kept):
			fails.append("japanese only: characters %s" % values("font_chars"))
		if values("font_widths") != [1, 16, 4]:
			fails.append("japanese only: widths %s, expected A 1, あ 16 (full width), ｡ 4" % values("font_widths"))
		for g, ch in enumerate(kept):
			row = glyphs[g * 128 + 3 * 8:g * 128 + 4 * 8]
			dots = [n for b in row for n in (b >> 4, b & 15)]
			if dots != [1] * (sheet_chars.index(ch) + 1) + [0] * (15 - sheet_chars.index(ch)):
				fails.append("japanese only: glyph %d isn't %s's: %s" % (g, ch, dots))

	write(folder, "missing.txt", "A漢".encode("cp932"))
	ran("only a character the sheet lacks", font("--only", at("missing.txt")), 1, ("missing.txt:1:2", "U+6F22"))
	ran("a cache past VRAM", font("--cache", "4096"), 1, ("4096 glyphs",))
	# "日本語のテスト、です。" has 11 different characters: a cache of 11 takes it, one of 10 can't draw it whole.
	strings = lambda cache: run("strings", at("utf8/chars.txt"), at("c.c"), at("c.h"), "c", at("utf8/ja.po"), "--cache", cache)
	largest = max((len(set(unescape(t)) - set("\n \u3000")), k) for k, t in STRINGS)
	ran("a cache that holds every string", strings(str(largest[0])))
	ran("a cache one short", strings(str(largest[0] - 1)), 1, (largest[1], "%d different characters" % largest[0]))
	# Not Shift-JIS: a lead byte alone at a line's end, and where it is; and Shift-JIS bytes under a UTF-8 header.
	bad = po(STRINGS, "Shift_JIS").encode("cp932").replace("です".encode("cp932"), "で".encode("cp932") + b"\x81 ")
	write(folder, "bad.po", bad)
	ran("a cut character", run("characters", at("bad.txt"), at("bad.po")), 1, ("bad.po:5:18", "0x81"))
	write(folder, "wrong.po", po(STRINGS[:1], "UTF-8").encode("cp932"))
	ran("Shift-JIS called UTF-8", run("characters", at("wrong.txt"), at("wrong.po")), 1, ("not UTF-8",))
	return fails
