# Name:         layer2d.py
# Description:  Checks what the layer2d disc leaves in the chips (VDP1 VRAM, VDP2 VRAM, colour RAM and the
#               VDP2 registers) and its frame against what rules.py works out from scene.h alone; the
#               control discs must fail it. No expectation here comes from a frame that was looked at.
# Version:      0.1.0
# Created:      21-11-2026
# Modified:     21-11-2026
# Author:       Sebastian Toyos

import argparse
import json
import os
import pathlib
import shutil
import struct
import subprocess
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rules

# The samples' count; the BIOS boot takes most of it.
FRAMES = 900

# The dump files frame.mjs writes, one per check's "space".
SPACES = ("vdp1-vram", "vdp2-vram", "cram", "vdp2-regs")


def _chunk(tag, data):
	return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)


def write_png(path, rows):
	"""8-bit RGB (bit depth 8, colour type 2), filter 0 on every row: a 5-bit channel becomes value << 3;
	frame.mjs compares in 5 bits (value >> 3), so the three low bits never decide anything."""
	raw = bytearray()
	for row in rows:
		raw.append(0)  # filter 0: the row is the pixels themselves, no per-row prediction
		for r, g, b in row:
			raw += bytes((r << 3, g << 3, b << 3))
	header = struct.pack(">IIBBBBB", len(rows[0]), len(rows), 8, 2, 0, 0, 0)
	png = (b"\x89PNG\r\n\x1a\n" + _chunk(b"IHDR", header)
		+ _chunk(b"IDAT", zlib.compress(bytes(raw))) + _chunk(b"IEND", b""))
	with open(path, "wb") as f:
		f.write(png)


def run_frame_mjs(htmlsaturn, cue, out_dir, bios, mjs):
	"""Runs frame.mjs on the disc: its stdout goes out as it is and its FAIL lines come back for the
	control run."""
	node = shutil.which("node")
	if node is None:
		sys.stderr.write("layer2d: node is not on PATH\n")
		sys.exit(2)
	cmd = [node, str(mjs), htmlsaturn, cue, str(out_dir / "expected.json"),
		str(out_dir / "frame.png"), "--dump", str(out_dir / "dump")]
	if bios:
		cmd += ["--bios", bios]
	proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
	fail_lines = []
	for line in proc.stdout.splitlines():
		print(line)
		if line.startswith("FAIL"):
			fail_lines.append(line)
	if proc.returncode == 2:
		sys.stderr.write(proc.stderr)
		sys.exit(2)
	return proc.returncode, fail_lines, proc.stderr


def compare(out_dir, scene, stderr):
	"""Runs every check rules.py names against the dumps frame.mjs wrote. Returns (failed, FAIL lines),
	the lines the control run has to name."""
	dump = {}
	for space in SPACES:
		path = out_dir / "dump" / (space + ".bin")
		if not path.is_file():
			sys.stderr.write(stderr)
			sys.stderr.write("layer2d: %s is missing\n" % path)
			sys.exit(2)
		dump[space] = path.read_bytes()
	failed, fail_lines = False, []
	for chk in rules.memory_checks(scene):
		exp, mask = chk["expected"], chk["mask"]
		off = chk["offset"]
		got = dump[chk["space"]][off:off + len(exp)].ljust(len(exp), b"\x00")
		if len(exp) == 2:
			wm = int.from_bytes(mask, "big")
			g, e = int.from_bytes(got, "big") & wm, int.from_bytes(exp, "big") & wm
			if g == e:
				print("ok   %s" % chk["name"])
				continue
			line = "FAIL %s: got 0x%04X, expected 0x%04X" % (chk["name"], g, e)
		else:
			diffs = []
			for i in range(0, len(exp), 2):
				wm = int.from_bytes(mask[i:i + 2], "big")
				wg = int.from_bytes(got[i:i + 2], "big") & wm
				we = int.from_bytes(exp[i:i + 2], "big") & wm
				if wg != we:
					diffs.append((off + i, wg, we))
			if not diffs:
				print("ok   %s" % chk["name"])
				continue
			line = ("FAIL %s: %d of %d words differ; first at offset 0x%05X: got 0x%04X, expected 0x%04X"
				% (chk["name"], len(diffs), len(exp) // 2, diffs[0][0], diffs[0][1], diffs[0][2]))
		print(line)
		fail_lines.append(line)
		failed = True
	for name, err in rules.cycle_pattern_checks(scene, dump["vdp2-regs"]):
		if err is None:
			print("ok   %s" % name)
			continue
		line = "FAIL %s: %s" % (name, err)
		print(line)
		fail_lines.append(line)
		failed = True
	return failed, fail_lines


def main(argv):
	parser = argparse.ArgumentParser(description="Check the layer2d disc's chips and frame against rules.py.")
	parser.add_argument("htmlsaturn", help="htmlsaturn checkout directory")
	parser.add_argument("cue", help="the disc image (.cue)")
	parser.add_argument("--bios", help="us, eur, jp or a BIOS path")
	parser.add_argument("--out", help="output directory (default: <disc folder>/<disc stem>.layer2d)")
	parser.add_argument("--scene", help="scene.h (default: beside this script)")
	parser.add_argument("--expect-fail", action="append", default=[], metavar="TEXT",
		help="a control disc: the run must fail and a FAIL line must name TEXT")
	args = parser.parse_args(argv)

	here = pathlib.Path(__file__).resolve().parent
	scene_path = pathlib.Path(args.scene) if args.scene else here / "scene.h"
	disc = pathlib.Path(args.cue)
	out = pathlib.Path(args.out) if args.out else disc.resolve().parent / (disc.stem + ".layer2d")
	out.mkdir(parents=True, exist_ok=True)

	scene = rules.parse_scene(str(scene_path))
	(out / "expected.json").write_text(json.dumps({"frames": FRAMES, "png": "expected.png"}))
	write_png(out / "expected.png", rules.frame(scene))

	code, fail_lines, stderr = run_frame_mjs(args.htmlsaturn, str(disc), out, args.bios,
		here.parent / "frame.mjs")
	checks_failed, lines = compare(out, scene, stderr)
	fail_lines += lines
	failed = code == 1 or checks_failed

	if args.expect_fail:
		if not failed:
			print("control: the run passed, it must fail")
			return 1
		missing = [t for t in args.expect_fail if not any(t in line for line in fail_lines)]
		if missing:
			print("control: no FAIL line names %s" % ", ".join(missing))
			return 1
		print("control: failed as it must, naming %s" % "; ".join(args.expect_fail))
		return 0

	print("layer2d: passed" if not failed else "layer2d: failed")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
