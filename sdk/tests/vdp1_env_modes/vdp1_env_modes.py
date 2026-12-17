#!/usr/bin/env python3
"""
Name:         vdp1_env_modes.py
Description:  Runs the VDP1 default environment discs on the native emulator and checks the records each mode
              must leave, worked out here from cases.h's modes and the VDP1 manual (ST-013-R3). On the
              exclusive monitor the VDP1 must be in HDTV with the erase area of its own 320x240 or 352x240
              screen (#384); in the other modes the registers must be the ones the code had before.
Version:      0.1.1
Created:      01-12-2026
Modified:     16-12-2026 (0.1.1: frames counted from power on with the console drive's boot, #832),
              01-12-2026
Author:       Sebastian Toyos

Why it is built this way: Janus's vdp1_env_default_set and vdp1_env_default_init fill a vdp1_env_t and set it;
the test records MODR, TVMR, EWLR and EWRR in VDP2 VRAM for each mode and path. On the exclusive monitor
(h >= 4), the VDP1 screen is 352 dots wide when h & 1, else 320, and 240 lines high (Table 4.2, p. 37), so HDTV must be on
(TVMR bit 2) and the erase area must fit the 16-bit dot width and 256-line frame buffer. In the other modes,
the registers are the ones the code had before #384: HDTV off, and the erase area up to the VDP2's dots and
lines. MODR's TVM bits (0-2) show TVMR's TVM bits (ST-013-R3 4.9).

    py sdk/tests/vdp1_env_modes/vdp1_env_modes.py <build>/tests/vdp1_env_modes [--control] [--expect-fail TEXT] [--emulator ...]
"""

import argparse
import pathlib
import re
import sys

# framecheck lives in sdk/tests, the parent of this script's folder.
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))

import framecheck

# Janus discs reach main() around frame 855 with the US BIOS; 1380 leaves room for the flush.
FRAMES = 1380


def parse_cases_h(path):
	"""Read cases.h: return a dict with CASE_CLOCK_26, CASE_CLOCK_28, RECORD_PATH_SET, RECORD_PATH_INIT,
	RECORD_VRAM_OFFSET, RECORD_MAGIC, RECORD_WORDS, and cases (list of (name, horizontal, vertical, interlace,
	clock))."""
	text = pathlib.Path(path).read_text(encoding="utf-8")

	def _int_define(name):
		m = re.search(r"^#define\s+" + name + r"\s+(0[xX][0-9A-Fa-f]+|\d+)\s*$", text, re.MULTILINE)
		if not m:
			raise ValueError("cases.h: %s not found" % name)
		return int(m.group(1), 0)

	case_clock_26 = _int_define("CASE_CLOCK_26")
	case_clock_28 = _int_define("CASE_CLOCK_28")
	record_path_set = _int_define("RECORD_PATH_SET")
	record_path_init = _int_define("RECORD_PATH_INIT")
	record_vram_offset = _int_define("RECORD_VRAM_OFFSET")
	record_magic = _int_define("RECORD_MAGIC")
	record_words = _int_define("RECORD_WORDS")

	block_match = re.search(r"#define\s+CASES\(X\)\s*(\\?\n)(.*?)(?=\n\n|\n#define|\n#endif|\Z)", text, re.DOTALL)
	if not block_match:
		raise ValueError("cases.h: #define CASES(X) block not found")
	block = block_match.group(2)

	cases = []
	for line in block.split("\n"):
		stripped = line.lstrip()
		if not stripped.startswith("X("):
			continue
		if stripped.endswith("\\"):
			stripped = stripped[:-1].rstrip()
		if stripped.endswith(")"):
			stripped = stripped[:-1].rstrip()

		# X(name, horizontal, vertical, interlace, clock)
		comma1 = stripped.index(",")
		name = stripped[2:comma1].strip()
		rest = stripped[comma1 + 1:]
		comma2 = rest.index(",")
		h_str = rest[:comma2].strip()
		rest = rest[comma2 + 1:]
		comma3 = rest.index(",")
		v_str = rest[:comma3].strip()
		rest = rest[comma3 + 1:]
		comma4 = rest.index(",")
		i_str = rest[:comma4].strip()
		clock_str = rest[comma4 + 1:].strip()

		try:
			horizontal = int(h_str)
		except ValueError:
			raise ValueError("cases.h: invalid horizontal %r in case %s" % (h_str, name))
		try:
			vertical = int(v_str)
		except ValueError:
			raise ValueError("cases.h: invalid vertical %r in case %s" % (v_str, name))
		try:
			interlace = int(i_str)
		except ValueError:
			raise ValueError("cases.h: invalid interlace %r in case %s" % (i_str, name))

		if clock_str == "CASE_CLOCK_26":
			clock = case_clock_26
		elif clock_str == "CASE_CLOCK_28":
			clock = case_clock_28
		else:
			raise ValueError("cases.h: invalid clock %r in case %s" % (clock_str, name))

		cases.append((name, horizontal, vertical, interlace, clock))

	return {
		"CASE_CLOCK_26": case_clock_26,
		"CASE_CLOCK_28": case_clock_28,
		"RECORD_PATH_SET": record_path_set,
		"RECORD_PATH_INIT": record_path_init,
		"RECORD_VRAM_OFFSET": record_vram_offset,
		"RECORD_MAGIC": record_magic,
		"RECORD_WORDS": record_words,
		"cases": cases,
	}


