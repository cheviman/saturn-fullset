#!/usr/bin/env python3
"""
Name:         dbgio_utf8.py
Description:  Runs the dbgio UTF-8 disc on the native emulator and checks the glyphs dbgio prints for
              each case in cases.h against the ones worked out here from the case's bytes, decoded as
              UTF-8 and mapped to CP437. The VDP2 must make dbgio's reads and no other (#344), in the
              control too.
Version:      0.1.2
Created:      24-11-2026
Modified:     16-12-2026 (0.1.2: frames counted from power on with the console drive's boot, #832),
              29-11-2026
Author:       Sebastian Toyos

Why it is built this way: dbgio prints to the VDP2's NBG3 page (64x32 cells at 0x7E000, font at 0x7C000);
each cell's pattern name holds the character's low 12 bits, and subtracting the font's base gives the
CP437 glyph. The script decodes each case's bytes with Python's UTF-8 decoder (errors="surrogateescape",
which keeps each byte of an invalid sequence as U+DC80+byte) and maps each code point to its CP437 glyph
or 0x3F. The control disc prints a valid character in place of the `missing` case's text, so it must fail
on that case's first cell. The expectations are always cases.h's own text, also with --control.

    py sdk/tests/dbgio_utf8/dbgio_utf8.py <build>/tests/dbgio_utf8 [--control] [--expect-fail TEXT] [--emulator ...]
"""

import argparse
import pathlib
import re
import sys

# framecheck and chipcheck live in sdk/tests, the parent of this script's folder.
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))

import chipcheck
import framecheck
from chipcheck import DBGIO_PAGE, DBGIO_COLUMNS, DBGIO_CHAR_MASK, DBGIO_CHAR_BASE

# 512 KB, the size of vdp2-vram.bin in the dump.
VDP2_VRAM_SIZE = 0x80000

# Janus discs reach main() near frame 855 with the US BIOS; 1380 leaves room for the flush.
FRAMES = 1380


def parse_c_string_inner(s, case_name=None):
	"""Parse the inside of a C string literal (no quotes) into bytes.
	Only \\xHH is a recognised escape; any other backslash escape raises ValueError."""
	data = bytearray()
	i = 0
	n = len(s)
	while i < n:
		if s[i] == '\\':
			if i + 1 >= n:
				raise ValueError("case %s: dangling backslash" % (case_name or "?"))
			if s[i + 1] == 'x':
				if i + 3 >= n:
					raise ValueError("case %s: incomplete \\x escape" % (case_name or "?"))
				hex_digits = s[i + 2:i + 4]
				try:
					byte_val = int(hex_digits, 16)
				except ValueError:
					raise ValueError("case %s: invalid hex digits %r in \\x escape" % (case_name or "?", hex_digits))
				data.append(byte_val)
				i += 4
			else:
				raise ValueError("case %s: unsupported escape \\%s" % (case_name or "?", s[i + 1]))
		else:
			data.extend(s[i].encode("utf-8"))
			i += 1
	return bytes(data)


def parse_c_string_literals(text, case_name):
	"""Parse one or more adjacent C string literals (with quotes) into bytes."""
	data = bytearray()
	i = 0
	n = len(text)
	while i < n:
		while i < n and text[i] in " \t":
			i += 1
		if i >= n:
			break
		if text[i] != '"':
			raise ValueError("case %s: expected string literal at position %d" % (case_name, i))
		j = i + 1
		while j < n:
			if text[j] == '\\':
				j += 2
				continue
			if text[j] == '"':
				break
			j += 1
		if j >= n:
			raise ValueError("case %s: unterminated string literal" % case_name)
		data.extend(parse_c_string_inner(text[i + 1:j], case_name))
		i = j + 1
	return bytes(data)


