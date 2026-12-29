#!/usr/bin/env python3
"""
Name:         mic3d_call_mask.py
Description:  render_list_call() with the interrupts masked (#1209): runs sdk/tests/mic3d_call_mask's disc and its two
              controls on an emulator. With a VBLANK-OUT pending and the mask at 15, its handler runs when the mask comes
              down and not inside the call, the mask stays at 15, a list is left pending while the sync of the one before
              runs or a put of the program's waits for its transfer's end, and every list is drawn. The controls must
              fail: with vdp1_sync_busy() the handler runs inside the call, and without the look at the put the call
              never returns.
Version:      0.1.0
Created:      29-12-2026
Author:       Sebastian Toyos

    py sdk/tests/mic3d_call_mask.py build/sdk/tests/mic3d_call_mask [--out FOLDER] [emulator options]
"""

import argparse
import pathlib
import re
import sys

import framecheck

# The program starts near frame 855 (#832), and its 24 trials take under 200 fields
FRAMES = 1300
VDP2_VRAM_SIZE = 0x80000


def parse_header(path):
	"""The numbers call_mask.h defines."""
	text = pathlib.Path(path).read_text(encoding="utf-8")
	return {m.group(1): int(m.group(2), 0)
		for m in re.finditer(r"^#define\s+(CM_\w+)\s+(0x[0-9A-Fa-f]+|\d+)\b", text, re.M)}


def run_disc(run, build, out, name, d):
	"""The disc's record, or None when the run failed or it never wrote one."""
	dump = out / name
	code, _lines, stderr = framecheck.run_emulator(run, str(build / ("%s.cue" % name)), FRAMES,
		str(out / (name + ".png")), dump_dir=str(dump))
	if code != 0:
		print("FAIL %s: the run failed %s" % (name, stderr.strip()[-300:]))
		return None
	vram = (dump / "vdp2-vram.bin").read_bytes()
	if len(vram) != VDP2_VRAM_SIZE:
		return None
	words = [int.from_bytes(vram[at:at + 4], "big")
		for at in range(d["CM_RECORD_OFFSET"], d["CM_RECORD_OFFSET"] + 4 * (d["CM_W_DONE"] + 1), 4)]
	return words if words[d["CM_W_MAGIC"]] == d["CM_MAGIC"] else None


def said(name, w, d):
	at = lambda key: w[d["CM_W_" + key]]
	return ("%s: stage %d; no sync: %d handlers inside the call, %d after, mask changed %d, %d drawn; sync running: "
		"%d inside, %d after, mask changed %d, %d drawn before calling again, %d in all; put pending: mask changed %d, "
		"%d drawn before calling again, %d in all" % (name, at("STAGE"), at("IDLE_INSIDE"), at("IDLE_AFTER"),
		at("IDLE_MASK"), at("IDLE_DRAWN"), at("BUSY_INSIDE"), at("BUSY_AFTER"), at("BUSY_MASK"),
		at("BUSY_DRAWN_EARLY"), at("BUSY_DRAWN"), at("PUT_MASK"), at("PUT_DRAWN_EARLY"), at("PUT_DRAWN")))


def main(argv=None):
	parser = argparse.ArgumentParser(description="render_list_call() with the interrupts masked (#1209).")
	parser.add_argument("build", help="the folder with the discs (build/sdk/tests/mic3d_call_mask)")
	parser.add_argument("--out", default=None, help="output folder (default: <build>/mic3d_call_mask_out)")
	framecheck.add_emulator_args(parser)
	args = parser.parse_args(argv)

	d = parse_header(pathlib.Path(__file__).resolve().parent / "mic3d_call_mask" / "call_mask.h")
	build = pathlib.Path(args.build)
	out = pathlib.Path(args.out) if args.out else build / "mic3d_call_mask_out"
	out.mkdir(parents=True, exist_ok=True)
	try:
		run = framecheck.resolve_run(args)
	except ValueError as e:
		print(str(e), file=sys.stderr)
		return 2
	print("emulator: %s" % run)

	failures = []

	def check(ok, line):
		if not ok:
			failures.append(line)
		print("%s %s" % ("ok  " if ok else "FAIL", line))

	trials = d["CM_TRIALS"]
	w = run_disc(run, build, out, "mic3d_call_mask", d)
	if not w or w[d["CM_W_STAGE"]] != 4:
		check(False, "mic3d_call_mask: the disc didn't finish%s" % ("" if not w else ", " + said("it", w, d)))
	else:
		at = lambda key: w[d["CM_W_" + key]]
		print(said("mic3d_call_mask", w, d))
		check(at("IDLE_INSIDE") == 0 and at("BUSY_INSIDE") == 0, "no V-blank-out handler runs inside the call")
		check(at("IDLE_AFTER") == trials and at("BUSY_AFTER") == trials, "it runs when the mask comes down, %d times "
			"of %d" % (trials, trials))
		check(at("IDLE_MASK") == 0 and at("BUSY_MASK") == 0 and at("PUT_MASK") == 0, "the call leaves the mask at 15")
		check(at("IDLE_DRAWN") == trials, "with no sync running the call starts its list")
		check(at("BUSY_DRAWN_EARLY") == trials and at("BUSY_DRAWN") == 2 * trials, "with a sync running the list is "
			"left pending, and the next call starts it")
		check(at("PUT_DRAWN_EARLY") == 0 and at("PUT_DRAWN") == trials, "with a put's end pending the list is left "
			"pending, and the next call starts it")

	w = run_disc(run, build, out, "mic3d_call_mask_busy", d)
	if w:
		print(said("mic3d_call_mask_busy", w, d))
	check(bool(w) and w[d["CM_W_IDLE_INSIDE"]] == trials and w[d["CM_W_BUSY_INSIDE"]] == trials, "control: with "
		"vdp1_sync_busy() the handler runs inside the call")

	w = run_disc(run, build, out, "mic3d_call_mask_noput", d)
	if w:
		print(said("mic3d_call_mask_noput", w, d))
	check(bool(w) and w[d["CM_W_STAGE"]] == 2 and w[d["CM_W_BUSY_DRAWN"]] == 2 * trials, "control: without the look "
		"at the put the call never returns")

	print("mic3d_call_mask: %s" % ("FAIL %d" % len(failures) if failures else "ok"))
	return 1 if failures else 0


if __name__ == "__main__":
	sys.exit(main())