def expected(h, v, i):
	"""Work out the expected TVMR, EWLR and EWRR for the mode (h, v, i), from the VDP1 manual (ST-013-R3)
	and the earlier registers."""
	widths = (320, 352, 640, 704, 320, 352, 640, 704)
	width = widths[h]
	exclusive = h >= 4

	if exclusive:
		# The VDP1 screen is 352 dots when h & 1 else 320, and 240 lines (Table 4.2, p. 37).
		vdp1_width = 352 if (h & 1) else 320
		tvmr = 0x0004  # HDTV
		ewlr = 0
		x3 = vdp1_width >> 3
		y3 = 239
		ewrr = (x3 << 9) | y3
	else:
		# The registers the code had before, kept: HDTV off, erase area up to the VDP2's dots and lines.
		heights = (224, 240, 256)
		height = heights[v]
		if i == 2:
			height *= 2
		tvmr = 0
		ewlr = 0
		x3 = (width + 1) >> 3
		y3 = height >> 1 if i == 2 else height
		ewrr = (x3 << 9) | y3

	return {"TVMR": tvmr, "EWLR": ewlr, "EWRR": ewrr}


def rule_fails(name, path_name, tvmr, ewrr, h):
	"""The manual's rules on the exclusive monitor only (h >= 4), independent of expected()."""
	if h < 4:
		return []

	fails = []
	tvm = tvmr & 7
	if tvm != 4:
		fails.append("FAIL %s %s: TVMR's TVM %d, the exclusive monitor takes HDTV, 4 (ST-013-R3 Table 4.2, p. 37)" % (name, path_name, tvm))

	x3 = ewrr >> 9
	if x3 > 64:
		fails.append("FAIL %s %s: EWRR's X3 %d past 64, prohibited with 16 bits a dot (ST-013-R3 p. 48)" % (name, path_name, x3))

	y3 = ewrr & 0x1FF
	if y3 > 255:
		fails.append("FAIL %s %s: EWRR's Y3 %d past the frame buffer's 256 lines (ST-013-R3 Table 4.2, p. 37)" % (name, path_name, y3))

	return fails