def parse_cases_h(path):
	"""Read cases.h: return (cases, case_row_first, control_name, control_text).
	cases is a list of (name, mode, bytes) in file order."""
	text = pathlib.Path(path).read_text(encoding="utf-8")

	m = re.search(r"^#define\s+CASE_ROW_FIRST\s+(\d+)", text, re.MULTILINE)
	if not m:
		raise ValueError("cases.h: CASE_ROW_FIRST not found")
	case_row_first = int(m.group(1))

	m = re.search(r"^#define\s+CASE_CONTROL_NAME\s+(\S+)", text, re.MULTILINE)
	if not m:
		raise ValueError("cases.h: CASE_CONTROL_NAME not found")
	control_name = m.group(1)

	m = re.search(r'^#define\s+CASE_CONTROL_TEXT\s+(.+)$', text, re.MULTILINE)
	if not m:
		raise ValueError("cases.h: CASE_CONTROL_TEXT not found")
	control_text = parse_c_string_literals(m.group(1).strip(), "CASE_CONTROL_TEXT")

	# Extract the #define CASES(X) block
	block_match = re.search(r"#define\s+CASES\(X\)\s*(\\?\n)(.*?)(?=\n\n|\n#define|\n#endif|\Z)", text, re.DOTALL)
	if not block_match:
		raise ValueError("cases.h: #define CASES(X) block not found")
	block = block_match.group(2)

	# Each case line starts with whitespace and "X("
	cases = []
	for line in block.split("\n"):
		stripped = line.lstrip()
		if not stripped.startswith("X("):
			continue
		# Strip trailing backslash (continuation marker)
		if stripped.endswith("\\"):
			stripped = stripped[:-1].rstrip()
		# Strip trailing ")"
		if stripped.endswith(")"):
			stripped = stripped[:-1].rstrip()

		# X(name, mode, text)
		comma1 = stripped.index(",")
		name = stripped[2:comma1].strip()
		rest = stripped[comma1 + 1:]
		comma2 = rest.index(",")
		mode_str = rest[:comma2].strip()
		text_part = rest[comma2 + 1:].strip()

		if mode_str == "CASE_WHOLE":
			mode = 0
		elif mode_str == "CASE_BYTES":
			mode = 1
		else:
			raise ValueError("cases.h: unknown mode %r in case %s" % (mode_str, name))

		data = parse_c_string_literals(text_part, name)
		cases.append((name, mode, data))

	return cases, case_row_first, control_name, control_text


def expected_glyphs(data):
	"""Work out the expected CP437 glyphs for the case's bytes:
	decode as UTF-8 with errors="surrogateescape", then map each code point."""
	decoded = data.decode("utf-8", errors="surrogateescape")
	glyphs = []
	for ch in decoded:
		cp = ord(ch)
		if cp < 0x80:
			glyphs.append(cp)
		elif 0xDC80 <= cp <= 0xDCFF:
			glyphs.append(cp - 0xDC00)
		else:
			try:
				glyphs.append(ch.encode("cp437")[0])
			except (UnicodeEncodeError, UnicodeDecodeError):
				glyphs.append(0x3F)
	return glyphs


