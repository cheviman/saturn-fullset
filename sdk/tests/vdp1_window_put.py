#!/usr/bin/env python3
"""
Name:         vdp1_window_put.py
Description:  The window put disc's script (#1131): runs sdk/tests/vdp1_window_put's disc on an emulator and reads its
              record from the VDP2 VRAM dump. A list is put between the V-blank-in that ends the synced list and the
              VBLANK-OUT that ends its sync, and rendered. In the automatic, fixed and variable intervals it checks
              that every list synced has its render callback, that it is in its frame buffer (fixed and variable),
              that the puts of the window cases were made in the window, and that vdp1_sync_put_wait() left no
              transfer going. The control case puts after vdp1_sync_wait().
Version:      0.1.0
Created:      28-12-2026
Modified:     28-12-2026
Author:       Sebastian Toyos

    py sdk/tests/vdp1_window_put.py build/sdk/tests/vdp1_window_put [--out FOLDER] [emulator options]
"""

import argparse
import pathlib
import re
import sys

import framecheck

# The program starts near frame 855 (#832), and its cases take under 2000 fields
FRAMES = 3200
VDP2_VRAM_SIZE = 0x80000
MODES = ("automatic", "fixed 2", "variable")
CASES = ("after the wait", "in the window", "put in the window, rendered later", "across the sync's end", "stream")


def parse_header(path):
	"""The numbers vdp1_window_put_test.h defines."""
	text = pathlib.Path(path).read_text(encoding="utf-8")
	d = {m.group(1): int(m.group(2), 0)
		for m in re.finditer(r"^#define\s+(WP_\w+)\s+(0x[0-9A-Fa-f]+|\d+)\b", text, re.M)}
	d["WP_W_DONE"] = d["WP_W_CASES"] + d["WP_MODES"] * d["WP_CASES"] * d["WP_CASE_WORDS"]
	return d


def read_record(path, d):
	vram = pathlib.Path(path).read_bytes()
	if len(vram) != VDP2_VRAM_SIZE:
		return None
	words = [int.from_bytes(vram[at:at + 4], "big")
		for at in range(d["WP_RECORD_OFFSET"], d["WP_RECORD_OFFSET"] + 4 * (d["WP_W_DONE"] + 1), 4)]
	return words if words[d["WP_W_MAGIC"]] == d["WP_MAGIC"] and words[d["WP_W_DONE"]] == d["WP_DONE"] else None


def check(words, d):
	"""(ok, line) for every case."""
	for mode in range(d["WP_MODES"]):
		for scase in range(d["WP_CASES"]):
			base = d["WP_W_CASES"] + d["WP_CASE_WORDS"] * (mode * d["WP_CASES"] + scase)
			s = {name[len("WP_S_"):].lower(): words[base + at] for name, at in d.items() if name.startswith("WP_S_")}
			ok = s["asked"] > 0 and (s["renders"], s["lost"], s["early"]) == (s["asked"], 0, 0)
			# The window cases' control: their puts were in the window. With the fix too: the put doesn't wait
			if scase in (d["WP_CASE_WINDOW"], d["WP_CASE_LATE"], d["WP_CASE_ACROSS"], d["WP_CASE_STREAM"]):
				ok = ok and s["inside"] > 0
			elif scase == d["WP_CASE_NORMAL"]:
				ok = ok and s["inside"] == 0
			yield ok, ("%s, %s: %d render callbacks of %d, %d of %d lists not in their buffer, %d of %d puts in the "
				"window, %d transfers left going, %d fields") % (MODES[mode], CASES[scase], s["renders"], s["asked"],
				s["lost"], s["checked"], s["inside"], s["put"], s["early"], s["fields"])


def main(argv=None):
	parser = argparse.ArgumentParser(description="The window put disc (#1131).")
	parser.add_argument("build", help="the folder with the disc (build/sdk/tests/vdp1_window_put)")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/vdp1_window_put_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	d = parse_header(pathlib.Path(__file__).resolve().parent / "vdp1_window_put" / "vdp1_window_put_test.h")
	build = pathlib.Path(args.build)
	out = pathlib.Path(args.out) if args.out else build / "vdp1_window_put_out"
	out.mkdir(parents=True, exist_ok=True)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2
	print("emulator: %s" % run)

	code, _lines, stderr = framecheck.run_emulator(run, str(build / "vdp1_window_put.cue"), FRAMES,
		str(out / "window.png"), dump_dir=str(out / "dump"))
	words = read_record(out / "dump" / "vdp2-vram.bin", d) if code == 0 else None
	if words is None:
		print("vdp1_window_put: FAIL, no whole record, the disc didn't finish %s" % stderr.strip()[-300:])
		return 1

	failures = 0
	for ok, line in check(words, d):
		failures += not ok
		print("%s %s" % ("ok  " if ok else "FAIL", line))
	print("vdp1_window_put: %s" % ("FAIL %d" % failures if failures else "ok"))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