def main(argv=None):
	parser = argparse.ArgumentParser(description="The VDP1 default environment test (#384).")
	parser.add_argument("build", nargs="?", default=None, help="the folder with the discs")
	parser.add_argument("--cases-h", default=None, help="cases.h path (default: beside the script)")
	parser.add_argument("--clock", choices=["26", "28"], action="append", default=None, help="the clock to run (default: both)")
	parser.add_argument("--control", action="store_true", help="run the control disc")
	parser.add_argument("--expect-fail", action="append", default=[], metavar="TEXT",
		help="the run must fail and each TEXT must be in some FAIL line")
	parser.add_argument("--out", default=None, help="output directory (default: <build>/vdp1_env_modes_out)")
	parser.add_argument("--list", action="store_true", help="list the cases and exit")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	cases_path = pathlib.Path(args.cases_h) if args.cases_h else here / "cases.h"

	data = parse_cases_h(str(cases_path))
	record_vram_offset = data["RECORD_VRAM_OFFSET"]
	record_magic = data["RECORD_MAGIC"]
	record_words = data["RECORD_WORDS"]
	record_path_set = data["RECORD_PATH_SET"]
	record_path_init = data["RECORD_PATH_INIT"]
	cases = data["cases"]

	if args.list:
		for name, h, v, i, clock in cases:
			exp = expected(h, v, i)
			print("%s: TVMR 0x%04X EWLR 0x%04X EWRR 0x%04X" % (name, exp["TVMR"], exp["EWLR"], exp["EWRR"]))
		return 0

	if args.build is None:
		parser.error("build is required unless --list")

	build = pathlib.Path(args.build)
	out_dir = pathlib.Path(args.out) if args.out else build / "vdp1_env_modes_out"
	out_dir.mkdir(parents=True, exist_ok=True)

	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2

	clocks = [int(c) for c in args.clock] if args.clock else [26, 28]

	fail_lines = []

	for clock in clocks:
		if args.control:
			disc = "vdp1_env_modes_%d_control" % clock
		else:
			disc = "vdp1_env_modes_%d" % clock

		cue = build / (disc + ".cue")
		png = out_dir / (disc + ".png")
		dump = out_dir / ("dump_" + disc)

		code, stdout_lines, stderr = framecheck.run_emulator(run, str(cue), FRAMES, str(png), dump_dir=str(dump))
		if code != 0:
			print(stderr, file=sys.stderr)
			return 2

		vram_path = dump / "vdp2-vram.bin"
		if not vram_path.exists():
			line = "vdp1_env_modes: FAIL: %s not found" % vram_path
			print(line)
			fail_lines.append(line)
			continue

		vram = vram_path.read_bytes()
		if len(vram) < record_vram_offset + 2 * 2:
			line = "vdp1_env_modes: FAIL: vdp2-vram.bin too short"
			print(line)
			fail_lines.append(line)
			continue

		# Read the records
		def _word(off):
			return int.from_bytes(vram[off:off + 2], "big")

		magic = _word(record_vram_offset)
		if magic != record_magic:
			line = "vdp1_env_modes: FAIL: record magic 0x%04X, expected 0x%04X" % (magic, record_magic)
			print(line)
			fail_lines.append(line)
			continue

		count = _word(record_vram_offset + 2)
		cases_for_clock = [c for c in cases if c[4] == clock]
		expected_count = 2 * len(cases_for_clock)
		if count != expected_count:
			line = "vdp1_env_modes: FAIL: %d records, expected %d" % (count, expected_count)
			print(line)
			fail_lines.append(line)
			continue

		# Build a lookup: (horizontal, vertical, interlace) -> name
		case_lookup = {}
		for name, h, v, i, c in cases_for_clock:
			case_lookup[(h, v, i)] = name

		for k in range(count):
			base = record_vram_offset + 4 + k * record_words * 2
			h = _word(base)
			v = _word(base + 2)
			i = _word(base + 4)
			path = _word(base + 6)
			modr = _word(base + 8)
			tvmr = _word(base + 10)
			ewlr = _word(base + 12)
			ewrr = _word(base + 14)

			name = case_lookup.get((h, v, i))
			if name is None:
				line = "vdp1_env_modes: FAIL: record %d names no case (h=%d v=%d i=%d)" % (k, h, v, i)
				print(line)
				fail_lines.append(line)
				continue

			path_name = "set" if path == record_path_set else "init"
			exp = expected(h, v, i)

			record_failed = False

			# Check TVMR, EWLR, EWRR against expected
			for reg_name, got in [("TVMR", tvmr), ("EWLR", ewlr), ("EWRR", ewrr)]:
				want = exp[reg_name]
				if got != want:
					line = "FAIL %s %s: %s 0x%04X, expected 0x%04X" % (name, path_name, reg_name, got, want)
					print(line)
					fail_lines.append(line)
					record_failed = True

			# MODR's TVM bits must equal TVMR's TVM bits
			modr_tvm = modr & 7
			tvmr_tvm = tvmr & 7
			if modr_tvm != tvmr_tvm:
				line = "FAIL %s %s: MODR's TVM %d, TVMR's %d" % (name, path_name, modr_tvm, tvmr_tvm)
				print(line)
				fail_lines.append(line)
				record_failed = True

			# Rule fails
			for line in rule_fails(name, path_name, tvmr, ewrr, h):
				print(line)
				fail_lines.append(line)
				record_failed = True

			if not record_failed:
				print("ok   %s %s" % (name, path_name))

	if args.expect_fail:
		if not fail_lines:
			print("vdp1_env_modes: CONTROL: no failures, expected failures")
			return 1
		missing = [t for t in args.expect_fail if not any(t in line for line in fail_lines)]
		if missing:
			print("vdp1_env_modes: CONTROL: no FAIL line names %s" % ", ".join(missing))
			return 1
		print("vdp1_env_modes: failed as expected")
		return 0

	if fail_lines:
		print("vdp1_env_modes: %d FAIL lines" % len(fail_lines))
		return 1
	print("vdp1_env_modes: passed")
	return 0


if __name__ == "__main__":
	sys.exit(main())