def main(argv=None):
	parser = argparse.ArgumentParser(description="The dbgio UTF-8 test (#38).")
	parser.add_argument("build", nargs="?", default=None, help="the folder with the discs")
	parser.add_argument("--cases-h", default=None, help="cases.h path (default: beside the script)")
	parser.add_argument("--control", action="store_true", help="run the control disc")
	parser.add_argument("--expect-fail", action="append", default=[], metavar="TEXT",
		help="the run must fail and each TEXT must be in some FAIL line")
	parser.add_argument("--out", default=None, help="output directory (default: <build>/dbgio_utf8_out)")
	parser.add_argument("--list", action="store_true", help="list the cases and exit")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	cases_path = pathlib.Path(args.cases_h) if args.cases_h else here / "cases.h"

	cases, case_row_first, control_name, control_text = parse_cases_h(str(cases_path))

	if args.list:
		for name, mode, data in cases:
			glyphs = expected_glyphs(data)
			bytes_hex = " ".join("%02X" % b for b in data)
			glyphs_hex = " ".join("%02X" % g for g in glyphs)
			print("%s %s -> %s" % (name, bytes_hex, glyphs_hex))
		return 0

	if args.build is None:
		parser.error("build is required unless --list")

	build = pathlib.Path(args.build)
	out_dir = pathlib.Path(args.out) if args.out else build / "dbgio_utf8_out"
	out_dir.mkdir(parents=True, exist_ok=True)

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2

	if args.control:
		cue = build / "dbgio_utf8_control.cue"
		png = out_dir / "dbgio_utf8_control.png"
		dump = out_dir / "dump_control"
	else:
		cue = build / "dbgio_utf8.cue"
		png = out_dir / "dbgio_utf8.png"
		dump = out_dir / "dump"

	code, stdout_lines, stderr = framecheck.run_emulator(run, str(cue), FRAMES, str(png), dump_dir=str(dump))
	if code != 0:
		print(stderr, file=sys.stderr)
		return 2

	# Read the dump
	vram_path = dump / "vdp2-vram.bin"
	if not vram_path.exists():
		print("dbgio_utf8: FAIL: %s not found" % vram_path)
		return 1
	vram = vram_path.read_bytes()
	if len(vram) != VDP2_VRAM_SIZE:
		print("dbgio_utf8: FAIL: vdp2-vram.bin is %d bytes, expected %d" % (len(vram), VDP2_VRAM_SIZE))
		return 1

	failed = 0
	total = len(cases)
	fail_lines = []

	for i, (name, mode, data) in enumerate(cases):
		row = case_row_first + i
		expected = expected_glyphs(data)

		case_failed = False
		for c, want in enumerate(expected):
			off = DBGIO_PAGE + 2 * (row * DBGIO_COLUMNS + c)
			word = int.from_bytes(vram[off:off + 2], "big")
			got = (word & DBGIO_CHAR_MASK) - DBGIO_CHAR_BASE
			if got != want:
				line = "FAIL %s: column %d: glyph 0x%02X, expected 0x%02X" % (name, c, got, want)
				print(line)
				fail_lines.append(line)
				case_failed = True

		# The cell right after the text must hold glyph 0 (empty cell).
		col_end = len(expected)
		off_end = DBGIO_PAGE + 2 * (row * DBGIO_COLUMNS + col_end)
		word_end = int.from_bytes(vram[off_end:off_end + 2], "big")
		got_end = (word_end & DBGIO_CHAR_MASK) - DBGIO_CHAR_BASE
		if got_end != 0:
			line = "FAIL %s: column %d: glyph 0x%02X, expected 0x00" % (name, col_end, got_end)
			print(line)
			fail_lines.append(line)
			case_failed = True

		if case_failed:
			failed += 1
		else:
			print("ok   %s" % name)

	# #344: dbgio is the only screen here, with no planes before it, so this is the check's own control: it
	# passes with the assert's reset or without it. No text case is meant to change it, so a control that
	# fails it is no control.
	regs_path = dump / "vdp2-regs.bin"
	if not regs_path.exists():
		print("dbgio_utf8: FAIL: %s not found" % regs_path)
		return 1
	if chipcheck.check_dbgio_reads(regs_path.read_bytes()):
		print("dbgio_utf8: the VDP2 makes reads that are not dbgio's")
		return 1

	if args.expect_fail:
		if failed == 0:
			print("dbgio_utf8: CONTROL: no failures, expected failures")
			return 1
		missing = [t for t in args.expect_fail if not any(t in line for line in fail_lines)]
		if missing:
			print("dbgio_utf8: CONTROL: no FAIL line names %s" % ", ".join(missing))
			return 1
		print("dbgio_utf8: failed as expected")
		return 0

	if failed:
		print("dbgio_utf8: %d of %d failed" % (failed, total))
		return 1
	print("dbgio_utf8: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())
