#!/usr/bin/env python3
"""
Name:         vdp1_sync_order.py
Description:  The sync order disc's script (#1137): runs sdk/tests/vdp1_sync_order's disc on an emulator and reads its
              record from the VDP2 VRAM dump. In the automatic, fixed and variable intervals it checks that no sync
              hangs, that every list asked for has its render callback and is in its frame buffer (fixed and
              variable), that every put has its put callback, that vdp1_sync_render() returns with no transfer going,
              and that the window cases were made where they say.
Version:      0.1.0
Created:      28-12-2026
Modified:     28-12-2026
Author:       Sebastian Toyos

    py sdk/tests/vdp1_sync_order.py build/sdk/tests/vdp1_sync_order [--out FOLDER] [emulator options]
"""

import argparse
import pathlib
import re
import sys

import framecheck

# The program starts near frame 855 (#832), and its cases take under 2000 fields; a hung one takes 30 more
FRAMES = 4200
VDP2_VRAM_SIZE = 0x80000
MODES = ("automatic", "fixed 2", "variable")
CASES = ("in order", "no render", "rendered after its sync", "put and sync with no wait", "no render, in the window",
	"two puts in the window", "two puts across VBLANK-OUT")


def parse_header(path):
	"""The numbers vdp1_sync_order_test.h defines."""
	text = pathlib.Path(path).read_text(encoding="utf-8")
	d = {m.group(1): int(m.group(2), 0)
		for m in re.finditer(r"^#define\s+(SO_\w+)\s+(0x[0-9A-Fa-f]+|\d+)\b", text, re.M)}
	d["SO_W_LEFTOVER"] = d["SO_W_CASES"] + d["SO_MODES"] * d["SO_CASES"] * d["SO_CASE_WORDS"]
	d["SO_W_DONE"] = d["SO_W_LEFTOVER"] + 1
	return d


def read_record(path, d):
	vram = pathlib.Path(path).read_bytes()
	if len(vram) != VDP2_VRAM_SIZE:
		return None
	words = [int.from_bytes(vram[at:at + 4], "big")
		for at in range(d["SO_RECORD_OFFSET"], d["SO_RECORD_OFFSET"] + 4 * (d["SO_W_DONE"] + 1), 4)]
	return words if words[d["SO_W_MAGIC"]] == d["SO_MAGIC"] and words[d["SO_W_DONE"]] == d["SO_DONE"] else None


def check(words, d):
	"""(ok, line) for every case."""
	for mode in range(d["SO_MODES"]):
		for scase in range(d["SO_CASES"]):
			base = d["SO_W_CASES"] + d["SO_CASE_WORDS"] * (mode * d["SO_CASES"] + scase)
			s = {name[len("SO_S_"):].lower(): words[base + at] for name, at in d.items() if name.startswith("SO_S_")}
			ok = s["asked"] > 0 and (s["renders"], s["sent"], s["hung"], s["lost"], s["partial"]) == (
				s["asked"], s["puts"], 0, 0, 0)
			# The cases that need the window, or the first put still being sent, say they were there
			if scase in (d["SO_CASE_WINDOW"], d["SO_CASE_TWICE"], d["SO_CASE_ACROSS"]):
				ok = ok and s["inside"] > 0
			yield ok, ("%s, %s: %d render callbacks of %d, %d put callbacks of %d, %d hung, %d of %d lists not in "
				"their buffer, %d partial, %d inside, %d fields") % (MODES[mode], CASES[scase], s["renders"],
				s["asked"], s["sent"], s["puts"], s["hung"], s["lost"], s["checked"], s["partial"], s["inside"],
				s["fields"])


def check_leftover(words, d):
	"""(ok, line) for the vdp1_sync() alone after the automatic interval."""
	renders = words[d["SO_W_LEFTOVER"]]
	return renders == 0, "vdp1_sync() alone after the automatic interval: %d render callbacks of 0" % renders


def main(argv=None):
	parser = argparse.ArgumentParser(description="The sync order disc (#1137).")
	parser.add_argument("build", help="the folder with the disc (build/sdk/tests/vdp1_sync_order)")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/vdp1_sync_order_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	d = parse_header(pathlib.Path(__file__).resolve().parent / "vdp1_sync_order" / "vdp1_sync_order_test.h")
	build = pathlib.Path(args.build)
	out = pathlib.Path(args.out) if args.out else build / "vdp1_sync_order_out"
	out.mkdir(parents=True, exist_ok=True)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2
	print("emulator: %s" % run)

	code, _lines, stderr = framecheck.run_emulator(run, str(build / "vdp1_sync_order.cue"), FRAMES,
		str(out / "order.png"), dump_dir=str(out / "dump"))
	words = read_record(out / "dump" / "vdp2-vram.bin", d) if code == 0 else None
	if words is None:
		print("vdp1_sync_order: FAIL, no whole record, the disc didn't finish %s" % stderr.strip()[-300:])
		return 1

	failures = 0
	for ok, line in [*check(words, d), check_leftover(words, d)]:
		failures += not ok
		print("%s %s" % ("ok  " if ok else "FAIL", line))
	print("vdp1_sync_order: %s" % ("FAIL %d" % failures if failures else "ok"))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
